#pragma once

// ============================================================
// mgl3d/render.hpp — Public renderer and material surface (E2)
//
// This header exposes only engine-owned value types, typed
// generation handles, immutable descriptions, and the
// RenderSystem facade.  No backend (OpenGL, windowing, loader,
// or browser) types appear in any public signature; backends
// stay private.
//
// Specification coverage: §§8–9 and renderer-facing parts of
// §§17–19.  The RenderSystem performs deterministic CPU-side
// validation, registration, and accounting; private adapters
// own the OpenGL command stream and GPU resource lifetime.
// ============================================================

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <mgl3d/export.hpp>
#include <mgl3d/handle.hpp>
#include <mgl3d/math.hpp>
#include <mgl3d/particle_render.hpp>
#include <mgl3d/status.hpp>

namespace mgl3d {

// ============================================================
// Typed resource handles
// ============================================================

struct MeshTag {};
struct TextureTag {};
struct SamplerTag {};
struct ShaderPackageTag {};
struct MaterialTag {};
struct MaterialInstanceTag {};
struct RenderTargetTag {};

using MeshHandle = Handle<MeshTag>;
using TextureHandle = Handle<TextureTag>;
using SamplerHandle = Handle<SamplerTag>;
using ShaderPackageHandle = Handle<ShaderPackageTag>;
using MaterialHandle = Handle<MaterialTag>;
using MaterialInstanceHandle = Handle<MaterialInstanceTag>;
using RenderTargetHandle = Handle<RenderTargetTag>;

// A stable application-chosen render-view identifier.
using RenderViewId = std::uint32_t;

// ============================================================
// Core render enumerations (§8.1, §8.5, §9.1, §9.8)
// ============================================================

enum class PrimitiveTopology { Triangles, Lines, Points };
enum class MeshIndexType { None, U16, U32 };

enum class VertexSemantic {
    Position,
    Normal,
    Tangent,
    TexCoord0,
    Color0,
    Joints0,
    Weights0,
    InstanceTransform,
    InstanceTint,
    InstanceParam,
};

enum class RenderQueueId { Opaque, Masked, Transparent };
enum class AlphaMode { Opaque, Mask, Blend };
enum class BlendMode { None, AlphaBlend, PremultipliedAlpha, Additive };
enum class CullMode { None, Back, Front };
enum class DepthFunc { Less, LessEqual, Equal, Always };

enum class ShaderStage { Vertex, Fragment };

enum class ShaderParamType {
    Scalar,
    Int,
    Bool,
    Vec2,
    Vec3,
    Vec4,
    Color,
    Mat4,
    Texture,
    Sampler,
    UvTransform,
};

enum class TextureFormat {
    R8,
    RG8,
    RGBA8,
    RGBA8_SRGB,
    RGBA16F,
    Depth24,
    Depth24Stencil8,
};

enum class TextureWrap { Repeat, ClampToEdge, MirroredRepeat };
enum class TextureFilter { Nearest, Linear, Trilinear };

// ============================================================
// Shader-parameter value (§9.2)
// ============================================================

struct UvTransform {
    Vec2 offset{0.0f, 0.0f};
    Vec2 scale{1.0f, 1.0f};
    float rotation{0.0f};
};

struct ShaderParamValue {
    ShaderParamType type{ShaderParamType::Scalar};
    float scalar{0.0f};
    std::int32_t integer{0};
    bool boolean{false};
    Vec4 vector{0.0f, 0.0f, 0.0f, 0.0f};
    Color color{Color::white()};
    Mat4 matrix{Mat4::identity()};
    UvTransform uv{};
    TextureHandle texture{};
    SamplerHandle sampler{};

    [[nodiscard]] static ShaderParamValue make_scalar(float v) noexcept {
        ShaderParamValue out;
        out.type = ShaderParamType::Scalar;
        out.scalar = v;
        return out;
    }
    [[nodiscard]] static ShaderParamValue make_int(std::int32_t v) noexcept {
        ShaderParamValue out;
        out.type = ShaderParamType::Int;
        out.integer = v;
        return out;
    }
    [[nodiscard]] static ShaderParamValue make_bool(bool v) noexcept {
        ShaderParamValue out;
        out.type = ShaderParamType::Bool;
        out.boolean = v;
        return out;
    }
    [[nodiscard]] static ShaderParamValue make_vec2(Vec2 v) noexcept {
        ShaderParamValue out;
        out.type = ShaderParamType::Vec2;
        out.vector = {v.x, v.y, 0.0f, 0.0f};
        return out;
    }
    [[nodiscard]] static ShaderParamValue make_vec3(Vec3 v) noexcept {
        ShaderParamValue out;
        out.type = ShaderParamType::Vec3;
        out.vector = {v.x, v.y, v.z, 0.0f};
        return out;
    }
    [[nodiscard]] static ShaderParamValue make_vec4(Vec4 v) noexcept {
        ShaderParamValue out;
        out.type = ShaderParamType::Vec4;
        out.vector = v;
        return out;
    }
    [[nodiscard]] static ShaderParamValue make_color(Color c) noexcept {
        ShaderParamValue out;
        out.type = ShaderParamType::Color;
        out.color = c;
        return out;
    }
    [[nodiscard]] static ShaderParamValue make_texture(TextureHandle t) noexcept {
        ShaderParamValue out;
        out.type = ShaderParamType::Texture;
        out.texture = t;
        return out;
    }
    [[nodiscard]] static ShaderParamValue make_uv(UvTransform t) noexcept {
        ShaderParamValue out;
        out.type = ShaderParamType::UvTransform;
        out.uv = t;
        return out;
    }
};

// ============================================================
// Pipeline state (§8.4, §9.1)
// ============================================================

struct PipelineState {
    RenderQueueId queue{RenderQueueId::Opaque};
    AlphaMode alpha_mode{AlphaMode::Opaque};
    float alpha_cutoff{0.5f};
    bool double_sided{false};
    CullMode cull{CullMode::Back};
    DepthFunc depth_func{DepthFunc::LessEqual};
    bool depth_test{true};
    bool depth_write{true};
    BlendMode blend{BlendMode::None};
    bool unlit{false};
};

// ============================================================
// Shader-package declarations (§8.4)
// ============================================================

struct VertexAttributeDecl {
    VertexSemantic semantic{VertexSemantic::Position};
    int location{0};
};

struct UniformBlockDecl {
    std::string name;
    int binding{0};
    bool required{true};
};

struct TextureSlotDecl {
    std::string name;
    int unit{0};
    bool srgb{false};
    bool required{false};
};

struct ShaderParamDecl {
    std::string name;
    ShaderParamType type{ShaderParamType::Scalar};
    int array_size{1};
    bool required{false};
    ShaderParamValue default_value{};
};

struct VariantDimension {
    std::string name;
    std::vector<std::string> options;
};

struct ShaderPackageDecl {
    std::string name;
    std::string vertex_source;
    std::string fragment_source;
    std::vector<VertexAttributeDecl> vertex_contract;
    PipelineState pipeline{};
    std::vector<UniformBlockDecl> uniform_blocks;
    std::vector<ShaderParamDecl> parameters;
    std::vector<TextureSlotDecl> texture_slots;
    std::vector<VariantDimension> variant_dimensions;
};

// A selection of one option per declared variant dimension.
struct VariantSelection {
    std::vector<std::pair<std::string, std::string>> options;
};

// ============================================================
// Shader diagnostics (§8.4)
// ============================================================

struct ShaderDiagnostic {
    std::string message;
    std::string source_file;
    int line{0};
    int column{0};
};

// ============================================================
// Material descriptions (§9.2)
// ============================================================

struct MaterialParamBinding {
    std::string name;
    ShaderParamValue value{};
};

struct MaterialTextureBinding {
    std::string slot;
    TextureHandle texture{};
};

struct MaterialDesc {
    ShaderPackageHandle package{};
    bool override_pipeline{false};
    PipelineState pipeline{};
    std::vector<MaterialParamBinding> parameters;
    std::vector<MaterialTextureBinding> textures;
};

struct MaterialInstanceDesc {
    MaterialHandle base{};
    std::vector<MaterialParamBinding> parameter_overrides;
    std::vector<MaterialTextureBinding> texture_overrides;
};

// Compact per-object overrides applied without cloning a material (§9.2).
struct PerObjectOverride {
    Color tint{Color::white()};
    float opacity{1.0f};
    float emissive_strength{1.0f};
    Vec2 uv_offset{0.0f, 0.0f};
    Vec2 uv_scale{1.0f, 1.0f};
    Vec4 custom{0.0f, 0.0f, 0.0f, 0.0f};
};

// ============================================================
// Mesh descriptions (§8.5)
// ============================================================

struct VertexLayout {
    std::vector<VertexAttributeDecl> attributes;
    std::uint32_t stride_floats{0};  // floats per vertex
};

struct MeshDesc {
    PrimitiveTopology topology{PrimitiveTopology::Triangles};
    VertexLayout layout{};
    std::vector<float> vertex_data;
    std::uint32_t vertex_count{0};
    std::vector<std::uint32_t> indices;  // empty => non-indexed
    Aabb bounds{};
};

// Resolved mesh facts after creation (engine may shrink indices to 16-bit).
struct MeshInfo {
    std::uint32_t vertex_count{0};
    std::uint32_t index_count{0};
    MeshIndexType index_type{MeshIndexType::None};
    PrimitiveTopology topology{PrimitiveTopology::Triangles};
    Aabb bounds{};
};

// ============================================================
// Texture / sampler descriptions (§9.6)
// ============================================================

struct TextureDesc {
    int width{1};
    int height{1};
    TextureFormat format{TextureFormat::RGBA8};
    bool generate_mips{true};
    bool srgb{false};
    std::vector<std::uint8_t> pixels;  // may be empty for render-target use
};

struct SamplerDesc {
    TextureWrap wrap_u{TextureWrap::Repeat};
    TextureWrap wrap_v{TextureWrap::Repeat};
    TextureFilter filter{TextureFilter::Trilinear};
    float anisotropy{1.0f};
};

// ============================================================
// Render targets and views (§8.6)
// ============================================================

struct RenderTargetDesc {
    bool relative_to_primary{true};
    float relative_scale{1.0f};
    int fixed_width{0};
    int fixed_height{0};
    TextureFormat color_format{TextureFormat::RGBA8};
    bool has_depth{true};
    bool depth_sampleable{false};
};

struct ClearState {
    bool clear_color{true};
    Color color{0.0f, 0.0f, 0.0f, 1.0f};
    bool clear_depth{true};
    float depth{1.0f};
};

struct RenderViewDesc {
    RenderViewId id{0};
    Mat4 view{Mat4::identity()};
    Mat4 projection{Mat4::identity()};
    Rect viewport{};
    ClearState clear{};
    std::uint32_t layer_mask{0xFFFFFFFFu};
    RenderTargetHandle target{};  // null handle => primary view
    std::vector<RenderViewId> samples_views;  // earlier views this view samples
    bool include_ui{false};
    bool include_debug{false};
    int post_profile{0};
};

enum class ViewGraphError {
    None,
    MissingView,
    Cycle,
    DuplicateWriter,
    MissingTarget,
    ReadWriteAlias,
    SampleBeforeProduce,
};

struct ViewGraphResult {
    ViewGraphError error{ViewGraphError::None};
    std::string message;
    std::vector<RenderViewId> ordered_view_ids;

    [[nodiscard]] bool ok() const noexcept { return error == ViewGraphError::None; }
};

// ============================================================
// Lighting (E5f)
// ============================================================

struct DirectionalLight {
    Vec3  direction{0.0f, -1.0f, 0.0f};  // world-space, need not be normalised
    Color color{Color::white()};
    float intensity{1.0f};
};

struct AmbientLight {
    Color color{Color::white()};
    float intensity{0.1f};
};

// Maximum number of simultaneous spot lights the standard shader supports.
inline constexpr std::uint32_t kMaxSpotLights = 8;

// Punctual spot light (KHR_lights_punctual). Shaded in the full-PBR path with
// cone falloff and inverse-square distance attenuation. intensity == 0 disables.
struct SpotLight {
    Vec3  position{0.0f, 0.0f, 0.0f};    // world-space
    Vec3  direction{0.0f, -1.0f, 0.0f};  // world-space cone axis (light travel dir)
    Color color{Color::white()};
    float intensity{0.0f};               // 0 = disabled
    float range{0.0f};                   // 0 = infinite (no distance cutoff)
    float inner_cone{0.0f};              // radians, half-angle from the axis
    float outer_cone{0.7854f};           // radians, half-angle from the axis
};

// ============================================================
// Post-processing profiles (E5f)
// ============================================================

struct BloomSettings {
    bool  enabled{false};
    float threshold{0.8f};
    float intensity{0.6f};
    float blur_radius{1.0f};
};

struct FogSettings {
    bool  enabled{false};
    Color color{Color::white()};
    float density{0.02f};
    float start{10.0f};
    float end{100.0f};
};

// Up to 8 named profiles; selected per-view via RenderViewDesc::post_profile.
struct PostProcessingProfile {
    bool         tonemap{true};
    float        exposure{1.0f};
    BloomSettings bloom{};
    float        saturation{1.0f};
    float        contrast{1.0f};
    float        brightness{0.0f};
    float        vignette_intensity{0.0f};
    bool         fxaa{false};
    FogSettings  fog{};
};

// Shadow-casting technique selectable at runtime.
enum class ShadowMethod : std::uint32_t {
    // Stencil shadow volumes: silhouette extrusion darkened via stencil. Highest
    // quality (shadows land on any surface) but expensive - CPU silhouette
    // extraction plus heavy fill-rate overdraw.
    StencilVolumes = 0,
    // Planar projected shadows: caster hulls flattened onto the ground plane.
    // Much cheaper (no silhouette work, tiny draw) but shadows only fall on the
    // floor, not on walls or other geometry.
    PlanarProjected = 1,
    // Shadow mapping: render scene depth from the dominant light once, then
    // compare in the lit shader. Casts on every surface (walls included),
    // GPU-bound, and cheaper than stencil volumes.
    ShadowMap = 2,
};

// Optional shadow pass. Disabled by default; when enabled, the renderer casts
// shadows for visible triangle meshes using the active directional and punctual
// lights via the selected ShadowMethod.
struct ShadowVolumeSettings {
    bool enabled{false};
    ShadowMethod method{ShadowMethod::StencilVolumes};
    float opacity{0.42f};
    float extrusion_distance{50.0f};
    std::uint32_t max_volume_vertices{200000u};
    std::uint32_t max_shadowed_spot_lights{4u};
};

// ============================================================
// Program compilation results (E5f)
// ============================================================

struct ProgramCompileResult {
    bool        succeeded{true};
    std::string vertex_log;
    std::string fragment_log;
    std::string link_log;
};

// ============================================================
// Particle batch submission (E5f)
// ============================================================

struct ParticleInstance {
    Vec3          position{};
    float         size{1.0f};
    Color         color{Color::white()};
    float         opacity{1.0f};
    float         rotation{0.0f};
    std::uint32_t atlas_frame{0};
};

struct ParticleBatchDesc {
    const ParticleInstance* particles{nullptr};
    std::uint32_t           count{0};
    TextureHandle           atlas_texture{};
    SamplerHandle           sampler{};
    std::uint32_t           atlas_cols{1};
    std::uint32_t           atlas_rows{1};
    ParticleBlend           blend_mode{ParticleBlend::PremultipliedAlpha};
    ParticleAppearance      appearance{ParticleAppearance::SoftDisc};
    float                   aspect_ratio{1.0f};
    // Compatibility override for existing callers; prefer blend_mode.
    bool                    additive_blend{false};
    bool                    soft_depth{false};
    Mat4                    emitter_world_transform{Mat4::identity()};
    int                     render_layer{0};
};

// ============================================================
// Renderable submission, queues and counters (§8.2, §18)
// ============================================================

struct RenderSubmission {
    MeshHandle mesh{};
    MaterialInstanceHandle material{};
    Mat4 transform{Mat4::identity()};
    Aabb world_bounds{};
    std::uint32_t layer_mask{0xFFFFFFFFu};
    bool visible{true};
    // Allows static receiver geometry to opt out of stencil-volume casting.
    bool casts_shadow{true};
    float depth{0.0f};  // computed during view build
    PerObjectOverride overrides{};
    std::vector<Mat4> joint_palette;  // inline fallback; non-empty -> skinned mesh
    std::shared_ptr<const std::vector<Mat4>> joint_palette_ref{};  // shared transient palette
};

struct RenderCounters {
    std::uint32_t views{0};
    std::uint32_t submitted{0};
    std::uint32_t culled{0};
    std::uint32_t drawn{0};
    std::uint32_t draw_calls{0};
    std::uint32_t instanced_batches{0};
    std::uint32_t triangles{0};
    std::uint32_t state_changes{0};
    std::uint32_t program_binds{0};
    // E5f additions
    std::uint32_t debug_lines{0};
    std::uint32_t debug_aabbs{0};
    std::uint32_t debug_spheres{0};
    std::uint32_t particle_batches{0};
    std::uint32_t particle_instances{0};
    std::uint32_t shadow_stencil_bits{0};
    std::uint32_t shadow_lights{0};
    std::uint32_t shadow_casters{0};
    std::uint32_t shadow_batches{0};
    std::uint32_t shadow_volume_vertices{0};
    std::uint32_t shadow_planar_vertices{0};
    std::uint32_t shadow_volume_overflows{0};

    void reset() noexcept { *this = RenderCounters{}; }
};

// ============================================================
// Capability report and quality settings (§18.1)
// ============================================================

enum class ShadowQuality { Off, Standard, High };
enum class HeightMappingQuality { Off, Low, Standard };
enum class QualityPreset { PortableBaseline, Low, Standard, High };
enum class QualityState { Idle, Requested, Applying, Active, Failed };

struct CapabilityReport {
    std::string api_name{"unknown"};
    int gl_major{0};
    int gl_minor{0};
    int max_texture_size{2048};
    int max_offscreen_views{2};
    int max_linked_programs{256};
    int max_joints{128};
    int max_joint_influences{4};
    int max_local_lights{4};
    int max_uniform_block_size{16384};
    bool depth_texture_sampling{true};
    bool anisotropy{false};
    bool compressed_textures{false};
};

struct QualitySettings {
    QualityPreset preset{QualityPreset::Standard};
    float render_scale{1.0f};
    ShadowQuality shadow{ShadowQuality::Standard};
    int shadow_map_size{1024};
    HeightMappingQuality height_mapping{HeightMappingQuality::Low};
    int particle_capacity{2000};
    int audio_voices{32};
    float anisotropy{1.0f};
    bool reduced_atmosphere{false};
};

// Construct the canonical settings for a named preset (before clamping).
[[nodiscard]] MGL3D_API QualitySettings quality_settings_for_preset(QualityPreset preset) noexcept;

// ============================================================
// RenderSystem — deterministic CPU-side renderer facade
//
// Creation functions validate immutable descriptions, register
// shader packages and materials, account for the program
// budget, validate render-view dependency graphs, and manage
// the immutable capability report plus mutable quality state.
// Private backends consume the validated state to drive GL.
// ============================================================

class MGL3D_API RenderSystem final {
public:
    RenderSystem();
    ~RenderSystem();

    RenderSystem(const RenderSystem&) = delete;
    RenderSystem& operator=(const RenderSystem&) = delete;
    RenderSystem(RenderSystem&&) noexcept;
    RenderSystem& operator=(RenderSystem&&) noexcept;

    // -- Capability and quality (§18.1) ----------------------
    void set_capability_report(const CapabilityReport& report);
    [[nodiscard]] const CapabilityReport& capabilities() const noexcept;

    // Request a named preset; validated immediately, applied at the
    // safe boundary by commit_quality().  A failed request keeps the
    // previous active settings and reports a reason.
    [[nodiscard]] QualityState request_quality(QualityPreset preset);
    [[nodiscard]] QualityState request_render_scale(float scale);
    [[nodiscard]] QualityState request_reduced_atmosphere(bool enabled);
    // Apply the pending request at a safe frame boundary.
    void commit_quality();
    [[nodiscard]] QualityState quality_state() const noexcept;
    [[nodiscard]] const QualitySettings& active_quality() const noexcept;
    [[nodiscard]] const QualitySettings& pending_quality() const noexcept;
    [[nodiscard]] const std::string& quality_failure_reason() const noexcept;

    // Inject a failure on the next commit to verify rollback (test seam).
    void inject_quality_failure(const std::string& reason);

    // -- Shader preprocessing (§8.4) -------------------------
    // Provide named virtual include sources before preprocessing.
    void set_shader_source(const std::string& name, const std::string& source);
    // Expand includes, inject the platform prologue and variant defines,
    // and report mapped diagnostics.  `web` selects the WebGL2 prologue.
    [[nodiscard]] Status preprocess_shader(
        const std::string& entry_name,
        ShaderStage stage,
        const VariantSelection& variant,
        bool web,
        std::string& out_source
    );

    // -- Shader packages (§8.4) ------------------------------
    [[nodiscard]] Status register_shader_package(
        const ShaderPackageDecl& decl,
        ShaderPackageHandle& out_handle
    );
    [[nodiscard]] const ShaderPackageDecl* shader_package(ShaderPackageHandle handle) const;
    [[nodiscard]] bool find_parameter(
        ShaderPackageHandle handle,
        const std::string& name,
        ShaderParamDecl& out
    ) const;
    // Compute the variant key (index) for a selection; -1 if invalid.
    [[nodiscard]] int variant_key(ShaderPackageHandle handle, const VariantSelection& sel) const;
    [[nodiscard]] int linked_program_count() const noexcept;

    // -- Materials (§9.2) ------------------------------------
    [[nodiscard]] Status create_material(const MaterialDesc& desc, MaterialHandle& out_handle);
    [[nodiscard]] Status create_material_instance(
        const MaterialInstanceDesc& desc,
        MaterialInstanceHandle& out_handle
    );
    // Batched, allocation-light update; preserves the previous valid value on failure.
    [[nodiscard]] Status set_instance_parameter(
        MaterialInstanceHandle instance,
        const std::string& name,
        const ShaderParamValue& value
    );
    [[nodiscard]] bool instance_parameter(
        MaterialInstanceHandle instance,
        const std::string& name,
        ShaderParamValue& out
    ) const;

    // -- Meshes / textures / samplers / targets --------------
    [[nodiscard]] Status create_mesh(const MeshDesc& desc, MeshHandle& out_handle, MeshInfo& out_info);
    [[nodiscard]] Status create_texture(const TextureDesc& desc, TextureHandle& out_handle);
    // Replace all of a texture's pixels, for images that change (a video frame).
    // `pixels` must hold width x height pixels of the texture's format, rows
    // top first and tightly packed (RGBA8, RGBA8_SRGB, R8 or RG8). A texture
    // created without pixels gets its GPU copy on the first update. Mipmaps are
    // regenerated if the texture was created with generate_mips. Memory
    // accounting is unchanged. Headless: validates only.
    [[nodiscard]] Status update_texture(TextureHandle texture, std::span<const std::uint8_t> pixels);
    // The backend's texture name, for UI integration code such as ImGui::Image
    // (an OpenGL texture name). 0 for an invalid handle, in headless mode, and
    // before the texture has pixels on the GPU. See ADR-0002.
    [[nodiscard]] std::uint64_t native_texture_handle(TextureHandle texture) const noexcept;
    [[nodiscard]] Status create_sampler(const SamplerDesc& desc, SamplerHandle& out_handle);
    [[nodiscard]] Status create_render_target(
        const RenderTargetDesc& desc,
        RenderTargetHandle& out_handle
    );
    // Resolve a render-target's effective pixel size at the primary resolution.
    [[nodiscard]] bool render_target_size(
        RenderTargetHandle handle,
        int primary_width,
        int primary_height,
        int& out_width,
        int& out_height
    ) const;

    // Track GPU memory accounting for textures/targets (bytes).
    [[nodiscard]] std::uint64_t texture_memory_bytes() const noexcept;

    // -- Render views (§8.6) ---------------------------------
    [[nodiscard]] ViewGraphResult validate_views(const std::vector<RenderViewDesc>& views) const;

    // -- Frame submission (§8.2) -----------------------------
    // Cull against the view frustum + visibility flag + layer mask, then
    // sort opaque/masked front-to-back and transparent back-to-front, and
    // group identical mesh/material pairs into instanced batches.  Returns
    // the ordered draw indices and updates counters.
    [[nodiscard]] std::vector<std::uint32_t> build_view(
        const RenderViewDesc& view,
        std::vector<RenderSubmission>& submissions
    );
    [[nodiscard]] const RenderCounters& counters() const noexcept;
    void reset_counters() noexcept;
    [[nodiscard]] Mat4 last_view_proj() const noexcept;

    // -- GPU dispatch -----------------------------------------
    // Called once after the OpenGL context is established so the render system
    // can upload mesh GPU resources and compile its internal draw shader.
    void notify_gl_context_ready() noexcept;
    // Returns true when build_view() produced at least one drawable mesh submission
    // this frame (i.e. a model is loaded and visible).
    [[nodiscard]] bool has_pending_draws() const noexcept;
    // Draw all visible mesh submissions accumulated by the last build_view()
    // call.  Must be called while the GL context is current.
    void draw_pending(const Mat4& view_proj) noexcept;
    // Delete all GPU resources (VAOs, VBOs, IBOs, internal shader).  Call
    // before the GL context is destroyed.
    void shutdown_gl() noexcept;

    // -- Diagnostics -----------------------------------------
    [[nodiscard]] const std::vector<ShaderDiagnostic>& last_diagnostics() const noexcept;

    // -- Lighting (E5f) --------------------------------------
    void set_directional_light(const DirectionalLight& light) noexcept;
    void set_ambient_light(const AmbientLight& light) noexcept;
    // Replace the whole spot-light set (clamped to kMaxSpotLights). The single
    // overload is a convenience that installs exactly one spot light.
    void set_spot_light(const SpotLight& light) noexcept;
    void set_spot_lights(const std::vector<SpotLight>& lights) noexcept;
    [[nodiscard]] DirectionalLight directional_light() const noexcept;
    [[nodiscard]] AmbientLight     ambient_light()     const noexcept;
    [[nodiscard]] std::uint32_t    spot_light_count()  const noexcept;
    // Animated-effect inputs. set_time drives shader time (seconds);
    // set_spot_flicker controls the torch-fire flicker on spot lights
    // (0 = steady, 1 = full flame flicker).
    void set_time(float seconds) noexcept;
    void set_spot_flicker(float strength) noexcept;

    // -- Post-processing profiles (E5f) ----------------------
    // Profile ids match RenderViewDesc::post_profile (0–7).
    void set_post_profile(int id, const PostProcessingProfile& profile) noexcept;
    [[nodiscard]] PostProcessingProfile post_profile(int id) const noexcept;

    // -- Stencil shadow volumes -------------------------------
    // Uses visible triangle meshes and enabled directional/spot lights; skinned
    // draws use their submitted joint palette to build CPU-side shadow positions.
    // No mesh silhouette work is performed while disabled.
    void set_shadow_volume_settings(const ShadowVolumeSettings& settings) noexcept;
    [[nodiscard]] ShadowVolumeSettings shadow_volume_settings() const noexcept;

    // -- Active camera FOV (E5f) -----------------------------
    void  set_active_camera_fov(float fov_radians) noexcept;
    [[nodiscard]] float active_camera_fov() const noexcept;

    // -- Built-in shader registration (E5f) ------------------
    // Register the standard engine shader packages (mgl3d.standard, mgl3d.unlit,
    // mgl3d.shadow_depth, mgl3d.debug_draw, mgl3d.particle) plus shared include
    // sources (colorspace.glsl, lighting.glsl, shadow.glsl).  Call once after
    // construction; application packages are registered afterward.
    Status register_built_in_shaders();

    // -- Program compilation (E5f) ---------------------------
    // Preprocess all registered packages and (when a GL context is present)
    // compile and link GPU programs.  In headless mode the preprocessing step
    // acts as a compile-time validation pass.
    Status compile_programs();
    Status reload_program(ShaderPackageHandle h);
    [[nodiscard]] ProgramCompileResult program_compile_result(ShaderPackageHandle h) const noexcept;

    // -- Render-side debug draw submission (E5f) -------------
    // Submitted each frame after UiSystem bridges its CPU debug draw buffer
    // (cleared per frame via clear_debug_submissions).
    void submit_debug_line(Vec3 a, Vec3 b, Color color) noexcept;
    void submit_debug_aabb(Vec3 min_pt, Vec3 max_pt, Color color) noexcept;
    void submit_debug_sphere(Vec3 center, float radius, Color color) noexcept;
    void clear_debug_submissions() noexcept;

    // -- Frame read-back ---------------------------------------
    // Reads width x height pixels of the default framebuffer's back buffer as
    // RGBA8 rows, top row first. Valid between drawing a frame and presenting
    // it; host applications call EngineServices::capture_frame, which supplies
    // the framebuffer size and checks the timing.
    [[nodiscard]] Status read_back_buffer(int width, int height, std::vector<std::uint8_t>& out_rgba);

    // -- Particle batch submission (E5f) ---------------------
    void submit_particle_batch(const ParticleBatchDesc& batch) noexcept;
    void clear_particle_submissions() noexcept;

    // -- Render mode (E6) ------------------------------------
    // 0 = wireframe, 1 = solid (Lambert), 2 = textured (unlit base color),
    // 3 = full PBR.  Applied during the next draw_pending() call.
    void set_render_mode(int mode) noexcept;
    [[nodiscard]] int get_render_mode() const noexcept;

    // -- Package lookup (E6) ---------------------------------
    // Returns an invalid handle if no package with the given name exists.
    [[nodiscard]] ShaderPackageHandle find_package_by_name(std::string_view name) const noexcept;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace mgl3d
