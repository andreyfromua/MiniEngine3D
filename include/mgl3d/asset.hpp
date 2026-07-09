#pragma once

// ============================================================
// mgl3d/asset.hpp — Public asset system surface (E3)
//
// Covers §10 (asset system and .glb loading) plus asset-facing
// parts of §§7, 18, and 20.  All types are engine-owned values,
// typed generation handles, and opaque service classes.
// No third-party parser or image-decoder types appear here.
// ============================================================

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <mgl3d/export.hpp>
#include <mgl3d/handle.hpp>
#include <mgl3d/math.hpp>
#include <mgl3d/render.hpp>
#include <mgl3d/status.hpp>

namespace mgl3d {

class FileService;

// ============================================================
// Asset type and lifecycle state  (§10.1)
// ============================================================

enum class AssetType : std::uint8_t {
    Model,
    Texture,
    AudioClip,
};

enum class AssetState : std::uint8_t {
    Unloaded,
    Queued,
    Reading,
    Decoding,
    UploadPending,
    Ready,
    Failed,
    Releasing,
};

// ============================================================
// Typed asset handles  (§10.1)
// ============================================================

struct ModelTag {};
using ModelHandle = Handle<ModelTag>;

struct LoadSessionTag {};
using LoadSessionHandle = Handle<LoadSessionTag>;

// ============================================================
// Subresource identity and lookup  (§10.3)
// ============================================================

enum class SubresourceType : std::uint8_t {
    Scene,
    Node,
    MeshPrimitive,
    Material,
    Skin,
    Camera,
    Light,
    AnimationClip,
    TransformClip,
};

enum class SubresourceLookup : std::uint8_t {
    Found,
    NotFound,
    Ambiguous,
};

// Stable engine-owned per-subresource identity.
// local_id is non-zero for valid subresources and stable for
// the content-hash lifetime of the parent model.
struct SubresourceId {
    std::uint32_t local_id{0};
    SubresourceType type{SubresourceType::Node};
    std::uint32_t source_index{~std::uint32_t{0}};  // glTF source index (diagnostics)
    std::string source_name;                          // empty if unnamed in the source

    [[nodiscard]] bool is_valid() const noexcept { return local_id != 0; }
};

// ============================================================
// Subresource descriptors returned by ModelResource  (§10.2)
// ============================================================

// Transform node from the loaded scene graph.
struct ModelNode {
    SubresourceId id;
    Vec3 translation{0.0f, 0.0f, 0.0f};
    Quat rotation{};
    Vec3 scale{1.0f, 1.0f, 1.0f};
    std::int32_t parent_index{-1};          // -1 = root
    std::vector<std::int32_t> child_indices;
};

// One draw-ready mesh primitive.
struct ModelPrimitive {
    SubresourceId id;
    MeshHandle mesh;
    MaterialHandle material;
    MaterialInstanceHandle material_instance;
    std::int32_t node_index{-1};
    Aabb bounds;

    struct SkinVertex {
        Vec3 position{};
        Vec4 joints{};
        Vec4 weights{1.0f, 0.0f, 0.0f, 0.0f};
    };
    std::vector<SkinVertex> skin_vertices;
};

// Embedded camera  (§10.2, KHR_lights_punctual N/A here).
struct ModelCamera {
    SubresourceId id;
    bool is_perspective{true};
    // Perspective
    float yfov{0.7854f};       // radians; ~45 deg default
    float aspect_ratio{1.0f};
    float znear{0.01f};
    float zfar{1000.0f};
    // Orthographic
    float xmag{1.0f};
    float ymag{1.0f};
    std::int32_t node_index{-1};
};

// Embedded punctual light  (KHR_lights_punctual, §10.2).
struct ModelLight {
    enum class Type : std::uint8_t { Directional, Point, Spot };
    SubresourceId id;
    Type type{Type::Directional};
    Color color{Color::white()};
    float intensity{1.0f};
    float range{0.0f};           // 0 = infinite (directional / point without range)
    float spot_inner_cone{0.0f};
    float spot_outer_cone{0.7854f};
    std::int32_t node_index{-1};
};

// ============================================================
// Skeletal animation data types  (§11.1, §11.2)
// ============================================================

// One joint in a skin.  parent_joint_index is within the parent skin's
// joints array (-1 = root joint).
struct ModelJoint {
    SubresourceId id;
    std::int32_t  parent_joint_index{-1};
    Mat4          inverse_bind{Mat4::identity()};
};

// One skin (skeleton) extracted from a GLB.
struct ModelSkin {
    SubresourceId           id;
    std::vector<ModelJoint> joints;
};

// Channel target axis (translation, rotation, or scale).
enum class AnimChannelTarget : std::uint8_t {
    Translation,
    Rotation,
    Scale,
};

// Interpolation method per glTF sampler.
enum class AnimInterpolation : std::uint8_t {
    Step,
    Linear,
    CubicSpline,
};

// One glTF animation sampler: time inputs + value outputs (packed floats).
// For CubicSpline, output count = 3 × key count
// (in-tangent, value, out-tangent per key).
struct AnimSampler {
    AnimInterpolation   interpolation{AnimInterpolation::Linear};
    std::vector<float>  times;   // keyframe timestamps in seconds
    std::vector<float>  values;  // packed floats; stride depends on interpolation+target
};

// One channel targeting a skeleton joint.
struct AnimChannel {
    std::uint32_t      joint_index{0};
    AnimChannelTarget  target{AnimChannelTarget::Translation};
    std::uint32_t      sampler_index{0};
};

// Skeletal animation clip extracted from a GLB animation (§11.1).
// skin_index indexes into ModelResource::skins.
struct ModelAnimClip {
    SubresourceId            id;
    float                    duration{0.0f};
    std::uint32_t            skin_index{~std::uint32_t{0}};
    std::vector<AnimSampler> samplers;
    std::vector<AnimChannel> channels;
};

// One channel targeting a scene node (non-joint transform animation).
struct TransformChannel {
    std::uint32_t      node_index{0};   // index into ModelResource::nodes
    AnimChannelTarget  target{AnimChannelTarget::Translation};
    std::uint32_t      sampler_index{0};
};

// Node-transform animation clip (§11.6).
struct ModelTransformClip {
    SubresourceId               id;
    float                       duration{0.0f};
    std::vector<AnimSampler>    samplers;
    std::vector<TransformChannel> channels;
};

// ============================================================
// ModelResource — result of a complete GLB load  (§10.2, §10.3)
// ============================================================

struct MGL3D_API ModelResource {
    std::vector<ModelNode>          nodes;
    std::vector<ModelPrimitive>     primitives;
    std::vector<ModelCamera>        cameras;
    std::vector<ModelLight>         lights;
    std::vector<TextureHandle>      textures;   // all registered textures in order
    std::vector<ModelSkin>          skins;
    std::vector<ModelAnimClip>      anim_clips;
    std::vector<ModelTransformClip> transform_clips;

    std::uint64_t cpu_bytes{0};
    std::uint64_t gpu_bytes{0};

    // Name-based subresource lookup  (§10.3).
    // Returns Ambiguous if two or more subresources share the name.
    [[nodiscard]] SubresourceLookup find_node(std::string_view name, SubresourceId& out) const;
    [[nodiscard]] SubresourceLookup find_primitive(std::string_view name, SubresourceId& out) const;
    [[nodiscard]] SubresourceLookup find_camera(std::string_view name, SubresourceId& out) const;
    [[nodiscard]] SubresourceLookup find_light(std::string_view name, SubresourceId& out) const;
    [[nodiscard]] SubresourceLookup find_skin(std::string_view name, SubresourceId& out) const;
    [[nodiscard]] SubresourceLookup find_anim_clip(std::string_view name, SubresourceId& out) const;
    [[nodiscard]] SubresourceLookup find_transform_clip(std::string_view name, SubresourceId& out) const;
};

// ============================================================
// Asset manifest  (§10.5)
// ============================================================

// One entry in the manifest.
struct ManifestEntry {
    std::string logical_id;
    AssetType   type{AssetType::Model};
    std::string uri;
    std::string content_hash;
    std::uint64_t transfer_bytes{0};
    std::uint64_t decoded_cpu_bytes{0};
    std::uint64_t gpu_bytes_estimate{0};
    std::vector<std::string> dependencies;
    bool required{true};
};

// Parsed manifest — loaded from JSON text  (§10.5).
class MGL3D_API AssetManifest final {
public:
    AssetManifest();
    ~AssetManifest();
    AssetManifest(const AssetManifest&) = delete;
    AssetManifest& operator=(const AssetManifest&) = delete;
    AssetManifest(AssetManifest&&) noexcept;
    AssetManifest& operator=(AssetManifest&&) noexcept;

    // Parse JSON; replaces any previously loaded entries.
    [[nodiscard]] Status load_json(std::string_view json_text);

    [[nodiscard]] bool has_entry(std::string_view logical_id) const noexcept;
    [[nodiscard]] const ManifestEntry* find_entry(std::string_view logical_id) const noexcept;
    [[nodiscard]] std::size_t entry_count() const noexcept;
    [[nodiscard]] const ManifestEntry& entry_at(std::size_t index) const;

    // Validate the logical ID format rules  (§10.5).
    [[nodiscard]] static bool is_valid_logical_id(std::string_view id) noexcept;

    struct Impl;
private:
    std::unique_ptr<Impl> impl_;
};

// ============================================================
// Load session  (§10.6)
// ============================================================

enum class LoadSessionState : std::uint8_t {
    Queued,
    Loading,
    Ready,
    Failed,
    Cancelling,
    Cancelled,
};

struct LoadSessionProgress {
    LoadSessionState state{LoadSessionState::Queued};
    std::uint32_t total_items{0};
    std::uint32_t completed_items{0};
    bool total_bytes_known{false};
    std::uint64_t total_bytes{0};
    std::uint64_t read_bytes{0};
    std::uint64_t decoded_bytes{0};
    std::uint64_t uploaded_bytes{0};
    std::vector<std::string> failed_required_ids;
    std::vector<std::string> fallback_optional_ids;
    std::uint64_t resident_cpu_bytes{0};
    std::uint64_t resident_gpu_bytes{0};
};

// ============================================================
// AssetSystem — manifest, cache, load pipeline  (§10)
// ============================================================

class MGL3D_API AssetSystem final {
public:
    AssetSystem();
    ~AssetSystem();

    AssetSystem(const AssetSystem&) = delete;
    AssetSystem& operator=(const AssetSystem&) = delete;

    // -- Initialization / shutdown ---------------------------
    // initialize() creates the engine fallback resources.
    [[nodiscard]] Status initialize(RenderSystem& render);
    void shutdown() noexcept;

    // -- Manifest  (§10.5) -----------------------------------
    [[nodiscard]] Status load_manifest(std::string_view json_text);
    [[nodiscard]] bool has_manifest_entry(std::string_view logical_id) const noexcept;
    [[nodiscard]] const ManifestEntry* manifest_entry(std::string_view logical_id) const noexcept;

    // -- Model loading  (§10.1, §10.4) ----------------------

    // Async request by logical ID (must exist in manifest).
    // Returns a handle immediately; state transitions asynchronously
    // as file bytes arrive and update() is called each frame.
    [[nodiscard]] ModelHandle request_model(
        std::string_view logical_id,
        FileService&  files,
        RenderSystem& render
    );

    // Synchronous load from an already-available byte span.
    // Useful for in-memory fixtures, test data, and embedded assets.
    [[nodiscard]] ModelHandle load_model_from_bytes(
        std::span<const std::byte> bytes,
        RenderSystem& render
    );

    [[nodiscard]] AssetState         model_state(ModelHandle handle) const noexcept;
    [[nodiscard]] const ModelResource* model(ModelHandle handle) const noexcept;
    [[nodiscard]] std::string         model_error(ModelHandle handle) const;

    // Release this reference; cache may keep the entry live
    // if other sessions or handles still refer to it.
    void release_model(ModelHandle handle) noexcept;

    // -- Load sessions  (§10.6) ------------------------------
    [[nodiscard]] LoadSessionHandle begin_session();
    void session_add_model(LoadSessionHandle session, ModelHandle model, bool required);
    void session_cancel(LoadSessionHandle session) noexcept;
    void reset_session(LoadSessionHandle session);
    [[nodiscard]] LoadSessionProgress session_progress(LoadSessionHandle session) const noexcept;
    [[nodiscard]] bool session_valid(LoadSessionHandle session) const noexcept;

    // -- Frame boundary update  (§10.4) ---------------------
    // Drives state transitions and queued completion callbacks.
    // Call once per frame at the safe boundary (inside run_frame).
    void update(RenderSystem& render);

    // -- Engine fallback resources  (§10.1) -----------------
    [[nodiscard]] MeshHandle             fallback_mesh()              const noexcept;
    [[nodiscard]] TextureHandle          fallback_texture()           const noexcept;
    [[nodiscard]] MaterialHandle         fallback_material()          const noexcept;
    [[nodiscard]] MaterialInstanceHandle fallback_material_instance() const noexcept;

    struct Impl;
private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace mgl3d
