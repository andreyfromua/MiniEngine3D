// ============================================================
// asset_system.cpp — AssetManifest + AssetSystem (E3, §10)
// ============================================================

#include <mgl3d/asset.hpp>

#include <algorithm>
#include <cassert>
#include <functional>
#include <optional>
#include <unordered_map>
#include <utility>
#include <variant>

#include <nlohmann/json.hpp>

#include <mgl3d/file.hpp>
#include <mgl3d/render.hpp>

#include "asset/glb_loader.hpp"

namespace mgl3d {

// ============================================================
// ModelResource — name-based subresource lookup  (§10.3)
// ============================================================

namespace {

template <typename Vec>
SubresourceLookup lookup_by_name(
    const Vec&      items,
    std::string_view name,
    SubresourceId&  out)
{
    std::size_t found_at = ~std::size_t{0};
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (items[i].id.source_name == name) {
            if (found_at != ~std::size_t{0}) { return SubresourceLookup::Ambiguous; }
            found_at = i;
        }
    }
    if (found_at == ~std::size_t{0}) { return SubresourceLookup::NotFound; }
    out = items[found_at].id;
    return SubresourceLookup::Found;
}

}  // namespace

SubresourceLookup ModelResource::find_node(std::string_view name, SubresourceId& out) const {
    return lookup_by_name(nodes, name, out);
}
SubresourceLookup ModelResource::find_primitive(std::string_view name, SubresourceId& out) const {
    return lookup_by_name(primitives, name, out);
}
SubresourceLookup ModelResource::find_camera(std::string_view name, SubresourceId& out) const {
    return lookup_by_name(cameras, name, out);
}
SubresourceLookup ModelResource::find_light(std::string_view name, SubresourceId& out) const {
    return lookup_by_name(lights, name, out);
}
SubresourceLookup ModelResource::find_skin(std::string_view name, SubresourceId& out) const {
    return lookup_by_name(skins, name, out);
}
SubresourceLookup ModelResource::find_anim_clip(std::string_view name, SubresourceId& out) const {
    return lookup_by_name(anim_clips, name, out);
}
SubresourceLookup ModelResource::find_transform_clip(std::string_view name, SubresourceId& out) const {
    return lookup_by_name(transform_clips, name, out);
}

// ============================================================
// AssetManifest::Impl  (§10.5)
// ============================================================

struct AssetManifest::Impl {
    std::vector<ManifestEntry>              entries;
    std::unordered_map<std::string, std::size_t> index_by_id;
};

// Logical ID validation rules  (§10.5):
// lowercase ASCII letters, digits, '.', '_', '-', '/';
// no leading/trailing/repeated '/'
bool AssetManifest::is_valid_logical_id(std::string_view id) noexcept {
    if (id.empty()) { return false; }
    if (id.front() == '/' || id.back() == '/') { return false; }
    bool prev_slash = false;
    for (const char c : id) {
        const bool slash = (c == '/');
        if (slash && prev_slash) { return false; }
        prev_slash = slash;
        if (slash) { continue; }
        if ((c >= 'a' && c <= 'z')
            || (c >= '0' && c <= '9')
            || c == '.' || c == '_' || c == '-')
        { continue; }
        return false;
    }
    return true;
}

AssetManifest::AssetManifest()  : impl_(std::make_unique<Impl>()) {}
AssetManifest::~AssetManifest() = default;
AssetManifest::AssetManifest(AssetManifest&&) noexcept            = default;
AssetManifest& AssetManifest::operator=(AssetManifest&&) noexcept = default;

Status AssetManifest::load_json(std::string_view json_text) {
    using json = nlohmann::json;
    json root;
    try {
        root = json::parse(json_text.begin(), json_text.end());
    } catch (const std::exception& e) {
        return Status::failure(StatusCode::invalid_argument,
            std::string("Manifest JSON parse error: ") + e.what());
    }

    if (!root.is_object()) {
        return Status::failure(StatusCode::invalid_argument,
            "Manifest JSON root must be an object");
    }

    const auto ver_it = root.find("version");
    if (ver_it == root.end() || !ver_it->is_number_integer() || ver_it->get<int>() != 1) {
        return Status::failure(StatusCode::invalid_argument,
            "Manifest must have \"version\": 1");
    }

    const auto entries_it = root.find("entries");
    if (entries_it == root.end() || !entries_it->is_array()) {
        return Status::failure(StatusCode::invalid_argument,
            "Manifest must have an \"entries\" array");
    }

    std::vector<ManifestEntry> new_entries;
    std::unordered_map<std::string, std::size_t> new_index;

    for (const auto& item : *entries_it) {
        if (!item.is_object()) {
            return Status::failure(StatusCode::invalid_argument,
                "Each manifest entry must be a JSON object");
        }

        ManifestEntry e;

        // Required fields
        const auto id_it = item.find("id");
        if (id_it == item.end() || !id_it->is_string()) {
            return Status::failure(StatusCode::invalid_argument,
                "Manifest entry missing required string field \"id\"");
        }
        e.logical_id = id_it->get<std::string>();

        if (!is_valid_logical_id(e.logical_id)) {
            return Status::failure(StatusCode::invalid_argument,
                "Invalid logical ID: " + e.logical_id);
        }
        if (new_index.count(e.logical_id)) {
            return Status::failure(StatusCode::invalid_argument,
                "Duplicate logical ID: " + e.logical_id);
        }

        const auto type_it = item.find("type");
        if (type_it == item.end() || !type_it->is_string()) {
            return Status::failure(StatusCode::invalid_argument,
                "Manifest entry \"" + e.logical_id + "\" missing \"type\"");
        }
        const std::string type_str = type_it->get<std::string>();
        if      (type_str == "model")     { e.type = AssetType::Model; }
        else if (type_str == "texture")   { e.type = AssetType::Texture; }
        else if (type_str == "audioclip") { e.type = AssetType::AudioClip; }
        else {
            return Status::failure(StatusCode::invalid_argument,
                "Unknown asset type \"" + type_str + "\" for entry " + e.logical_id);
        }

        const auto uri_it = item.find("uri");
        if (uri_it == item.end() || !uri_it->is_string()) {
            return Status::failure(StatusCode::invalid_argument,
                "Manifest entry \"" + e.logical_id + "\" missing \"uri\"");
        }
        e.uri = uri_it->get<std::string>();

        // Optional fields
        if (const auto it = item.find("hash"); it != item.end() && it->is_string()) {
            e.content_hash = it->get<std::string>();
        }
        if (const auto it = item.find("transfer_bytes"); it != item.end() && it->is_number()) {
            e.transfer_bytes = it->get<std::uint64_t>();
        }
        if (const auto it = item.find("decoded_cpu_bytes"); it != item.end() && it->is_number()) {
            e.decoded_cpu_bytes = it->get<std::uint64_t>();
        }
        if (const auto it = item.find("gpu_bytes"); it != item.end() && it->is_number()) {
            e.gpu_bytes_estimate = it->get<std::uint64_t>();
        }
        if (const auto it = item.find("required"); it != item.end() && it->is_boolean()) {
            e.required = it->get<bool>();
        }
        if (const auto it = item.find("dependencies"); it != item.end() && it->is_array()) {
            for (const auto& dep : *it) {
                if (dep.is_string()) { e.dependencies.push_back(dep.get<std::string>()); }
            }
        }

        new_index.emplace(e.logical_id, new_entries.size());
        new_entries.push_back(std::move(e));
    }

    impl_->entries   = std::move(new_entries);
    impl_->index_by_id = std::move(new_index);
    return Status::success();
}

bool AssetManifest::has_entry(std::string_view logical_id) const noexcept {
    return impl_->index_by_id.count(std::string(logical_id)) > 0;
}

const ManifestEntry* AssetManifest::find_entry(std::string_view logical_id) const noexcept {
    const auto it = impl_->index_by_id.find(std::string(logical_id));
    if (it == impl_->index_by_id.end()) { return nullptr; }
    return &impl_->entries[it->second];
}

std::size_t AssetManifest::entry_count() const noexcept {
    return impl_->entries.size();
}

const ManifestEntry& AssetManifest::entry_at(std::size_t index) const {
    return impl_->entries.at(index);
}

// ============================================================
// AssetSystem::Impl  (§10.1, §10.4, §10.6)
// ============================================================

struct ModelEntry {
    ModelHandle              handle;
    AssetState               state{AssetState::Unloaded};
    std::string              logical_id;       // empty for direct loads
    std::string              error_message;
    std::optional<ModelResource> resource;
    std::uint32_t            ref_count{1};
    // Async file request state
    FileRequestHandle        file_handle;
    std::vector<std::byte>   pending_bytes;
    bool                     needs_upload{false};
};

struct SessionItem {
    ModelHandle handle;
    bool        required{true};
};

struct SessionEntry {
    LoadSessionHandle        handle;
    LoadSessionState         state{LoadSessionState::Queued};
    std::vector<SessionItem> items;
    bool                     cancelled{false};
};

struct AssetSystem::Impl {
    AssetManifest manifest;

    HandlePool<ModelTag>       model_pool;
    std::vector<ModelEntry>    models;      // indexed by model_pool slot index

    HandlePool<LoadSessionTag>   session_pool;
    std::vector<SessionEntry>    sessions;

    // Fallback resources (§10.1)
    MeshHandle             fallback_mesh_h;
    TextureHandle          fallback_texture_h;
    MaterialHandle         fallback_material_h;
    MaterialInstanceHandle fallback_mat_inst_h;

    bool initialized{false};

    // ----------------------------------------------------------
    // Helpers
    // ----------------------------------------------------------

    ModelEntry* find_model(ModelHandle h) noexcept {
        for (auto& e : models) {
            if (e.handle == h && model_pool.is_valid(h)) { return &e; }
        }
        return nullptr;
    }
    const ModelEntry* find_model(ModelHandle h) const noexcept {
        for (const auto& e : models) {
            if (e.handle == h && model_pool.is_valid(h)) { return &e; }
        }
        return nullptr;
    }

    SessionEntry* find_session(LoadSessionHandle h) noexcept {
        for (auto& s : sessions) {
            if (s.handle == h && session_pool.is_valid(h)) { return &s; }
        }
        return nullptr;
    }
    const SessionEntry* find_session(LoadSessionHandle h) const noexcept {
        for (const auto& s : sessions) {
            if (s.handle == h && session_pool.is_valid(h)) { return &s; }
        }
        return nullptr;
    }

    // Recalculate session state from its items
    void refresh_session(SessionEntry& sess) {
        if (sess.cancelled) {
            sess.state = LoadSessionState::Cancelled;
            return;
        }
        if (sess.items.empty()) {
            sess.state = LoadSessionState::Queued;
            return;
        }
        bool any_loading  = false;
        bool any_failed   = false;
        bool all_done     = true;

        for (const auto& item : sess.items) {
            const ModelEntry* me = find_model(item.handle);
            if (!me) { all_done = false; any_loading = true; continue; }
            switch (me->state) {
                case AssetState::Ready: break;
                case AssetState::Failed:
                    if (item.required) { any_failed = true; }
                    break;
                default:
                    all_done = false;
                    any_loading = true;
                    break;
            }
        }

        if (any_failed)        { sess.state = LoadSessionState::Failed; }
        else if (any_loading)  { sess.state = LoadSessionState::Loading; }
        else if (all_done)     { sess.state = LoadSessionState::Ready; }
        else                   { sess.state = LoadSessionState::Queued; }
    }

    // Create engine fallback resources  (§10.1)
    Status create_fallbacks(RenderSystem& render) {
        // 2×2 magenta/black checker texture
        {
            TextureDesc td;
            td.width  = 2;
            td.height = 2;
            td.format = TextureFormat::RGBA8_SRGB;
            td.generate_mips = false;
            // magenta(ff00ff), black(000000), black, magenta
            td.pixels = {
                0xFF, 0x00, 0xFF, 0xFF,  0x00, 0x00, 0x00, 0xFF,
                0x00, 0x00, 0x00, 0xFF,  0xFF, 0x00, 0xFF, 0xFF,
            };
            if (!render.create_texture(td, fallback_texture_h)) {
                return Status::failure(StatusCode::runtime_failure,
                    "Failed to create fallback texture");
            }
        }

        // Unit-cube mesh: 24 vertices (4 per face × 6 faces), box [-0.5,0.5]³
        {
            // Minimal cube: pos(3) nor(3) tan(4) uv(2) col(4) = 16 floats/vertex
            // 24 unique verts (flat normals)
            // clang-format off
            static const float kCubeVerts[] = {
                // pos            normal        tangent          uv      color
                // +Z face
                -0.5f,-0.5f, 0.5f,  0,0,1,  1,0,0,1,  0,0, 1,1,1,1,
                 0.5f,-0.5f, 0.5f,  0,0,1,  1,0,0,1,  1,0, 1,1,1,1,
                 0.5f, 0.5f, 0.5f,  0,0,1,  1,0,0,1,  1,1, 1,1,1,1,
                -0.5f, 0.5f, 0.5f,  0,0,1,  1,0,0,1,  0,1, 1,1,1,1,
                // -Z face
                 0.5f,-0.5f,-0.5f,  0,0,-1, -1,0,0,1, 0,0, 1,1,1,1,
                -0.5f,-0.5f,-0.5f,  0,0,-1, -1,0,0,1, 1,0, 1,1,1,1,
                -0.5f, 0.5f,-0.5f,  0,0,-1, -1,0,0,1, 1,1, 1,1,1,1,
                 0.5f, 0.5f,-0.5f,  0,0,-1, -1,0,0,1, 0,1, 1,1,1,1,
                // +X face
                 0.5f,-0.5f, 0.5f,  1,0,0,  0,0,-1,1, 0,0, 1,1,1,1,
                 0.5f,-0.5f,-0.5f,  1,0,0,  0,0,-1,1, 1,0, 1,1,1,1,
                 0.5f, 0.5f,-0.5f,  1,0,0,  0,0,-1,1, 1,1, 1,1,1,1,
                 0.5f, 0.5f, 0.5f,  1,0,0,  0,0,-1,1, 0,1, 1,1,1,1,
                // -X face
                -0.5f,-0.5f,-0.5f, -1,0,0,  0,0,1,1,  0,0, 1,1,1,1,
                -0.5f,-0.5f, 0.5f, -1,0,0,  0,0,1,1,  1,0, 1,1,1,1,
                -0.5f, 0.5f, 0.5f, -1,0,0,  0,0,1,1,  1,1, 1,1,1,1,
                -0.5f, 0.5f,-0.5f, -1,0,0,  0,0,1,1,  0,1, 1,1,1,1,
                // +Y face
                -0.5f, 0.5f, 0.5f,  0,1,0,  1,0,0,1,  0,0, 1,1,1,1,
                 0.5f, 0.5f, 0.5f,  0,1,0,  1,0,0,1,  1,0, 1,1,1,1,
                 0.5f, 0.5f,-0.5f,  0,1,0,  1,0,0,1,  1,1, 1,1,1,1,
                -0.5f, 0.5f,-0.5f,  0,1,0,  1,0,0,1,  0,1, 1,1,1,1,
                // -Y face
                -0.5f,-0.5f,-0.5f,  0,-1,0, 1,0,0,1,  0,0, 1,1,1,1,
                 0.5f,-0.5f,-0.5f,  0,-1,0, 1,0,0,1,  1,0, 1,1,1,1,
                 0.5f,-0.5f, 0.5f,  0,-1,0, 1,0,0,1,  1,1, 1,1,1,1,
                -0.5f,-0.5f, 0.5f,  0,-1,0, 1,0,0,1,  0,1, 1,1,1,1,
            };
            static const std::uint32_t kCubeIdx[] = {
                 0, 1, 2,  0, 2, 3,
                 4, 5, 6,  4, 6, 7,
                 8, 9,10,  8,10,11,
                12,13,14, 12,14,15,
                16,17,18, 16,18,19,
                20,21,22, 20,22,23,
            };
            // clang-format on

            MeshDesc md;
            md.topology = PrimitiveTopology::Triangles;
            md.vertex_count = 24;
            md.layout.stride_floats = 16;
            md.layout.attributes = {
                {VertexSemantic::Position, 0},
                {VertexSemantic::Normal,   1},
                {VertexSemantic::Tangent,  2},
                {VertexSemantic::TexCoord0,3},
                {VertexSemantic::Color0,   4},
            };
            md.vertex_data.assign(std::begin(kCubeVerts), std::end(kCubeVerts));
            md.indices.assign(std::begin(kCubeIdx), std::end(kCubeIdx));
            md.bounds = Aabb{{-0.5f,-0.5f,-0.5f},{0.5f,0.5f,0.5f}};

            MeshInfo mi;
            if (!render.create_mesh(md, fallback_mesh_h, mi)) {
                return Status::failure(StatusCode::runtime_failure,
                    "Failed to create fallback mesh");
            }
        }

        // Error material (no package in E3 — registers description only)
        {
            MaterialDesc md;
            // Package is null; create_material will store but may not link until E5f.
            // We accept whatever status and keep the handle.
            (void)render.create_material(md, fallback_material_h);
        }

        // Error material instance
        {
            MaterialInstanceDesc mid;
            mid.base = fallback_material_h;
            (void)render.create_material_instance(mid, fallback_mat_inst_h);
        }

        return Status::success();
    }

    // Process a completed GLB byte load and transition to Ready/Failed
    void finish_model_load(ModelEntry& entry, RenderSystem& render) {
        if (entry.pending_bytes.empty()) {
            entry.state         = AssetState::Failed;
            entry.error_message = "Empty file bytes received";
            return;
        }
        entry.state = AssetState::Decoding;
        auto res = detail::load_glb(
            std::span<const std::byte>(entry.pending_bytes),
            render
        );
        entry.pending_bytes.clear();
        entry.pending_bytes.shrink_to_fit();

        if (res.ok()) {
            entry.resource = std::move(res.resource);
            entry.state    = AssetState::Ready;
        } else {
            entry.error_message = std::move(res.error);
            entry.state         = AssetState::Failed;
        }
    }
};

// ============================================================
// AssetSystem public implementation
// ============================================================

AssetSystem::AssetSystem()  : impl_(std::make_unique<Impl>()) {}
AssetSystem::~AssetSystem() { shutdown(); }

Status AssetSystem::initialize(RenderSystem& render) {
    if (impl_->initialized) { return Status::success(); }
    Status s = impl_->create_fallbacks(render);
    if (s) { impl_->initialized = true; }
    return s;
}

void AssetSystem::shutdown() noexcept {
    impl_->sessions.clear();
    impl_->session_pool.clear();
    impl_->models.clear();
    impl_->model_pool.clear();
    impl_->initialized = false;
}

// -- Manifest -----------------------------------------------

Status AssetSystem::load_manifest(std::string_view json_text) {
    return impl_->manifest.load_json(json_text);
}

bool AssetSystem::has_manifest_entry(std::string_view logical_id) const noexcept {
    return impl_->manifest.has_entry(logical_id);
}

const ManifestEntry* AssetSystem::manifest_entry(std::string_view logical_id) const noexcept {
    return impl_->manifest.find_entry(logical_id);
}

// -- Model loading ------------------------------------------

ModelHandle AssetSystem::request_model(
    std::string_view logical_id,
    FileService&     files,
    RenderSystem&    /*render*/)
{
    // Deduplication: if an entry with the same logical_id already exists, bump ref.
    for (auto& e : impl_->models) {
        if (e.logical_id == logical_id && impl_->model_pool.is_valid(e.handle)) {
            ++e.ref_count;
            return e.handle;
        }
    }

    const ManifestEntry* me = impl_->manifest.find_entry(logical_id);
    if (!me) {
        // Unknown logical ID — return a Failed handle immediately.
        ModelEntry entry;
        entry.handle       = impl_->model_pool.acquire();
        entry.state        = AssetState::Failed;
        entry.logical_id   = std::string(logical_id);
        entry.error_message = "Logical ID not found in manifest: " + std::string(logical_id);
        impl_->models.push_back(std::move(entry));
        return impl_->models.back().handle;
    }

    ModelEntry entry;
    entry.handle     = impl_->model_pool.acquire();
    entry.state      = AssetState::Queued;
    entry.logical_id = std::string(logical_id);

    const std::string uri = me->uri;
    ModelHandle h = entry.handle;
    impl_->models.push_back(std::move(entry));

    // Begin the async file read.  The lambda captures h and impl_ raw ptr;
    // safe because AssetSystem outlives the callback (engine manages lifetimes).
    Impl* raw = impl_.get();
    entry.state = AssetState::Reading;  // already moved; update via find_model below
    ModelEntry* stored = nullptr;
    for (auto& e2 : impl_->models) {
        if (e2.handle == h) { stored = &e2; break; }
    }
    if (stored) { stored->state = AssetState::Reading; }

    auto fh = files.request(
        uri,
        [raw, h](FileResult res) mutable {
            ModelEntry* me2 = nullptr;
            for (auto& e : raw->models) {
                if (e.handle == h) { me2 = &e; break; }
            }
            if (!me2 || !raw->model_pool.is_valid(h)) { return; }

            if (!res.is_ok()) {
                me2->state         = AssetState::Failed;
                me2->error_message = res.error_message.empty()
                    ? "File read failed" : res.error_message;
                return;
            }
            me2->pending_bytes = std::move(res.bytes);
            me2->needs_upload  = true;
        }
    );

    if (stored) { stored->file_handle = fh; }
    return h;
}

ModelHandle AssetSystem::load_model_from_bytes(
    std::span<const std::byte> bytes,
    RenderSystem&              render)
{
    ModelEntry entry;
    entry.handle = impl_->model_pool.acquire();
    entry.state  = AssetState::Decoding;

    auto res = detail::load_glb(bytes, render);
    if (res.ok()) {
        entry.resource = std::move(res.resource);
        entry.state    = AssetState::Ready;
    } else {
        entry.error_message = std::move(res.error);
        entry.state         = AssetState::Failed;
    }

    impl_->models.push_back(std::move(entry));
    return impl_->models.back().handle;
}

AssetState AssetSystem::model_state(ModelHandle handle) const noexcept {
    const ModelEntry* e = impl_->find_model(handle);
    if (!e) { return AssetState::Unloaded; }
    return e->state;
}

const ModelResource* AssetSystem::model(ModelHandle handle) const noexcept {
    const ModelEntry* e = impl_->find_model(handle);
    if (!e || e->state != AssetState::Ready) { return nullptr; }
    return e->resource.has_value() ? &*e->resource : nullptr;
}

std::string AssetSystem::model_error(ModelHandle handle) const {
    const ModelEntry* e = impl_->find_model(handle);
    return e ? e->error_message : "";
}

void AssetSystem::release_model(ModelHandle handle) noexcept {
    ModelEntry* e = impl_->find_model(handle);
    if (!e) { return; }
    if (e->ref_count > 1) { --e->ref_count; return; }
    // Last reference — remove and release the pool slot
    impl_->model_pool.release(handle);
    impl_->models.erase(
        std::remove_if(impl_->models.begin(), impl_->models.end(),
            [&](const ModelEntry& me) { return me.handle == handle; }),
        impl_->models.end()
    );
}

// -- Load sessions ------------------------------------------

LoadSessionHandle AssetSystem::begin_session() {
    SessionEntry se;
    se.handle = impl_->session_pool.acquire();
    se.state  = LoadSessionState::Queued;
    impl_->sessions.push_back(std::move(se));
    return impl_->sessions.back().handle;
}

void AssetSystem::session_add_model(
    LoadSessionHandle session,
    ModelHandle       model,
    bool              required)
{
    SessionEntry* se = impl_->find_session(session);
    if (!se) { return; }
    if (se->state == LoadSessionState::Cancelled
        || se->state == LoadSessionState::Cancelling) { return; }
    se->items.push_back({model, required});
    impl_->refresh_session(*se);
}

void AssetSystem::session_cancel(LoadSessionHandle session) noexcept {
    SessionEntry* se = impl_->find_session(session);
    if (!se) { return; }
    se->cancelled = true;
    se->state     = LoadSessionState::Cancelled;
}

void AssetSystem::reset_session(LoadSessionHandle session) {
    SessionEntry* se = impl_->find_session(session);
    if (!se) { return; }
    se->cancelled = false;
    se->state     = LoadSessionState::Queued;
    impl_->refresh_session(*se);
}

LoadSessionProgress AssetSystem::session_progress(LoadSessionHandle session) const noexcept {
    LoadSessionProgress prog;
    const SessionEntry* se = impl_->find_session(session);
    if (!se) { return prog; }

    prog.state       = se->state;
    prog.total_items = static_cast<std::uint32_t>(se->items.size());

    for (const auto& item : se->items) {
        const ModelEntry* me = impl_->find_model(item.handle);
        if (!me) { continue; }
        if (me->state == AssetState::Ready) {
            ++prog.completed_items;
            if (me->resource) {
                prog.resident_cpu_bytes += me->resource->cpu_bytes;
                prog.resident_gpu_bytes += me->resource->gpu_bytes;
            }
        } else if (me->state == AssetState::Failed) {
            ++prog.completed_items;
            if (item.required) {
                prog.failed_required_ids.push_back(me->logical_id);
            } else {
                prog.fallback_optional_ids.push_back(me->logical_id);
            }
        }
    }
    return prog;
}

bool AssetSystem::session_valid(LoadSessionHandle session) const noexcept {
    return impl_->session_pool.is_valid(session);
}

// -- Frame update -------------------------------------------

void AssetSystem::update(RenderSystem& render) {
    for (auto& entry : impl_->models) {
        if (!impl_->model_pool.is_valid(entry.handle)) { continue; }
        if (entry.needs_upload && !entry.pending_bytes.empty()) {
            entry.needs_upload = false;
            impl_->finish_model_load(entry, render);
        }
    }
    for (auto& sess : impl_->sessions) {
        if (!impl_->session_pool.is_valid(sess.handle)) { continue; }
        if (!sess.cancelled) { impl_->refresh_session(sess); }
    }
}

// -- Fallback resources -------------------------------------

MeshHandle AssetSystem::fallback_mesh() const noexcept {
    return impl_->fallback_mesh_h;
}
TextureHandle AssetSystem::fallback_texture() const noexcept {
    return impl_->fallback_texture_h;
}
MaterialHandle AssetSystem::fallback_material() const noexcept {
    return impl_->fallback_material_h;
}
MaterialInstanceHandle AssetSystem::fallback_material_instance() const noexcept {
    return impl_->fallback_mat_inst_h;
}

}  // namespace mgl3d
