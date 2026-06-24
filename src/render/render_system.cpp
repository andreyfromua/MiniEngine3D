#include <mgl3d/render.hpp>

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

#include "render/builtin_shaders.hpp"
#include "render/shader_preprocessor.hpp"

namespace mgl3d {
namespace {

// Bytes-per-pixel for memory accounting (§9.6).
std::uint64_t format_bpp(TextureFormat format) {
    switch (format) {
        case TextureFormat::R8: return 1;
        case TextureFormat::RG8: return 2;
        case TextureFormat::RGBA8:
        case TextureFormat::RGBA8_SRGB:
        case TextureFormat::Depth24:
        case TextureFormat::Depth24Stencil8: return 4;
        case TextureFormat::RGBA16F: return 8;
    }
    return 4;
}

const char* param_type_name(ShaderParamType type) {
    switch (type) {
        case ShaderParamType::Scalar: return "scalar";
        case ShaderParamType::Int: return "int";
        case ShaderParamType::Bool: return "bool";
        case ShaderParamType::Vec2: return "vec2";
        case ShaderParamType::Vec3: return "vec3";
        case ShaderParamType::Vec4: return "vec4";
        case ShaderParamType::Color: return "color";
        case ShaderParamType::Mat4: return "mat4";
        case ShaderParamType::Texture: return "texture";
        case ShaderParamType::Sampler: return "sampler";
        case ShaderParamType::UvTransform: return "uv_transform";
    }
    return "unknown";
}

}  // namespace

QualitySettings quality_settings_for_preset(const QualityPreset preset) noexcept {
    QualitySettings s;
    s.preset = preset;
    switch (preset) {
        case QualityPreset::Low:
            s.render_scale = 0.75f;
            s.shadow = ShadowQuality::Off;
            s.shadow_map_size = 0;
            s.height_mapping = HeightMappingQuality::Off;
            s.particle_capacity = 1000;
            s.audio_voices = 24;
            s.anisotropy = 1.0f;
            break;
        case QualityPreset::High:
            s.render_scale = 1.0f;
            s.shadow = ShadowQuality::High;
            s.shadow_map_size = 2048;
            s.height_mapping = HeightMappingQuality::Standard;
            s.particle_capacity = 4000;
            s.audio_voices = 32;
            s.anisotropy = 8.0f;
            break;
        case QualityPreset::PortableBaseline:
        case QualityPreset::Standard:
        default:
            s.render_scale = 1.0f;
            s.shadow = ShadowQuality::Standard;
            s.shadow_map_size = 1024;
            s.height_mapping = HeightMappingQuality::Low;
            s.particle_capacity = 2000;
            s.audio_voices = 32;
            s.anisotropy = 1.0f;
            break;
    }
    return s;
}

// ============================================================
// Internal records
// ============================================================

struct PackageRecord {
    ShaderPackageDecl decl;
    int variant_count{1};
    int program_base{0};
};

struct MaterialRecord {
    ShaderPackageHandle package{};
    RenderQueueId queue{RenderQueueId::Opaque};
    std::unordered_map<std::string, ShaderParamValue> parameters;
    std::unordered_map<std::string, TextureHandle> textures;
};

struct InstanceRecord {
    MaterialHandle base{};
    ShaderPackageHandle package{};
    RenderQueueId queue{RenderQueueId::Opaque};
    std::unordered_map<std::string, ShaderParamValue> overrides;
    std::unordered_map<std::string, TextureHandle> textures;
};

struct MeshRecord {
    MeshInfo info{};
};

struct TextureRecord {
    std::uint64_t bytes{0};
};

struct TargetRecord {
    RenderTargetDesc desc{};
};

// ============================================================
// RenderSystem::Impl
// ============================================================

struct RenderSystem::Impl {
    CapabilityReport capabilities{};
    QualitySettings active{quality_settings_for_preset(QualityPreset::Standard)};
    QualitySettings pending{active};
    QualityState quality_state{QualityState::Active};
    std::string failure_reason;
    std::string injected_failure;

    detail::ShaderPreprocessor preprocessor;
    std::vector<ShaderDiagnostic> diagnostics;

    HandlePool<ShaderPackageTag> package_pool;
    std::vector<PackageRecord> packages;
    int linked_programs{0};

    HandlePool<MaterialTag> material_pool;
    std::vector<MaterialRecord> materials;

    HandlePool<MaterialInstanceTag> instance_pool;
    std::vector<InstanceRecord> instances;

    HandlePool<MeshTag> mesh_pool;
    std::vector<MeshRecord> meshes;

    HandlePool<TextureTag> texture_pool;
    std::vector<TextureRecord> textures;
    std::uint64_t texture_bytes{0};

    HandlePool<SamplerTag> sampler_pool;
    std::vector<int> samplers;  // placeholder per-slot state

    HandlePool<RenderTargetTag> target_pool;
    std::vector<TargetRecord> targets;

    RenderCounters counters{};

    // E5f: lighting state
    DirectionalLight directional_light{};
    AmbientLight     ambient_light{};

    // Last view-projection matrix submitted via build_view(); identity until first call.
    Mat4 last_view_proj{Mat4::identity()};

    // E5f: post-processing profiles (indexed 0..7)
    static constexpr int k_max_profiles = 8;
    PostProcessingProfile post_profiles[k_max_profiles]{};

    // E5f: active camera FOV (radians); ~60 degrees default
    float active_camera_fov{1.04719755f};

    // E5f: per-package compile results
    std::unordered_map<std::uint32_t, ProgramCompileResult> compile_results;

    // E5f: per-frame render-side debug draw submission buffers
    static constexpr std::uint32_t k_max_debug_lines   = 2048u;
    static constexpr std::uint32_t k_max_debug_aabbs   = 512u;
    static constexpr std::uint32_t k_max_debug_spheres = 128u;
    std::uint32_t n_debug_lines{0};
    std::uint32_t n_debug_aabbs{0};
    std::uint32_t n_debug_spheres{0};
    struct DebugLineEntry   { Vec3 a, b; Color color; };
    struct DebugAabbEntry   { Vec3 min_pt, max_pt; Color color; };
    struct DebugSphereEntry { Vec3 center; float radius; Color color; };
    std::vector<DebugLineEntry>   debug_lines_buf;
    std::vector<DebugAabbEntry>   debug_aabbs_buf;
    std::vector<DebugSphereEntry> debug_spheres_buf;

    // E5f: per-frame particle batch submission buffer
    std::vector<ParticleBatchDesc> particle_batches_buf;

    template <typename Tag>
    static void ensure_slot(std::vector<Tag>& v, std::uint32_t index) {
        if (index >= v.size()) { v.resize(index + 1); }
    }

    PackageRecord* package(ShaderPackageHandle h) {
        if (!package_pool.is_valid(h)) { return nullptr; }
        return &packages[h.index];
    }
    const PackageRecord* package(ShaderPackageHandle h) const {
        if (!package_pool.is_valid(h)) { return nullptr; }
        return &packages[h.index];
    }
    MaterialRecord* material(MaterialHandle h) {
        if (!material_pool.is_valid(h)) { return nullptr; }
        return &materials[h.index];
    }
    InstanceRecord* instance(MaterialInstanceHandle h) {
        if (!instance_pool.is_valid(h)) { return nullptr; }
        return &instances[h.index];
    }
    const InstanceRecord* instance(MaterialInstanceHandle h) const {
        if (!instance_pool.is_valid(h)) { return nullptr; }
        return &instances[h.index];
    }
    const MeshRecord* mesh(MeshHandle h) const {
        if (!mesh_pool.is_valid(h)) { return nullptr; }
        return &meshes[h.index];
    }

    const ShaderParamDecl* find_param_decl(const PackageRecord& pkg, const std::string& name) const {
        for (const auto& p : pkg.decl.parameters) {
            if (p.name == name) { return &p; }
        }
        return nullptr;
    }
    bool has_texture_slot(const PackageRecord& pkg, const std::string& slot) const {
        for (const auto& t : pkg.decl.texture_slots) {
            if (t.name == slot) { return true; }
        }
        return false;
    }
};

// ============================================================
// Construction / movement
// ============================================================

RenderSystem::RenderSystem() : impl_(std::make_unique<Impl>()) {}
RenderSystem::~RenderSystem() = default;
RenderSystem::RenderSystem(RenderSystem&&) noexcept = default;
RenderSystem& RenderSystem::operator=(RenderSystem&&) noexcept = default;

// ============================================================
// Capability and quality (§18.1)
// ============================================================

void RenderSystem::set_capability_report(const CapabilityReport& report) {
    impl_->capabilities = report;
}

const CapabilityReport& RenderSystem::capabilities() const noexcept { return impl_->capabilities; }

QualityState RenderSystem::request_quality(const QualityPreset preset) {
    QualitySettings candidate = quality_settings_for_preset(preset);
    // Clamp presentation values to detected limits without altering structural limits.
    if (candidate.anisotropy > 1.0f && !impl_->capabilities.anisotropy) {
        candidate.anisotropy = 1.0f;
    }
    impl_->pending = candidate;
    impl_->quality_state = QualityState::Requested;
    impl_->failure_reason.clear();
    return impl_->quality_state;
}

QualityState RenderSystem::request_render_scale(const float scale) {
    if (scale != 1.0f && scale != 0.875f && scale != 0.75f) {
        impl_->quality_state = QualityState::Failed;
        impl_->failure_reason = "Unsupported render scale; expected 1.0, 0.875, or 0.75";
        return impl_->quality_state;
    }
    impl_->pending.render_scale = scale;
    impl_->quality_state = QualityState::Requested;
    impl_->failure_reason.clear();
    return impl_->quality_state;
}

QualityState RenderSystem::request_reduced_atmosphere(const bool enabled) {
    impl_->pending.reduced_atmosphere = enabled;
    impl_->quality_state = QualityState::Requested;
    impl_->failure_reason.clear();
    return impl_->quality_state;
}

void RenderSystem::commit_quality() {
    if (!impl_->injected_failure.empty()) {
        impl_->failure_reason = impl_->injected_failure;
        impl_->injected_failure.clear();
        impl_->quality_state = QualityState::Failed;
        impl_->pending = impl_->active;  // roll back the pending request
        return;
    }
    impl_->quality_state = QualityState::Applying;
    impl_->active = impl_->pending;
    impl_->quality_state = QualityState::Active;
    impl_->failure_reason.clear();
}

QualityState RenderSystem::quality_state() const noexcept { return impl_->quality_state; }
const QualitySettings& RenderSystem::active_quality() const noexcept { return impl_->active; }
const QualitySettings& RenderSystem::pending_quality() const noexcept { return impl_->pending; }
const std::string& RenderSystem::quality_failure_reason() const noexcept { return impl_->failure_reason; }

void RenderSystem::inject_quality_failure(const std::string& reason) {
    impl_->injected_failure = reason;
}

// ============================================================
// Shader preprocessing (§8.4)
// ============================================================

void RenderSystem::set_shader_source(const std::string& name, const std::string& source) {
    impl_->preprocessor.set_source(name, source);
}

Status RenderSystem::preprocess_shader(
    const std::string& entry_name,
    const ShaderStage stage,
    const VariantSelection& variant,
    const bool web,
    std::string& out_source
) {
    const detail::PreprocessResult result =
        impl_->preprocessor.process(entry_name, stage, variant.options, web);
    impl_->diagnostics = result.diagnostics;
    if (!result.ok) {
        std::string message = "Shader preprocessing failed";
        if (!result.diagnostics.empty()) { message += ": " + result.diagnostics.front().message; }
        return Status::failure(StatusCode::shader_compilation_failed, message);
    }
    out_source = result.source;
    return Status::success();
}

// ============================================================
// Shader packages (§8.4)
// ============================================================

Status RenderSystem::register_shader_package(
    const ShaderPackageDecl& decl,
    ShaderPackageHandle& out_handle
) {
    impl_->diagnostics.clear();
    const auto fail = [this](const std::string& msg) {
        impl_->diagnostics.push_back({msg, "<shader-package>", 0, 0});
        return Status::failure(StatusCode::invalid_argument, msg);
    };

    if (decl.name.empty()) { return fail("Shader package requires a name"); }
    if (decl.vertex_source.empty() || decl.fragment_source.empty()) {
        return fail("Shader package '" + decl.name + "' requires vertex and fragment stages");
    }

    // Vertex contract: Position required, unique locations.
    bool has_position = false;
    std::unordered_set<int> locations;
    for (const auto& attr : decl.vertex_contract) {
        if (attr.semantic == VertexSemantic::Position) { has_position = true; }
        if (!locations.insert(attr.location).second) {
            return fail("Duplicate vertex attribute location in '" + decl.name + "'");
        }
    }
    if (!has_position) {
        return fail("Shader package '" + decl.name + "' must declare a Position attribute");
    }

    // Uniform blocks: unique names and bindings.
    std::unordered_set<std::string> block_names;
    std::unordered_set<int> bindings;
    for (const auto& block : decl.uniform_blocks) {
        if (!block_names.insert(block.name).second) {
            return fail("Duplicate uniform block '" + block.name + "' in '" + decl.name + "'");
        }
        if (!bindings.insert(block.binding).second) {
            return fail("Duplicate uniform block binding in '" + decl.name + "'");
        }
    }

    // Parameters: unique names, valid array sizes.
    std::unordered_set<std::string> param_names;
    for (const auto& p : decl.parameters) {
        if (p.name.empty()) { return fail("Empty parameter name in '" + decl.name + "'"); }
        if (!param_names.insert(p.name).second) {
            return fail("Duplicate parameter '" + p.name + "' in '" + decl.name + "'");
        }
        if (p.array_size < 1) {
            return fail("Parameter '" + p.name + "' has an invalid array size");
        }
    }

    // Texture slots: unique names and units.
    std::unordered_set<std::string> slot_names;
    std::unordered_set<int> units;
    for (const auto& slot : decl.texture_slots) {
        if (!slot_names.insert(slot.name).second) {
            return fail("Duplicate texture slot '" + slot.name + "' in '" + decl.name + "'");
        }
        if (!units.insert(slot.unit).second) {
            return fail("Duplicate texture unit in '" + decl.name + "'");
        }
    }

    // Variant dimensions: unique names, non-empty options.  Variant count
    // contributes to the linked-program budget (§8.4).
    int variant_count = 1;
    std::unordered_set<std::string> dim_names;
    for (const auto& dim : decl.variant_dimensions) {
        if (!dim_names.insert(dim.name).second) {
            return fail("Duplicate variant dimension '" + dim.name + "' in '" + decl.name + "'");
        }
        if (dim.options.empty()) {
            return fail("Variant dimension '" + dim.name + "' has no options");
        }
        variant_count *= static_cast<int>(dim.options.size());
    }

    if (impl_->linked_programs + variant_count > impl_->capabilities.max_linked_programs) {
        return fail(
            "Shader variant budget overflow registering '" + decl.name + "' (" +
            std::to_string(impl_->linked_programs + variant_count) + " > " +
            std::to_string(impl_->capabilities.max_linked_programs) + ")");
    }

    PackageRecord record;
    record.decl = decl;
    record.variant_count = variant_count;
    record.program_base = impl_->linked_programs;
    impl_->linked_programs += variant_count;

    out_handle = impl_->package_pool.acquire();
    Impl::ensure_slot(impl_->packages, out_handle.index);
    impl_->packages[out_handle.index] = std::move(record);
    return Status::success();
}

const ShaderPackageDecl* RenderSystem::shader_package(ShaderPackageHandle handle) const {
    const PackageRecord* record = impl_->package(handle);
    return record ? &record->decl : nullptr;
}

bool RenderSystem::find_parameter(
    ShaderPackageHandle handle,
    const std::string& name,
    ShaderParamDecl& out
) const {
    const PackageRecord* record = impl_->package(handle);
    if (record == nullptr) { return false; }
    const ShaderParamDecl* decl = impl_->find_param_decl(*record, name);
    if (decl == nullptr) { return false; }
    out = *decl;
    return true;
}

int RenderSystem::variant_key(ShaderPackageHandle handle, const VariantSelection& sel) const {
    const PackageRecord* record = impl_->package(handle);
    if (record == nullptr) { return -1; }
    const auto& dims = record->decl.variant_dimensions;
    int key = 0;
    int radix = 1;
    for (const auto& dim : dims) {
        // Find the selected option for this dimension.
        std::string chosen = dim.options.front();
        bool provided = false;
        for (const auto& [n, v] : sel.options) {
            if (n == dim.name) { chosen = v; provided = true; break; }
        }
        (void)provided;
        int option_index = -1;
        for (std::size_t i = 0; i < dim.options.size(); ++i) {
            if (dim.options[i] == chosen) { option_index = static_cast<int>(i); break; }
        }
        if (option_index < 0) {
            return -1;  // unknown variant option
        }
        key += option_index * radix;
        radix *= static_cast<int>(dim.options.size());
    }
    // Reject options that name an unknown dimension.
    for (const auto& [n, v] : sel.options) {
        (void)v;
        bool known = false;
        for (const auto& dim : dims) {
            if (dim.name == n) { known = true; break; }
        }
        if (!known) { return -1; }
    }
    return key;
}

int RenderSystem::linked_program_count() const noexcept { return impl_->linked_programs; }

// ============================================================
// Materials (§9.2)
// ============================================================

Status RenderSystem::create_material(const MaterialDesc& desc, MaterialHandle& out_handle) {
    impl_->diagnostics.clear();
    PackageRecord* pkg = impl_->package(desc.package);
    if (pkg == nullptr) {
        return Status::failure(StatusCode::invalid_argument, "Material references an invalid shader package");
    }

    MaterialRecord record;
    record.package = desc.package;
    record.queue = desc.override_pipeline ? desc.pipeline.queue : pkg->decl.pipeline.queue;

    // Seed defaults from the package declaration.
    for (const auto& p : pkg->decl.parameters) {
        record.parameters[p.name] = p.default_value;
    }

    // Apply and validate parameter overrides.
    for (const auto& binding : desc.parameters) {
        const ShaderParamDecl* decl = impl_->find_param_decl(*pkg, binding.name);
        if (decl == nullptr) {
            const std::string msg = "Unknown material parameter '" + binding.name + "'";
            impl_->diagnostics.push_back({msg, pkg->decl.name, 0, 0});
            return Status::failure(StatusCode::invalid_argument, msg);
        }
        if (decl->type != binding.value.type) {
            const std::string msg = "Type mismatch for parameter '" + binding.name + "' (expected " +
                param_type_name(decl->type) + ")";
            impl_->diagnostics.push_back({msg, pkg->decl.name, 0, 0});
            return Status::failure(StatusCode::invalid_argument, msg);
        }
        record.parameters[binding.name] = binding.value;
    }

    // Validate texture bindings.
    for (const auto& tex : desc.textures) {
        if (!impl_->has_texture_slot(*pkg, tex.slot)) {
            const std::string msg = "Unknown texture slot '" + tex.slot + "'";
            impl_->diagnostics.push_back({msg, pkg->decl.name, 0, 0});
            return Status::failure(StatusCode::invalid_argument, msg);
        }
        record.textures[tex.slot] = tex.texture;
    }

    out_handle = impl_->material_pool.acquire();
    Impl::ensure_slot(impl_->materials, out_handle.index);
    impl_->materials[out_handle.index] = std::move(record);
    return Status::success();
}

Status RenderSystem::create_material_instance(
    const MaterialInstanceDesc& desc,
    MaterialInstanceHandle& out_handle
) {
    impl_->diagnostics.clear();
    MaterialRecord* base = impl_->material(desc.base);
    if (base == nullptr) {
        return Status::failure(StatusCode::invalid_argument, "Material instance references an invalid material");
    }
    PackageRecord* pkg = impl_->package(base->package);
    if (pkg == nullptr) {
        return Status::failure(StatusCode::invalid_state, "Material instance base has no valid package");
    }

    InstanceRecord record;
    record.base = desc.base;
    record.package = base->package;
    record.queue = base->queue;

    for (const auto& binding : desc.parameter_overrides) {
        const ShaderParamDecl* decl = impl_->find_param_decl(*pkg, binding.name);
        if (decl == nullptr || decl->type != binding.value.type) {
            const std::string msg = "Invalid instance override '" + binding.name + "'";
            impl_->diagnostics.push_back({msg, pkg->decl.name, 0, 0});
            return Status::failure(StatusCode::invalid_argument, msg);
        }
        record.overrides[binding.name] = binding.value;
    }
    for (const auto& tex : desc.texture_overrides) {
        if (!impl_->has_texture_slot(*pkg, tex.slot)) {
            const std::string msg = "Invalid instance texture slot '" + tex.slot + "'";
            impl_->diagnostics.push_back({msg, pkg->decl.name, 0, 0});
            return Status::failure(StatusCode::invalid_argument, msg);
        }
        record.textures[tex.slot] = tex.texture;
    }

    out_handle = impl_->instance_pool.acquire();
    Impl::ensure_slot(impl_->instances, out_handle.index);
    impl_->instances[out_handle.index] = std::move(record);
    return Status::success();
}

Status RenderSystem::set_instance_parameter(
    MaterialInstanceHandle instance,
    const std::string& name,
    const ShaderParamValue& value
) {
    InstanceRecord* record = impl_->instance(instance);
    if (record == nullptr) {
        return Status::failure(StatusCode::invalid_argument, "Invalid material instance handle");
    }
    PackageRecord* pkg = impl_->package(record->package);
    if (pkg == nullptr) {
        return Status::failure(StatusCode::invalid_state, "Material instance has no valid package");
    }
    const ShaderParamDecl* decl = impl_->find_param_decl(*pkg, name);
    if (decl == nullptr) {
        // Preserve previous valid values; reject the update.
        return Status::failure(StatusCode::invalid_argument, "Unknown parameter '" + name + "'");
    }
    if (decl->type != value.type) {
        return Status::failure(
            StatusCode::invalid_argument,
            "Type mismatch for parameter '" + name + "'");
    }
    record->overrides[name] = value;
    return Status::success();
}

bool RenderSystem::instance_parameter(
    MaterialInstanceHandle instance,
    const std::string& name,
    ShaderParamValue& out
) const {
    const InstanceRecord* record = impl_->instance(instance);
    if (record == nullptr) { return false; }
    const auto override_it = record->overrides.find(name);
    if (override_it != record->overrides.end()) {
        out = override_it->second;
        return true;
    }
    const MaterialRecord* base = nullptr;
    if (impl_->material_pool.is_valid(record->base)) {
        base = &impl_->materials[record->base.index];
    }
    if (base != nullptr) {
        const auto base_it = base->parameters.find(name);
        if (base_it != base->parameters.end()) {
            out = base_it->second;
            return true;
        }
    }
    return false;
}

// ============================================================
// Meshes / textures / samplers / targets
// ============================================================

Status RenderSystem::create_mesh(const MeshDesc& desc, MeshHandle& out_handle, MeshInfo& out_info) {
    if (desc.vertex_count == 0) {
        return Status::failure(StatusCode::invalid_argument, "Mesh requires at least one vertex");
    }
    bool has_position = false;
    for (const auto& attr : desc.layout.attributes) {
        if (attr.semantic == VertexSemantic::Position) { has_position = true; }
    }
    if (!has_position) {
        return Status::failure(StatusCode::invalid_argument, "Mesh layout must include Position");
    }
    if (desc.layout.stride_floats > 0) {
        const std::size_t expected =
            static_cast<std::size_t>(desc.vertex_count) * desc.layout.stride_floats;
        if (desc.vertex_data.size() != expected) {
            return Status::failure(
                StatusCode::invalid_argument,
                "Mesh vertex_data size does not match vertex_count * stride");
        }
    }

    MeshInfo info;
    info.vertex_count = desc.vertex_count;
    info.topology = desc.topology;
    info.bounds = desc.bounds;
    if (!desc.indices.empty()) {
        for (const std::uint32_t idx : desc.indices) {
            if (idx >= desc.vertex_count) {
                return Status::failure(StatusCode::invalid_argument, "Mesh index out of range");
            }
        }
        info.index_count = static_cast<std::uint32_t>(desc.indices.size());
        // Prefer 16-bit indices when the asset fits (§8.5).
        info.index_type = desc.vertex_count <= 65536 ? MeshIndexType::U16 : MeshIndexType::U32;
    } else {
        info.index_count = 0;
        info.index_type = MeshIndexType::None;
    }

    out_handle = impl_->mesh_pool.acquire();
    Impl::ensure_slot(impl_->meshes, out_handle.index);
    impl_->meshes[out_handle.index] = MeshRecord{info};
    out_info = info;
    return Status::success();
}

Status RenderSystem::create_texture(const TextureDesc& desc, TextureHandle& out_handle) {
    if (desc.width <= 0 || desc.height <= 0) {
        return Status::failure(StatusCode::invalid_argument, "Texture dimensions must be positive");
    }
    if (desc.width > impl_->capabilities.max_texture_size
        || desc.height > impl_->capabilities.max_texture_size) {
        return Status::failure(StatusCode::invalid_argument, "Texture exceeds max texture size");
    }
    std::uint64_t bytes =
        static_cast<std::uint64_t>(desc.width) * static_cast<std::uint64_t>(desc.height)
        * format_bpp(desc.format);
    if (desc.generate_mips) {
        // Full mip chain adds ~1/3 of the base allocation.
        bytes += bytes / 3;
    }

    out_handle = impl_->texture_pool.acquire();
    Impl::ensure_slot(impl_->textures, out_handle.index);
    impl_->textures[out_handle.index] = TextureRecord{bytes};
    impl_->texture_bytes += bytes;
    return Status::success();
}

Status RenderSystem::create_sampler(const SamplerDesc& desc, SamplerHandle& out_handle) {
    if (desc.anisotropy < 1.0f) {
        return Status::failure(StatusCode::invalid_argument, "Sampler anisotropy must be >= 1.0");
    }
    out_handle = impl_->sampler_pool.acquire();
    Impl::ensure_slot(impl_->samplers, out_handle.index);
    impl_->samplers[out_handle.index] = 1;
    return Status::success();
}

Status RenderSystem::create_render_target(
    const RenderTargetDesc& desc,
    RenderTargetHandle& out_handle
) {
    if (desc.relative_to_primary) {
        if (desc.relative_scale <= 0.0f) {
            return Status::failure(StatusCode::invalid_argument, "Relative render target needs scale > 0");
        }
    } else if (desc.fixed_width <= 0 || desc.fixed_height <= 0) {
        return Status::failure(StatusCode::invalid_argument, "Fixed render target needs positive dimensions");
    }
    out_handle = impl_->target_pool.acquire();
    Impl::ensure_slot(impl_->targets, out_handle.index);
    impl_->targets[out_handle.index] = TargetRecord{desc};
    return Status::success();
}

bool RenderSystem::render_target_size(
    RenderTargetHandle handle,
    int primary_width,
    int primary_height,
    int& out_width,
    int& out_height
) const {
    if (!impl_->target_pool.is_valid(handle)) { return false; }
    const RenderTargetDesc& desc = impl_->targets[handle.index].desc;
    if (desc.relative_to_primary) {
        out_width = std::max(1, static_cast<int>(static_cast<float>(primary_width) * desc.relative_scale));
        out_height = std::max(1, static_cast<int>(static_cast<float>(primary_height) * desc.relative_scale));
    } else {
        out_width = desc.fixed_width;
        out_height = desc.fixed_height;
    }
    return true;
}

std::uint64_t RenderSystem::texture_memory_bytes() const noexcept { return impl_->texture_bytes; }

// ============================================================
// Render-view dependency validation (§8.6)
// ============================================================

ViewGraphResult RenderSystem::validate_views(const std::vector<RenderViewDesc>& views) const {
    ViewGraphResult result;
    const auto fail = [&result](ViewGraphError error, const std::string& message) {
        result.error = error;
        result.message = message;
        result.ordered_view_ids.clear();
        return result;
    };

    // Index by id, detect duplicate ids and duplicate target writers.
    std::unordered_map<RenderViewId, std::size_t> id_to_index;
    std::unordered_set<std::uint32_t> written_targets;  // offscreen target indices
    int primary_count = 0;
    for (std::size_t i = 0; i < views.size(); ++i) {
        const RenderViewDesc& v = views[i];
        if (!id_to_index.insert({v.id, i}).second) {
            return fail(ViewGraphError::DuplicateWriter,
                "Duplicate render-view id " + std::to_string(v.id));
        }
        if (v.target.is_valid()) {
            if (!impl_->target_pool.is_valid(v.target)) {
                return fail(ViewGraphError::MissingTarget,
                    "Render view " + std::to_string(v.id) + " targets a missing render target");
            }
            if (!written_targets.insert(v.target.index).second) {
                return fail(ViewGraphError::DuplicateWriter,
                    "Two render views write the same target (view " + std::to_string(v.id) + ")");
            }
        } else {
            ++primary_count;
        }
    }
    if (primary_count == 0 && !views.empty()) {
        return fail(ViewGraphError::MissingTarget, "No primary render view present");
    }
    if (primary_count > 1) {
        return fail(ViewGraphError::DuplicateWriter, "More than one primary render view");
    }

    // Validate sampling edges and detect read/write alias and sampling primary.
    for (const RenderViewDesc& v : views) {
        for (const RenderViewId sampled : v.samples_views) {
            if (sampled == v.id) {
                return fail(ViewGraphError::ReadWriteAlias,
                    "Render view " + std::to_string(v.id) + " samples itself");
            }
            const auto it = id_to_index.find(sampled);
            if (it == id_to_index.end()) {
                return fail(ViewGraphError::MissingView,
                    "Render view " + std::to_string(v.id) + " samples missing view " +
                    std::to_string(sampled));
            }
            const RenderViewDesc& producer = views[it->second];
            if (!producer.target.is_valid()) {
                return fail(ViewGraphError::SampleBeforeProduce,
                    "Render view " + std::to_string(v.id) +
                    " samples the primary view " + std::to_string(sampled));
            }
            if (v.target.is_valid() && producer.target == v.target) {
                return fail(ViewGraphError::ReadWriteAlias,
                    "Render view " + std::to_string(v.id) +
                    " samples the target it writes");
            }
        }
    }

    // Kahn topological sort; producers before consumers, primary last,
    // deterministic by stable view id (§8.6).
    std::vector<int> indegree(views.size(), 0);
    std::vector<std::vector<std::size_t>> edges(views.size());  // producer -> consumers
    for (std::size_t i = 0; i < views.size(); ++i) {
        for (const RenderViewId sampled : views[i].samples_views) {
            const std::size_t producer = id_to_index[sampled];
            edges[producer].push_back(i);
            ++indegree[i];
        }
    }

    // Ready set ordered by (is_primary, id) so the primary view resolves last.
    const auto worse = [&views](std::size_t a, std::size_t b) {
        const bool pa = !views[a].target.is_valid();
        const bool pb = !views[b].target.is_valid();
        if (pa != pb) { return pa > pb; }  // primaries sort after offscreen
        return views[a].id > views[b].id;
    };

    std::vector<std::size_t> ready;
    for (std::size_t i = 0; i < views.size(); ++i) {
        if (indegree[i] == 0) { ready.push_back(i); }
    }
    while (!ready.empty()) {
        std::size_t best = 0;
        for (std::size_t k = 1; k < ready.size(); ++k) {
            if (worse(ready[best], ready[k])) { best = k; }
        }
        const std::size_t node = ready[best];
        ready.erase(ready.begin() + static_cast<std::ptrdiff_t>(best));
        result.ordered_view_ids.push_back(views[node].id);
        for (const std::size_t consumer : edges[node]) {
            if (--indegree[consumer] == 0) { ready.push_back(consumer); }
        }
    }

    if (result.ordered_view_ids.size() != views.size()) {
        return fail(ViewGraphError::Cycle, "Render-view dependency cycle detected");
    }
    return result;
}

// ============================================================
// Frame submission: culling, sorting, instancing (§8.2)
// ============================================================

std::vector<std::uint32_t> RenderSystem::build_view(
    const RenderViewDesc& view,
    std::vector<RenderSubmission>& submissions
) {
    std::vector<std::uint32_t> order;
    ++impl_->counters.views;

    const Mat4 view_proj = view.projection * view.view;
    impl_->last_view_proj = view_proj;
    const Frustum frustum = frustum_from_view_proj(view_proj);

    struct Item {
        std::uint32_t index;
        RenderQueueId queue;
        std::uint32_t program;
        std::uint32_t material;
        std::uint32_t mesh;
        float depth;
    };
    std::vector<Item> items;
    items.reserve(submissions.size());

    for (std::uint32_t i = 0; i < submissions.size(); ++i) {
        RenderSubmission& s = submissions[i];
        ++impl_->counters.submitted;

        if (!s.visible || (s.layer_mask & view.layer_mask) == 0) {
            ++impl_->counters.culled;
            continue;
        }
        if (s.world_bounds.is_valid() && !frustum_intersects_aabb(frustum, s.world_bounds)) {
            ++impl_->counters.culled;
            continue;
        }

        const InstanceRecord* inst = impl_->instance(s.material);
        RenderQueueId queue = RenderQueueId::Opaque;
        std::uint32_t program = 0;
        std::uint32_t material_id = s.material.index;
        if (inst != nullptr) {
            queue = inst->queue;
            program = inst->package.index;
        }

        // View-space depth (camera looks down -Z); larger = farther.
        const Vec3 center = s.world_bounds.is_valid()
            ? s.world_bounds.center()
            : transform_point(s.transform, Vec3::zero());
        const Vec4 view_space = view.view * Vec4(center, 1.0f);
        const float depth = -view_space.z;
        s.depth = depth;

        items.push_back({i, queue, program, material_id, s.mesh.index, depth});
    }

    const auto queue_rank = [](RenderQueueId q) {
        switch (q) {
            case RenderQueueId::Opaque: return 0;
            case RenderQueueId::Masked: return 1;
            case RenderQueueId::Transparent: return 2;
        }
        return 0;
    };

    std::sort(items.begin(), items.end(), [&](const Item& a, const Item& b) {
        const int ra = queue_rank(a.queue);
        const int rb = queue_rank(b.queue);
        if (ra != rb) { return ra < rb; }
        if (a.queue == RenderQueueId::Transparent) {
            // Back-to-front.
            if (a.depth != b.depth) { return a.depth > b.depth; }
        } else {
            // Opaque/masked: group by program/material/mesh, then front-to-back.
            if (a.program != b.program) { return a.program < b.program; }
            if (a.material != b.material) { return a.material < b.material; }
            if (a.mesh != b.mesh) { return a.mesh < b.mesh; }
            if (a.depth != b.depth) { return a.depth < b.depth; }
        }
        return a.index < b.index;
    });

    // Walk the sorted list, accumulate counters, and group instanced batches.
    bool first = true;
    std::uint32_t last_program = 0;
    std::uint32_t last_material = 0;
    std::uint32_t last_mesh = 0;
    bool batch_open = false;
    for (const Item& it : items) {
        order.push_back(it.index);
        ++impl_->counters.drawn;

        const bool same_batch = batch_open && it.program == last_program
            && it.material == last_material && it.mesh == last_mesh
            && it.queue != RenderQueueId::Transparent;
        if (same_batch) {
            // Folded into the current instanced batch; no new draw call.
        } else {
            ++impl_->counters.draw_calls;
            if (first || it.program != last_program) {
                ++impl_->counters.program_binds;
            }
            if (first || it.program != last_program || it.material != last_material) {
                ++impl_->counters.state_changes;
            }
            batch_open = true;
        }

        const MeshRecord* mesh = impl_->mesh(MeshHandle{it.mesh, impl_->mesh_pool.current_generation(it.mesh)});
        if (mesh != nullptr && mesh->info.topology == PrimitiveTopology::Triangles) {
            const std::uint32_t verts = mesh->info.index_count > 0
                ? mesh->info.index_count
                : mesh->info.vertex_count;
            impl_->counters.triangles += verts / 3;
        }

        last_program = it.program;
        last_material = it.material;
        last_mesh = it.mesh;
        first = false;
    }

    // Count distinct instanced batches (draw calls that fold >1 submission).
    impl_->counters.instanced_batches = 0;
    {
        std::size_t k = 0;
        while (k < items.size()) {
            std::size_t j = k + 1;
            while (j < items.size()
                   && items[j].queue != RenderQueueId::Transparent
                   && items[j].program == items[k].program
                   && items[j].material == items[k].material
                   && items[j].mesh == items[k].mesh) {
                ++j;
            }
            if (j - k > 1) { ++impl_->counters.instanced_batches; }
            k = j;
        }
    }

    return order;
}

const RenderCounters& RenderSystem::counters() const noexcept { return impl_->counters; }
void RenderSystem::reset_counters() noexcept { impl_->counters.reset(); }
Mat4 RenderSystem::last_view_proj() const noexcept { return impl_->last_view_proj; }

const std::vector<ShaderDiagnostic>& RenderSystem::last_diagnostics() const noexcept {
    return impl_->diagnostics;
}

// ============================================================
// Lighting (E5f)
// ============================================================

void RenderSystem::set_directional_light(const DirectionalLight& light) noexcept {
    impl_->directional_light = light;
}
void RenderSystem::set_ambient_light(const AmbientLight& light) noexcept {
    impl_->ambient_light = light;
}
DirectionalLight RenderSystem::directional_light() const noexcept {
    return impl_->directional_light;
}
AmbientLight RenderSystem::ambient_light() const noexcept {
    return impl_->ambient_light;
}

// ============================================================
// Post-processing profiles (E5f)
// ============================================================

void RenderSystem::set_post_profile(int id, const PostProcessingProfile& profile) noexcept {
    if (id < 0 || id >= Impl::k_max_profiles) { return; }
    impl_->post_profiles[id] = profile;
}
PostProcessingProfile RenderSystem::post_profile(int id) const noexcept {
    if (id < 0 || id >= Impl::k_max_profiles) { return {}; }
    return impl_->post_profiles[id];
}

// ============================================================
// Active camera FOV (E5f)
// ============================================================

void  RenderSystem::set_active_camera_fov(float fov) noexcept {
    if (fov > 0.0f) { impl_->active_camera_fov = fov; }
}
float RenderSystem::active_camera_fov() const noexcept { return impl_->active_camera_fov; }

// ============================================================
// Built-in shader registration (E5f)
// ============================================================

Status RenderSystem::register_built_in_shaders() {
    using namespace detail;

    // Register shared include sources.
    impl_->preprocessor.set_source("colorspace.glsl", k_colorspace_glsl);
    impl_->preprocessor.set_source("lighting.glsl",   k_lighting_glsl);
    impl_->preprocessor.set_source("shadow.glsl",     k_shadow_glsl);

    // Register package entry-point sources (preprocessed by name).
    impl_->preprocessor.set_source("mgl3d.standard.vert",     k_standard_vert);
    impl_->preprocessor.set_source("mgl3d.standard.frag",     k_standard_frag);
    impl_->preprocessor.set_source("mgl3d.unlit.vert",        k_unlit_vert);
    impl_->preprocessor.set_source("mgl3d.unlit.frag",        k_unlit_frag);
    impl_->preprocessor.set_source("mgl3d.shadow_depth.vert", k_shadow_depth_vert);
    impl_->preprocessor.set_source("mgl3d.shadow_depth.frag", k_shadow_depth_frag);
    impl_->preprocessor.set_source("mgl3d.debug_draw.vert",   k_debug_draw_vert);
    impl_->preprocessor.set_source("mgl3d.debug_draw.frag",   k_debug_draw_frag);
    impl_->preprocessor.set_source("mgl3d.particle.vert",     k_particle_vert);
    impl_->preprocessor.set_source("mgl3d.particle.frag",     k_particle_frag);
    impl_->preprocessor.set_source("mgl3d.fullscreen.vert",   k_fullscreen_vert);
    impl_->preprocessor.set_source("mgl3d.tonemap.frag",      k_tonemap_frag);
    impl_->preprocessor.set_source("mgl3d.bloom_threshold.frag",  k_bloom_threshold_frag);
    impl_->preprocessor.set_source("mgl3d.bloom_blur.frag",       k_bloom_blur_frag);
    impl_->preprocessor.set_source("mgl3d.bloom_composite.frag",  k_bloom_composite_frag);
    impl_->preprocessor.set_source("mgl3d.composite.frag",    k_composite_frag);
    impl_->preprocessor.set_source("mgl3d.fxaa.frag",         k_fxaa_frag);

    // Register shader packages.  Vertex contracts for each package declare the
    // attributes actually used so the budget validator has accurate counts.
    const auto reg = [this](ShaderPackageDecl decl) -> Status {
        ShaderPackageHandle h{};
        return register_shader_package(decl, h);
    };

    // mgl3d.standard — PBR lit
    {
        ShaderPackageDecl d;
        d.name = "mgl3d.standard";
        d.vertex_source   = k_standard_vert;
        d.fragment_source = k_standard_frag;
        d.vertex_contract = {
            {VertexSemantic::Position, 0},
            {VertexSemantic::Normal,   1},
            {VertexSemantic::Tangent,  2},
            {VertexSemantic::TexCoord0,3},
        };
        d.pipeline.alpha_mode  = AlphaMode::Opaque;
        d.variant_dimensions = {
            {"BASE_COLOR_TEX",        {"0", "1"}},
            {"NORMAL_TEX",            {"0", "1"}},
            {"METALLIC_ROUGHNESS_TEX",{"0", "1"}},
            {"SHADOW",                {"0", "1"}},
        };
        Status s = reg(d);
        if (!s.is_ok()) { return s; }
    }

    // mgl3d.unlit
    {
        ShaderPackageDecl d;
        d.name = "mgl3d.unlit";
        d.vertex_source   = k_unlit_vert;
        d.fragment_source = k_unlit_frag;
        d.vertex_contract = {
            {VertexSemantic::Position, 0},
            {VertexSemantic::TexCoord0,3},
        };
        d.pipeline.unlit = true;
        d.variant_dimensions = {
            {"BASE_COLOR_TEX", {"0", "1"}},
        };
        Status s = reg(d);
        if (!s.is_ok()) { return s; }
    }

    // mgl3d.shadow_depth
    {
        ShaderPackageDecl d;
        d.name = "mgl3d.shadow_depth";
        d.vertex_source   = k_shadow_depth_vert;
        d.fragment_source = k_shadow_depth_frag;
        d.vertex_contract = {{VertexSemantic::Position, 0}};
        d.pipeline.depth_func  = DepthFunc::Less;
        Status s = reg(d);
        if (!s.is_ok()) { return s; }
    }

    // mgl3d.debug_draw
    {
        ShaderPackageDecl d;
        d.name = "mgl3d.debug_draw";
        d.vertex_source   = k_debug_draw_vert;
        d.fragment_source = k_debug_draw_frag;
        d.vertex_contract = {
            {VertexSemantic::Position, 0},
            {VertexSemantic::Color0,   4},
        };
        d.pipeline.depth_test  = false;
        Status s = reg(d);
        if (!s.is_ok()) { return s; }
    }

    // mgl3d.particle
    {
        ShaderPackageDecl d;
        d.name = "mgl3d.particle";
        d.vertex_source   = k_particle_vert;
        d.fragment_source = k_particle_frag;
        d.vertex_contract = {
            {VertexSemantic::Position, 0},
        };
        d.pipeline.alpha_mode = AlphaMode::Blend;
        d.pipeline.blend      = BlendMode::AlphaBlend;
        d.pipeline.cull       = CullMode::None;
        d.pipeline.depth_write = false;
        d.variant_dimensions  = {
            {"ADDITIVE", {"0", "1"}},
        };
        Status s = reg(d);
        if (!s.is_ok()) { return s; }
    }

    return Status::success();
}

// ============================================================
// Program compilation (E5f)
// ============================================================

Status RenderSystem::compile_programs() {
    bool all_ok = true;
    impl_->compile_results.clear();
    impl_->diagnostics.clear();

    for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(impl_->packages.size()); ++i) {
        const PackageRecord& rec = impl_->packages[i];
        if (rec.decl.name.empty()) { continue; }  // skip uninitialised slots
        ProgramCompileResult result;

        // Preprocess vertex stage
        const std::string vert_name = rec.decl.name + ".vert";
        if (impl_->preprocessor.has_source(vert_name)) {
            auto pr = impl_->preprocessor.process(vert_name, ShaderStage::Vertex, {}, false);
            if (!pr.ok) {
                result.succeeded = false;
                if (!pr.diagnostics.empty()) {
                    result.vertex_log = pr.diagnostics.front().message;
                    for (const auto& d : pr.diagnostics) { impl_->diagnostics.push_back(d); }
                }
                all_ok = false;
            }
        }

        // Preprocess fragment stage
        const std::string frag_name = rec.decl.name + ".frag";
        if (impl_->preprocessor.has_source(frag_name)) {
            auto pr = impl_->preprocessor.process(frag_name, ShaderStage::Fragment, {}, false);
            if (!pr.ok) {
                result.succeeded = false;
                if (!pr.diagnostics.empty()) {
                    result.fragment_log = pr.diagnostics.front().message;
                    for (const auto& d : pr.diagnostics) { impl_->diagnostics.push_back(d); }
                }
                all_ok = false;
            }
        }

        impl_->compile_results[i] = result;
    }

    if (!all_ok) {
        return Status::failure(StatusCode::shader_compilation_failed,
            "One or more shader packages failed preprocessing");
    }
    return Status::success();
}

Status RenderSystem::reload_program(ShaderPackageHandle h) {
    const PackageRecord* rec = impl_->package(h);
    if (rec == nullptr) {
        return Status::failure(StatusCode::invalid_argument, "Invalid shader package handle");
    }
    impl_->compile_results.erase(h.index);

    ProgramCompileResult result;
    const std::string vert_name = rec->decl.name + ".vert";
    if (impl_->preprocessor.has_source(vert_name)) {
        auto pr = impl_->preprocessor.process(vert_name, ShaderStage::Vertex, {}, false);
        if (!pr.ok) {
            result.succeeded = false;
            if (!pr.diagnostics.empty()) { result.vertex_log = pr.diagnostics.front().message; }
        }
    }
    const std::string frag_name = rec->decl.name + ".frag";
    if (impl_->preprocessor.has_source(frag_name)) {
        auto pr = impl_->preprocessor.process(frag_name, ShaderStage::Fragment, {}, false);
        if (!pr.ok) {
            result.succeeded = false;
            if (!pr.diagnostics.empty()) { result.fragment_log = pr.diagnostics.front().message; }
        }
    }

    impl_->compile_results[h.index] = result;
    return result.succeeded
        ? Status::success()
        : Status::failure(StatusCode::shader_compilation_failed, "Shader reload failed preprocessing");
}

ProgramCompileResult RenderSystem::program_compile_result(ShaderPackageHandle h) const noexcept {
    const auto it = impl_->compile_results.find(h.index);
    return (it != impl_->compile_results.end()) ? it->second : ProgramCompileResult{};
}

// ============================================================
// Render-side debug draw submission (E5f)
// ============================================================

void RenderSystem::submit_debug_line(Vec3 a, Vec3 b, Color color) noexcept {
    if (impl_->n_debug_lines >= Impl::k_max_debug_lines) { return; }
    if (impl_->debug_lines_buf.size() <= impl_->n_debug_lines) {
        impl_->debug_lines_buf.resize(impl_->n_debug_lines + 1);
    }
    impl_->debug_lines_buf[impl_->n_debug_lines++] = {a, b, color};
    ++impl_->counters.debug_lines;
}

void RenderSystem::submit_debug_aabb(Vec3 min_pt, Vec3 max_pt, Color color) noexcept {
    if (impl_->n_debug_aabbs >= Impl::k_max_debug_aabbs) { return; }
    if (impl_->debug_aabbs_buf.size() <= impl_->n_debug_aabbs) {
        impl_->debug_aabbs_buf.resize(impl_->n_debug_aabbs + 1);
    }
    impl_->debug_aabbs_buf[impl_->n_debug_aabbs++] = {min_pt, max_pt, color};
    ++impl_->counters.debug_aabbs;
}

void RenderSystem::submit_debug_sphere(Vec3 center, float radius, Color color) noexcept {
    if (impl_->n_debug_spheres >= Impl::k_max_debug_spheres) { return; }
    if (impl_->debug_spheres_buf.size() <= impl_->n_debug_spheres) {
        impl_->debug_spheres_buf.resize(impl_->n_debug_spheres + 1);
    }
    impl_->debug_spheres_buf[impl_->n_debug_spheres++] = {center, radius, color};
    ++impl_->counters.debug_spheres;
}

void RenderSystem::clear_debug_submissions() noexcept {
    impl_->n_debug_lines   = 0;
    impl_->n_debug_aabbs   = 0;
    impl_->n_debug_spheres = 0;
    impl_->counters.debug_lines   = 0;
    impl_->counters.debug_aabbs   = 0;
    impl_->counters.debug_spheres = 0;
}

// ============================================================
// Particle batch submission (E5f)
// ============================================================

void RenderSystem::submit_particle_batch(const ParticleBatchDesc& batch) noexcept {
    if (batch.particles == nullptr || batch.count == 0) { return; }
    impl_->particle_batches_buf.push_back(batch);
    ++impl_->counters.particle_batches;
    impl_->counters.particle_instances += batch.count;
}

void RenderSystem::clear_particle_submissions() noexcept {
    impl_->particle_batches_buf.clear();
    impl_->counters.particle_batches   = 0;
    impl_->counters.particle_instances = 0;
}

}  // namespace mgl3d
