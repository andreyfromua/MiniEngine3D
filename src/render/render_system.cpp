#include <mgl3d/render.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "render/builtin_shaders.hpp"
#include "render/shader_preprocessor.hpp"

#if defined(MGL3D_PLATFORM_WEB)
#include <GLES3/gl3.h>
#elif defined(MGL3D_APPLE_SYSTEM_OPENGL)
#include <OpenGL/gl3.h>
#else
#include <glad/gl.h>
#endif

#ifndef GL_STENCIL_BITS
#define GL_STENCIL_BITS 0x0D57
#endif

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
    std::vector<unsigned int> gl_programs;  // one per variant key, 0 = not compiled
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
    // GPU resources — zero when not yet uploaded or when running headless.
    unsigned int vao{0};
    unsigned int vbo{0};
    unsigned int ibo{0};

    struct ShadowSource {
        struct Face {
            std::uint32_t a;
            std::uint32_t b;
            std::uint32_t c;
        };
        struct EdgeFace {
            std::uint32_t face;
            std::uint32_t a;
            std::uint32_t b;
        };
        struct Edge {
            EdgeFace first{};
            EdgeFace second{};
            std::uint8_t face_count{0};
        };

        bool has_skin{false};
        std::vector<Vec3> positions;
        std::vector<Vec4> joints;
        std::vector<Vec4> weights;
        std::vector<Face> faces;
        std::vector<Edge> edges;
        // Indices into `positions` of the extreme (convex-hull) vertices, found
        // once at build time via support directions. Planar drop shadows only
        // need these: the 2D projected hull is always a subset of the 3D hull
        // vertices, so projecting them yields the same footprint far cheaper.
        std::vector<std::uint32_t> hull_indices;
    } shadow_source;
};

// One draw call to be dispatched by draw_pending().
struct PendingDraw {
    unsigned int           vao{0};
    std::uint32_t          count{0};          // indices or vertices
    MeshIndexType          index_type{MeshIndexType::None};
    Mat4                   transform{Mat4::identity()};
    MaterialInstanceHandle material_instance{};
    std::vector<Mat4>      joint_palette;     // inline fallback; non-empty -> skinned
    std::shared_ptr<const std::vector<Mat4>> joint_palette_ref{};
    MeshHandle             mesh{};
    RenderQueueId          queue{RenderQueueId::Opaque};
    Aabb                   world_bounds{};
    bool                   casts_shadow{true};
};

const std::vector<Mat4>& draw_joint_palette(const PendingDraw& pd) noexcept {
    if (pd.joint_palette_ref) { return *pd.joint_palette_ref; }
    return pd.joint_palette;
}

// --- Skinning joint palette delivered as a bone texture -----
// Mobile GLES3/WebGL2 guarantees only MAX_VERTEX_UNIFORM_VECTORS == 256, so a
// mat4[128] joint array (512 vectors) overflows the vertex uniform budget and the
// program fails to link ("uniforms count exceeds MAX_VERTEX_UNIFORM_VECTORS").
// Instead the palette is uploaded into an RGBA32F texture (4 texels per joint, one
// per matrix column) and texelFetch'd in the vertex shader — bounded by
// MAX_VERTEX_TEXTURE_IMAGE_UNITS (>= 16 everywhere), not the uniform-vector limit.
// Texel layout: (column c, row i) == column c of joint i's matrix.
constexpr int k_joint_texture_unit = 6;  // material slots use 0-4, shadow atlas 7

void upload_joint_palette_texture(unsigned int& tex, int sampler_loc,
                                  const std::vector<Mat4>& palette) noexcept {
    if (palette.empty()) { return; }
    if (tex == 0) { glGenTextures(1, &tex); }
    glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + k_joint_texture_unit));
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 4,
                 static_cast<GLsizei>(palette.size()), 0, GL_RGBA, GL_FLOAT,
                 reinterpret_cast<const float*>(palette.data()));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (sampler_loc >= 0) { glUniform1i(sampler_loc, k_joint_texture_unit); }
    glActiveTexture(GL_TEXTURE0);
}

// ============================================================
// Shadow mapping (ShadowMethod::ShadowMap)
// ============================================================
// One depth map per shadow-casting light, so every torch shadows the casters it
// lights - not just a single chosen light. Decomposed with GoF patterns:
//   * Strategy  - IShadowProjector: how a light maps the world into its shadow
//                 clip space (perspective for spots, orthographic for the sun).
//   * Factory   - ShadowProjectorFactory: builds the right projector per light.
//   * RAII       - ShadowAtlas: owns the GL depth texture-array + framebuffer.
//   * Facade     - ShadowMapPass: orchestrates light selection, the depth passes,
//                 and hands back exactly the data the lit shader must sample.

inline constexpr int kMaxShadowMaps = 4;

// The world-space sphere a shadow map must cover.
struct ShadowFocus {
    Vec3  center{};
    float radius{1.0f};
};

// --- Strategy: how one light projects the world into its shadow clip space ---
class IShadowProjector {
public:
    virtual ~IShadowProjector() = default;
    // Index into the shader's spot array this projector shadows, or -1 = directional.
    [[nodiscard]] virtual int  spot_index() const noexcept = 0;
    [[nodiscard]] virtual Mat4 view_proj(const ShadowFocus& focus) const noexcept = 0;
};

class SpotShadowProjector final : public IShadowProjector {
public:
    SpotShadowProjector(int spot_index, Vec3 position, Vec3 direction,
                        float outer_cone, float range, float default_far) noexcept
        : spot_index_(spot_index), position_(position), direction_(normalize(direction)),
          outer_cone_(outer_cone), range_(range), default_far_(default_far) {}

    int spot_index() const noexcept override { return spot_index_; }
    Mat4 view_proj(const ShadowFocus&) const noexcept override {
        const Vec3 up   = std::abs(direction_.y) > 0.99f ? Vec3{0.0f, 0.0f, 1.0f}
                                                         : Vec3{0.0f, 1.0f, 0.0f};
        const float fovy = std::min(std::max(2.0f * outer_cone_ * 1.1f, 0.35f), 2.7f);
        const float far  = range_ > 0.0f ? range_ : std::max(default_far_, 20.0f);
        const float near = std::max(far * 0.02f, 0.05f);
        return make_perspective(fovy, 1.0f, near, far)
             * look_at(position_, position_ + direction_, up);
    }
private:
    int   spot_index_;
    Vec3  position_, direction_;
    float outer_cone_, range_, default_far_;
};

class DirectionalShadowProjector final : public IShadowProjector {
public:
    explicit DirectionalShadowProjector(Vec3 direction) noexcept
        : direction_(normalize(direction)) {}

    int spot_index() const noexcept override { return -1; }
    Mat4 view_proj(const ShadowFocus& focus) const noexcept override {
        const Vec3 up  = std::abs(direction_.y) > 0.99f ? Vec3{0.0f, 0.0f, 1.0f}
                                                        : Vec3{0.0f, 1.0f, 0.0f};
        const float r  = std::max(focus.radius, 1.0f);
        const Vec3 eye = focus.center - direction_ * (r * 2.0f + 1.0f);
        return make_orthographic(-r - 1.0f, r + 1.0f, -r - 1.0f, r + 1.0f, 0.05f, r * 4.0f + 2.0f)
             * look_at(eye, focus.center, up);
    }
private:
    Vec3 direction_;
};

// --- Factory: build the projector appropriate to a given light ---------------
class ShadowProjectorFactory {
public:
    static std::unique_ptr<IShadowProjector> for_spot(int spot_index, const SpotLight& s,
                                                      float default_far) {
        return std::make_unique<SpotShadowProjector>(spot_index, s.position, s.direction,
                                                     s.outer_cone, s.range, default_far);
    }
    static std::unique_ptr<IShadowProjector> for_directional(const DirectionalLight& d) {
        return std::make_unique<DirectionalShadowProjector>(d.direction);
    }
};

// --- RAII: GL depth texture-array + framebuffer for the shadow atlas ----------
class ShadowAtlas {
public:
    ShadowAtlas() = default;
    ~ShadowAtlas() { release(); }
    ShadowAtlas(const ShadowAtlas&) = delete;
    ShadowAtlas& operator=(const ShadowAtlas&) = delete;

    // Allocate (or reuse) storage for `layers` maps of dim x dim. Returns false if
    // the depth framebuffer is not complete on this GL implementation.
    bool ensure(int dim, int layers) noexcept {
        if (dim <= 0 || layers <= 0) { return false; }
        if (tex_ != 0 && dim_ == dim && layers_ == layers) { return true; }
        release();

        glGenTextures(1, &tex_);
        glBindTexture(GL_TEXTURE_2D_ARRAY, tex_);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, dim, dim, layers, 0,
                     GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

        glGenFramebuffers(1, &fbo_);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, tex_, 0, 0);
#if defined(MGL3D_PLATFORM_WEB)
        const GLenum none_buf = GL_NONE;
        glDrawBuffers(1, &none_buf);
#else
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
#endif
        const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            fprintf(stderr, "[mgl3d] shadow atlas FBO incomplete (0x%04x)\n", status);
            release();
            return false;
        }
        dim_ = dim;
        layers_ = layers;
        return true;
    }

    // Bind the framebuffer with `layer` as its depth attachment.
    void bind_layer(int layer) const noexcept {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, tex_, 0, layer);
    }

    [[nodiscard]] GLuint texture() const noexcept { return tex_; }
    [[nodiscard]] int    dim() const noexcept { return dim_; }
    [[nodiscard]] bool   valid() const noexcept { return tex_ != 0 && fbo_ != 0; }

    void release() noexcept {
        if (fbo_ != 0) { glDeleteFramebuffers(1, &fbo_); fbo_ = 0; }
        if (tex_ != 0) { glDeleteTextures(1, &tex_); tex_ = 0; }
        dim_ = 0;
        layers_ = 0;
    }
private:
    GLuint fbo_{0}, tex_{0};
    int    dim_{0}, layers_{0};
};

// --- Facade: selects lights, renders their depth maps, exposes shader data ----
class ShadowMapPass {
public:
    // Everything the lit shader needs to sample the maps this frame.
    struct Binding {
        int    count{0};                                 // active layers
        GLuint atlas_texture{0};
        int    dir_layer{-1};                            // layer of the directional light, or -1
        std::array<int, kMaxSpotLights>   spot_layer{};  // per spot -> layer, or -1
        std::array<Mat4, kMaxShadowMaps>  view_proj{};   // world->clip, per layer
        [[nodiscard]] bool active() const noexcept { return count > 0 && atlas_texture != 0; }
    };

    using MeshLookup = std::function<const MeshRecord*(const MeshHandle&)>;

    // Render up to `max_maps` depth maps (clamped to kMaxShadowMaps) for the lights
    // nearest the casters, and return the sampling data. `default_far` is the spot
    // far plane fallback when a spot has no explicit range.
    Binding render(int dim, int max_maps, float default_far,
                   const DirectionalLight& dir, const std::vector<SpotLight>& spots,
                   const std::vector<PendingDraw>& casters, const MeshLookup& lookup);

    void release() noexcept {
        atlas_.release();
        if (prog_static_ != 0)  { glDeleteProgram(prog_static_);  prog_static_ = 0; }
        if (prog_skinned_ != 0) { glDeleteProgram(prog_skinned_); prog_skinned_ = 0; }
        if (joint_tex_ != 0)    { glDeleteTextures(1, &joint_tex_); joint_tex_ = 0; }
        u_static_vp_ = u_static_model_ = -1;
        u_skin_vp_ = u_skin_model_ = u_skin_joints_ = -1;
    }

private:
    bool ensure_programs() noexcept;
    void draw_caster_depth(const Mat4& view_proj, const std::vector<PendingDraw>& casters,
                           const MeshLookup& lookup) noexcept;
    // World-space centre of a caster, skinning its hull vertices so skinned
    // characters (whose position lives in the joint palette) are located correctly.
    static bool caster_world_center(const PendingDraw& pd, const MeshLookup& lookup,
                                    Vec3& out_center);

    ShadowAtlas atlas_;
    GLuint prog_static_{0};
    GLuint prog_skinned_{0};
    GLuint joint_tex_{0};   // bone texture for skinned casters (see upload_joint_palette_texture)
    GLint  u_static_vp_{-1}, u_static_model_{-1};
    GLint  u_skin_vp_{-1}, u_skin_model_{-1}, u_skin_joints_{-1};
};

// ============================================================
// Shadow technique Strategy (unifies all three ShadowMethods)
// ============================================================
// Every shadow algorithm implements IShadowTechnique and hooks into the frame at
// the phase it needs: forward techniques (shadow mapping) render depth in
// prepare() and bind per-draw uniforms in bind(); overlay techniques (stencil /
// planar) draw a post-geometry pass in render(). A factory picks the concrete
// strategy from ShadowMethod, so the renderer holds one polymorphic pointer and
// never branches on the method again.

// Per-frame inputs every technique may need (references stay valid for the frame).
struct ShadowContext {
    const ShadowVolumeSettings&     settings;
    const QualitySettings&          quality;
    int                             render_mode;   // 0=wire 1=solid 2=textured 3=fullPBR
    Mat4                            view_proj;
    const DirectionalLight&         directional;
    const std::vector<SpotLight>&   spots;
    const std::vector<PendingDraw>& casters;
    ShadowMapPass::MeshLookup       mesh_lookup;
    RenderCounters&                 counters;
};

class IShadowTechnique {
public:
    virtual ~IShadowTechnique() = default;
    // Before the main geometry pass (forward techniques render their maps here).
    virtual void prepare(const ShadowContext&) {}
    // Per lit-program bind during geometry (forward techniques set their uniforms).
    virtual void bind(GLuint /*program*/) const {}
    // Should the lit shader use its WITH_SHADOW variant this frame?
    [[nodiscard]] virtual bool forward_active() const noexcept { return false; }
    // After the main geometry pass (overlay techniques draw here).
    virtual void render(const ShadowContext&) {}
    // Release any GL resources (called while the context is still valid).
    virtual void release() noexcept {}
};

// --- Forward technique: shadow mapping (wraps ShadowMapPass). ------------------
class ShadowMapTechnique final : public IShadowTechnique {
public:
    void prepare(const ShadowContext& ctx) override;
    void bind(GLuint program) const override;
    [[nodiscard]] bool forward_active() const noexcept override { return binding_.active(); }
    void release() noexcept override { pass_.release(); binding_ = ShadowMapPass::Binding{}; }
private:
    ShadowMapPass          pass_;
    ShadowMapPass::Binding binding_{};
};

// --- Overlay techniques: stencil volumes and planar projection. ---------------
// They share the entire silhouette/volume + planar-hull renderer; only whether
// the volume geometry is built (stencil) or skipped (planar) differs, so the two
// concrete strategies are one-liners over this base.
class OverlayShadowTechnique : public IShadowTechnique {
public:
    explicit OverlayShadowTechnique(bool planar_only) noexcept : planar_only_(planar_only) {}
    void render(const ShadowContext& ctx) override;
    void release() noexcept override;
protected:
    void init_resources() noexcept;

    bool planar_only_;
    bool   shadow_stencil_checked{false};
    bool   shadow_stencil_supported{false};
    GLuint shadow_volume_vao{0};
    GLuint shadow_volume_vbo{0};
    GLuint shadow_volume_program{0};
    GLuint shadow_overlay_vao{0};
    GLuint shadow_overlay_program{0};
    GLint  shadow_volume_vp_uniform{-1};
    GLint  shadow_volume_opacity_uniform{-1};
    GLint  shadow_overlay_opacity_uniform{-1};
    std::vector<Vec3> shadow_volume_vertices;
    std::vector<Vec3> shadow_planar_vertices;
    std::vector<Vec3> shadow_world_positions;
    std::vector<Vec3> shadow_hull_positions;
    std::vector<Vec2> shadow_projected_points;
    std::vector<Vec2> shadow_projected_hull;
    std::vector<unsigned char> shadow_face_facing;
};

class StencilShadowTechnique final : public OverlayShadowTechnique {
public:
    StencilShadowTechnique() noexcept : OverlayShadowTechnique(false) {}
};

class PlanarShadowTechnique final : public OverlayShadowTechnique {
public:
    PlanarShadowTechnique() noexcept : OverlayShadowTechnique(true) {}
};

// --- Factory: pick the concrete strategy for a ShadowMethod. -------------------
class ShadowTechniqueFactory {
public:
    static std::unique_ptr<IShadowTechnique> create(ShadowMethod method) {
        switch (method) {
            case ShadowMethod::PlanarProjected: return std::make_unique<PlanarShadowTechnique>();
            case ShadowMethod::ShadowMap:       return std::make_unique<ShadowMapTechnique>();
            case ShadowMethod::StencilVolumes:
            default:                            return std::make_unique<StencilShadowTechnique>();
        }
    }
};

struct TextureRecord {
    std::uint64_t bytes{0};
    unsigned int  gl_id{0};  // 0 = not uploaded
    int           width{0};
    int           height{0};
    TextureFormat format{TextureFormat::RGBA8};
    bool          generate_mips{false};
    bool          srgb{false};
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
    std::vector<SpotLight> spot_lights{};
    float            time_seconds{0.0f};
    float            spot_flicker{0.5f};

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
    std::vector<ParticleInstance> particle_upload_scratch;

    // Particle instanced rendering GL resources (created lazily)
    GLuint particle_quad_vao{0};
    GLuint particle_quad_vbo{0};
    GLuint particle_inst_vbo{0};
    GLuint particle_white_tex{0};

    // Debug line rendering (submit_debug_line → draw in draw_pending)
    GLuint debug_line_vao{0};
    GLuint debug_line_vbo{0};

    // Bone texture for skinned geometry in the main lit pass (see
    // upload_joint_palette_texture); created lazily on first skinned draw.
    GLuint joint_texture_{0};

    ShadowVolumeSettings shadow_volume_settings{};
    // Active shadow strategy, chosen by the factory from the current ShadowMethod
    // and swapped when the method changes. All three algorithms live behind it.
    std::unique_ptr<IShadowTechnique> shadow_technique_;
    ShadowMethod shadow_technique_method_{ShadowMethod::StencilVolumes};

    // Cached separate matrices for particle billboard uniforms
    Mat4 last_view_matrix{Mat4::identity()};
    Mat4 last_proj_matrix{Mat4::identity()};

    // GPU draw dispatch (populated by build_view, consumed by draw_pending).
    bool gl_ready_{false};
    unsigned int geo_program_{0};
    int          geo_mvp_uniform_{-1};
    std::vector<PendingDraw> pending_draws;
    // Shadow casters collected WITHOUT camera-frustum culling, so a caster's
    // shadow stays stable regardless of where the observer looks; bounded instead
    // by each light's range/cone during the shadow pass.
    std::vector<PendingDraw> shadow_casters;
    Vec3 camera_pos{};          // extracted from view matrix in build_view
    int  render_mode_{3};       // 0=wire 1=solid 2=textured 3=fullPBR

    void init_geo_shader() noexcept;
    void ensure_shadow_technique() noexcept;
    void delete_mesh_gl(MeshRecord& mr) noexcept;
    void gl_compile_package(PackageRecord& pkg) noexcept;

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
// GL helpers (geometry pass shader + mesh GPU management)
// ============================================================

namespace {

// Maps a variant dimension name ("WITH_BASE_COLOR_TEX") to the texture slot
// uniform name ("u_base_color_tex").  Returns empty if the name lacks the prefix.
std::string dim_to_slot_name(const std::string& dim_name) {
    constexpr std::string_view prefix = "WITH_";
    if (dim_name.size() <= prefix.size()
        || dim_name.compare(0, prefix.size(), prefix) != 0) {
        return {};
    }
    std::string rest = dim_name.substr(prefix.size());
    for (char& c : rest) { c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }
    return "u_" + rest;
}

// The formats CPU pixels can be uploaded in (HDR and depth formats can't).
bool cpu_uploadable(TextureFormat format) noexcept {
    return format == TextureFormat::RGBA8 || format == TextureFormat::RGBA8_SRGB
        || format == TextureFormat::R8 || format == TextureFormat::RG8;
}

// GL internal and base formats for a CPU-uploadable format.
bool gl_texture_formats(TextureFormat format, bool srgb, GLenum& internal_format, GLenum& base_format) noexcept {
    switch (format) {
        case TextureFormat::RGBA8:
            internal_format = srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8;
            base_format = GL_RGBA;
            return true;
        case TextureFormat::RGBA8_SRGB:
            internal_format = GL_SRGB8_ALPHA8;
            base_format = GL_RGBA;
            return true;
        case TextureFormat::R8:
            internal_format = GL_R8;
            base_format = GL_RED;
            return true;
        case TextureFormat::RG8:
            internal_format = GL_RG8;
            base_format = GL_RG;
            return true;
        default:
            return false;  // HDR / depth formats not supported via CPU upload path
    }
}

// Upload a CPU texture to GL.  Returns 0 on failure or empty pixels.
unsigned int gl_upload_texture(const TextureDesc& desc) noexcept {
    if (desc.pixels.empty()) { return 0; }
    GLenum internal_format = 0;
    GLenum base_format = 0;
    if (!gl_texture_formats(desc.format, desc.srgb, internal_format, base_format)) { return 0; }
    unsigned int tex = 0;
    glGenTextures(1, &tex);
    if (tex == 0) { return 0; }
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);  // rows are tightly packed (R8 and RG8 rows needn't be 4-byte multiples)
    glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(internal_format),
        desc.width, desc.height, 0, base_format, GL_UNSIGNED_BYTE, desc.pixels.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (desc.generate_mips) {
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    } else {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
}

// Returns the number of float components for a given vertex semantic.
int semantic_components(VertexSemantic s) noexcept {
    switch (s) {
        case VertexSemantic::Position:         return 3;
        case VertexSemantic::Normal:           return 3;
        case VertexSemantic::Tangent:          return 4;
        case VertexSemantic::TexCoord0:        return 2;
        case VertexSemantic::Color0:           return 4;
        case VertexSemantic::Joints0:          return 4;
        case VertexSemantic::Weights0:         return 4;
        case VertexSemantic::InstanceTransform:return 16;
        case VertexSemantic::InstanceTint:     return 4;
        case VertexSemantic::InstanceParam:    return 4;
    }
    return 0;
}

unsigned int compile_gl_shader(GLenum type, const char* src) noexcept {
    unsigned int sh = glCreateShader(type);
    if (sh == 0) {
        // WebGL returns a null shader when the drawing context is lost (or was never
        // made current). Calling glShaderSource on it throws a raw TypeError instead
        // of a diagnosable failure, so bail cleanly and let the caller report.
        fprintf(stderr, "[mgl3d] glCreateShader returned 0 (WebGL context lost?)\n");
        return 0;
    }
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    int ok = GL_FALSE;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[1024];
        glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
        fprintf(stderr, "[mgl3d] shader compile error:\n%s\n", log);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

unsigned int link_gl_program(unsigned int vert, unsigned int frag, const char* label) noexcept {
    if (vert == 0 || frag == 0) { return 0; }
    unsigned int prog = glCreateProgram();
    if (prog == 0) {
        fprintf(stderr, "[mgl3d] glCreateProgram returned 0 (WebGL context lost?)\n");
        return 0;
    }
    glAttachShader(prog, vert);
    glAttachShader(prog, frag);
    glLinkProgram(prog);
    int ok = GL_FALSE;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[1024];
        glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        fprintf(stderr, "[mgl3d] %s program link error:\n%s\n", label, log);
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

struct PositionKey {
    int x{0};
    int y{0};
    int z{0};
    [[nodiscard]] bool operator==(const PositionKey& rhs) const noexcept {
        return x == rhs.x && y == rhs.y && z == rhs.z;
    }
};

struct PositionKeyHash {
    [[nodiscard]] std::size_t operator()(const PositionKey& k) const noexcept {
        std::size_t h = static_cast<std::size_t>(static_cast<std::uint32_t>(k.x));
        h ^= static_cast<std::size_t>(static_cast<std::uint32_t>(k.y)) + 0x9e3779b9u + (h << 6) + (h >> 2);
        h ^= static_cast<std::size_t>(static_cast<std::uint32_t>(k.z)) + 0x9e3779b9u + (h << 6) + (h >> 2);
        return h;
    }
};

PositionKey position_key(Vec3 p) noexcept {
    constexpr float k_quantize = 100000.0f;
    return {
        static_cast<int>(std::lround(p.x * k_quantize)),
        static_cast<int>(std::lround(p.y * k_quantize)),
        static_cast<int>(std::lround(p.z * k_quantize)),
    };
}

std::uint64_t edge_key(std::uint32_t a, std::uint32_t b) noexcept {
    const std::uint32_t lo = std::min(a, b);
    const std::uint32_t hi = std::max(a, b);
    return (static_cast<std::uint64_t>(lo) << 32u) | static_cast<std::uint64_t>(hi);
}

Vec3 skin_shadow_position(Vec3 p,
                          Vec4 joints,
                          Vec4 weights,
                          const std::vector<Mat4>& palette) noexcept {
    Vec3 skinned{0.0f, 0.0f, 0.0f};
    float total_weight = 0.0f;
    const auto apply = [&](float joint, float weight) {
        if (weight <= 0.0f) { return; }
        const int index = static_cast<int>(joint + 0.5f);
        if (index < 0 || static_cast<std::size_t>(index) >= palette.size()) { return; }
        const Vec4 tp = palette[static_cast<std::size_t>(index)] * Vec4{p, 1.0f};
        skinned += tp.xyz() * weight;
        total_weight += weight;
    };

    apply(joints.x, weights.x);
    apply(joints.y, weights.y);
    apply(joints.z, weights.z);
    apply(joints.w, weights.w);
    return total_weight > 0.0f ? skinned : p;
}

MeshRecord::ShadowSource build_shadow_source(const MeshDesc& desc) {
    MeshRecord::ShadowSource out;
    if (desc.topology != PrimitiveTopology::Triangles
            || desc.layout.stride_floats == 0
            || desc.vertex_count == 0
            || desc.vertex_data.empty()) {
        return out;
    }

    std::uint32_t offset = 0;
    std::uint32_t position_offset = std::numeric_limits<std::uint32_t>::max();
    std::uint32_t joints_offset = std::numeric_limits<std::uint32_t>::max();
    std::uint32_t weights_offset = std::numeric_limits<std::uint32_t>::max();
    for (const auto& attr : desc.layout.attributes) {
        if (attr.semantic == VertexSemantic::Position) { position_offset = offset; }
        if (attr.semantic == VertexSemantic::Joints0) { joints_offset = offset; }
        if (attr.semantic == VertexSemantic::Weights0) { weights_offset = offset; }
        offset += static_cast<std::uint32_t>(std::max(semantic_components(attr.semantic), 0));
    }
    if (position_offset == std::numeric_limits<std::uint32_t>::max()) { return out; }
    if (position_offset + 3u > desc.layout.stride_floats) { return out; }
    const bool has_skin = joints_offset != std::numeric_limits<std::uint32_t>::max()
        && weights_offset != std::numeric_limits<std::uint32_t>::max()
        && joints_offset + 4u <= desc.layout.stride_floats
        && weights_offset + 4u <= desc.layout.stride_floats;
    out.has_skin = has_skin;

    std::unordered_map<PositionKey, std::uint32_t, PositionKeyHash> welded;
    welded.reserve(desc.vertex_count);
    if (has_skin) {
        out.joints.reserve(desc.vertex_count);
        out.weights.reserve(desc.vertex_count);
    }
    std::vector<std::uint32_t> remap(desc.vertex_count, 0u);
    for (std::uint32_t v = 0; v < desc.vertex_count; ++v) {
        const std::size_t vertex_base = static_cast<std::size_t>(v) * desc.layout.stride_floats;
        const std::size_t base = vertex_base + position_offset;
        const Vec3 p{
            desc.vertex_data[base + 0],
            desc.vertex_data[base + 1],
            desc.vertex_data[base + 2],
        };
        Vec4 joints{0.0f, 0.0f, 0.0f, 0.0f};
        Vec4 weights{1.0f, 0.0f, 0.0f, 0.0f};
        if (has_skin) {
            const std::size_t jb = vertex_base + joints_offset;
            const std::size_t wb = vertex_base + weights_offset;
            joints = {
                desc.vertex_data[jb + 0],
                desc.vertex_data[jb + 1],
                desc.vertex_data[jb + 2],
                desc.vertex_data[jb + 3],
            };
            weights = {
                desc.vertex_data[wb + 0],
                desc.vertex_data[wb + 1],
                desc.vertex_data[wb + 2],
                desc.vertex_data[wb + 3],
            };
        }
        const PositionKey key = position_key(p);
        const auto [it, inserted] = welded.emplace(key, static_cast<std::uint32_t>(out.positions.size()));
        if (inserted) {
            out.positions.push_back(p);
            if (has_skin) {
                out.joints.push_back(joints);
                out.weights.push_back(weights);
            }
        }
        remap[v] = it->second;
    }

    const std::uint32_t source_count = desc.indices.empty()
        ? desc.vertex_count
        : static_cast<std::uint32_t>(desc.indices.size());
    out.faces.reserve(source_count / 3u);
    std::unordered_map<std::uint64_t, std::uint32_t> edge_lookup;
    edge_lookup.reserve(static_cast<std::size_t>(source_count));

    const auto add_edge = [&](std::uint32_t a, std::uint32_t b, std::uint32_t face) {
        const std::uint64_t key = edge_key(a, b);
        const auto [it, inserted] =
            edge_lookup.emplace(key, static_cast<std::uint32_t>(out.edges.size()));
        if (inserted) {
            MeshRecord::ShadowSource::Edge e;
            e.first = {face, a, b};
            e.face_count = 1u;
            out.edges.push_back(e);
            return;
        }

        MeshRecord::ShadowSource::Edge& e = out.edges[it->second];
        if (e.face_count == 1u) {
            e.second = {face, a, b};
        }
        if (e.face_count < 255u) {
            ++e.face_count;
        }
    };

    for (std::uint32_t i = 0; i + 2u < source_count; i += 3u) {
        const std::uint32_t ia = desc.indices.empty() ? i + 0u : desc.indices[i + 0u];
        const std::uint32_t ib = desc.indices.empty() ? i + 1u : desc.indices[i + 1u];
        const std::uint32_t ic = desc.indices.empty() ? i + 2u : desc.indices[i + 2u];
        const std::uint32_t a = remap[ia];
        const std::uint32_t b = remap[ib];
        const std::uint32_t c = remap[ic];
        if (a == b || b == c || c == a) { continue; }
        const std::uint32_t face = static_cast<std::uint32_t>(out.faces.size());
        out.faces.push_back({a, b, c});
        add_edge(a, b, face);
        add_edge(b, c, face);
        add_edge(c, a, face);
    }

    // Precompute extreme vertices for cheap planar-shadow footprints. For a spread
    // of directions, the vertex furthest along each direction is a convex-hull
    // vertex; their union approximates the hull vertex set. Denser sampling in the
    // horizontal plane, since floor drop-shadow outlines are mostly horizontal.
    if (!out.positions.empty()) {
        std::vector<Vec3> dirs;
        constexpr int k_azimuths = 24;
        const float elevations[] = {-0.6f, 0.0f, 0.6f};
        for (float ey : elevations) {
            const float horiz = std::sqrt(std::max(0.0f, 1.0f - ey * ey));
            for (int a = 0; a < k_azimuths; ++a) {
                const float ang = (static_cast<float>(a) / k_azimuths) * 2.0f * k_pi;
                dirs.push_back({std::cos(ang) * horiz, ey, std::sin(ang) * horiz});
            }
        }
        dirs.push_back({0.0f, 1.0f, 0.0f});
        dirs.push_back({0.0f, -1.0f, 0.0f});

        std::vector<std::uint8_t> on_hull(out.positions.size(), 0u);
        for (const Vec3& d : dirs) {
            std::uint32_t best = 0u;
            float best_dot = -std::numeric_limits<float>::max();
            for (std::uint32_t i = 0; i < out.positions.size(); ++i) {
                const float dp = dot(out.positions[i], d);
                if (dp > best_dot) { best_dot = dp; best = i; }
            }
            on_hull[best] = 1u;
        }
        for (std::uint32_t i = 0; i < on_hull.size(); ++i) {
            if (on_hull[i]) { out.hull_indices.push_back(i); }
        }
    }
    return out;
}

}  // namespace

#if defined(MGL3D_PLATFORM_WEB)
static constexpr const char* k_geo_vert = R"(#version 300 es
layout(location=0) in vec3 aPosition;
layout(location=1) in vec3 aNormal;
uniform mat4 uMVP;
out vec3 vNormal;
void main() { gl_Position = uMVP * vec4(aPosition, 1.0); vNormal = aNormal; }
)";
static constexpr const char* k_geo_frag = R"(#version 300 es
precision mediump float;
in vec3 vNormal;
out vec4 fragColor;
void main() {
    vec3 N = normalize(vNormal);
    float d = max(dot(N, normalize(vec3(0.6, 1.0, 0.5))), 0.0);
    fragColor = vec4(vec3(0.55 + 0.4 * d), 1.0);
}
)";
static constexpr const char* k_shadow_volume_vert = R"(#version 300 es
layout(location=0) in vec3 aPosition;
uniform mat4 u_vp;
void main() { gl_Position = u_vp * vec4(aPosition, 1.0); }
)";
static constexpr const char* k_shadow_volume_frag = R"(#version 300 es
precision mediump float;
uniform float u_opacity;
out vec4 fragColor;
// Multiplicative shadow: output the factor the lit surface is scaled by, so a
// fully opaque shadow drives the surface to black just like an unlit area.
void main() { fragColor = vec4(vec3(1.0 - clamp(u_opacity, 0.0, 1.0)), 1.0); }
)";
static constexpr const char* k_shadow_overlay_vert = R"(#version 300 es
const vec2 k_pos[3] = vec2[3](
    vec2(-1.0, -1.0),
    vec2( 3.0, -1.0),
    vec2(-1.0,  3.0)
);
void main() { gl_Position = vec4(k_pos[gl_VertexID], 0.0, 1.0); }
)";
static constexpr const char* k_shadow_overlay_frag = R"(#version 300 es
precision mediump float;
uniform float u_opacity;
out vec4 fragColor;
void main() { fragColor = vec4(vec3(1.0 - clamp(u_opacity, 0.0, 1.0)), 1.0); }
)";
static constexpr const char* k_shadow_map_vert = R"(#version 300 es
layout(location=0) in vec3 a_position;
uniform mat4 u_light_vp;
uniform mat4 u_model;
void main() { gl_Position = u_light_vp * u_model * vec4(a_position, 1.0); }
)";
static constexpr const char* k_shadow_map_skin_vert = R"(#version 300 es
layout(location=0) in vec3 a_position;
layout(location=5) in vec4 a_joints;
layout(location=6) in vec4 a_weights;
uniform mat4 u_light_vp;
uniform mat4 u_model;
uniform highp sampler2D u_joint_tex;
mat4 mgl_joint_matrix(int i) {
    return mat4(texelFetch(u_joint_tex, ivec2(0, i), 0),
                texelFetch(u_joint_tex, ivec2(1, i), 0),
                texelFetch(u_joint_tex, ivec2(2, i), 0),
                texelFetch(u_joint_tex, ivec2(3, i), 0));
}
void main() {
    mat4 skin = a_weights.x * mgl_joint_matrix(int(a_joints.x))
              + a_weights.y * mgl_joint_matrix(int(a_joints.y))
              + a_weights.z * mgl_joint_matrix(int(a_joints.z))
              + a_weights.w * mgl_joint_matrix(int(a_joints.w));
    vec3 p = (skin * vec4(a_position, 1.0)).xyz;
    gl_Position = u_light_vp * u_model * vec4(p, 1.0);
}
)";
static constexpr const char* k_shadow_map_frag = R"(#version 300 es
precision mediump float;
void main() {}
)";
#else
static constexpr const char* k_geo_vert = R"(#version 330 core
layout(location=0) in vec3 aPosition;
layout(location=1) in vec3 aNormal;
uniform mat4 uMVP;
out vec3 vNormal;
void main() { gl_Position = uMVP * vec4(aPosition, 1.0); vNormal = aNormal; }
)";
static constexpr const char* k_geo_frag = R"(#version 330 core
in vec3 vNormal;
out vec4 fragColor;
void main() {
    vec3 N = normalize(vNormal);
    float d = max(dot(N, normalize(vec3(0.6, 1.0, 0.5))), 0.0);
    fragColor = vec4(vec3(0.55 + 0.4 * d), 1.0);
}
)";
static constexpr const char* k_shadow_volume_vert = R"(#version 330 core
layout(location=0) in vec3 aPosition;
uniform mat4 u_vp;
void main() { gl_Position = u_vp * vec4(aPosition, 1.0); }
)";
static constexpr const char* k_shadow_volume_frag = R"(#version 330 core
uniform float u_opacity;
out vec4 fragColor;
// Multiplicative shadow: output the factor the lit surface is scaled by, so a
// fully opaque shadow drives the surface to black just like an unlit area.
void main() { fragColor = vec4(vec3(1.0 - clamp(u_opacity, 0.0, 1.0)), 1.0); }
)";
static constexpr const char* k_shadow_overlay_vert = R"(#version 330 core
const vec2 k_pos[3] = vec2[3](
    vec2(-1.0, -1.0),
    vec2( 3.0, -1.0),
    vec2(-1.0,  3.0)
);
void main() { gl_Position = vec4(k_pos[gl_VertexID], 0.0, 1.0); }
)";
static constexpr const char* k_shadow_overlay_frag = R"(#version 330 core
uniform float u_opacity;
out vec4 fragColor;
void main() { fragColor = vec4(vec3(1.0 - clamp(u_opacity, 0.0, 1.0)), 1.0); }
)";
static constexpr const char* k_shadow_map_vert = R"(#version 330 core
layout(location=0) in vec3 a_position;
uniform mat4 u_light_vp;
uniform mat4 u_model;
void main() { gl_Position = u_light_vp * u_model * vec4(a_position, 1.0); }
)";
static constexpr const char* k_shadow_map_skin_vert = R"(#version 330 core
layout(location=0) in vec3 a_position;
layout(location=5) in vec4 a_joints;
layout(location=6) in vec4 a_weights;
uniform mat4 u_light_vp;
uniform mat4 u_model;
uniform highp sampler2D u_joint_tex;
mat4 mgl_joint_matrix(int i) {
    return mat4(texelFetch(u_joint_tex, ivec2(0, i), 0),
                texelFetch(u_joint_tex, ivec2(1, i), 0),
                texelFetch(u_joint_tex, ivec2(2, i), 0),
                texelFetch(u_joint_tex, ivec2(3, i), 0));
}
void main() {
    mat4 skin = a_weights.x * mgl_joint_matrix(int(a_joints.x))
              + a_weights.y * mgl_joint_matrix(int(a_joints.y))
              + a_weights.z * mgl_joint_matrix(int(a_joints.z))
              + a_weights.w * mgl_joint_matrix(int(a_joints.w));
    vec3 p = (skin * vec4(a_position, 1.0)).xyz;
    gl_Position = u_light_vp * u_model * vec4(p, 1.0);
}
)";
static constexpr const char* k_shadow_map_frag = R"(#version 330 core
void main() {}
)";
#endif

void RenderSystem::Impl::init_geo_shader() noexcept {
    unsigned int vert = compile_gl_shader(GL_VERTEX_SHADER,   k_geo_vert);
    unsigned int frag = compile_gl_shader(GL_FRAGMENT_SHADER, k_geo_frag);
    if (vert == 0 || frag == 0) {
        if (vert) glDeleteShader(vert);
        if (frag) glDeleteShader(frag);
        return;
    }
    unsigned int prog = glCreateProgram();
    if (prog == 0) {
        glDeleteShader(vert);
        glDeleteShader(frag);
        fprintf(stderr, "[mgl3d] glCreateProgram returned 0 (WebGL context lost?)\n");
        return;
    }
    glAttachShader(prog, vert);
    glAttachShader(prog, frag);
    glLinkProgram(prog);
    glDeleteShader(vert);
    glDeleteShader(frag);
    int ok = GL_FALSE;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (ok != GL_TRUE) {
        char log[1024];
        glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        fprintf(stderr, "[mgl3d] geo program link error:\n%s\n", log);
        glDeleteProgram(prog);
        return;
    }
    geo_program_     = prog;
    geo_mvp_uniform_ = glGetUniformLocation(prog, "uMVP");
}

bool ShadowMapPass::ensure_programs() noexcept {
    if (prog_static_ == 0) {
        const unsigned int v = compile_gl_shader(GL_VERTEX_SHADER, k_shadow_map_vert);
        const unsigned int f = compile_gl_shader(GL_FRAGMENT_SHADER, k_shadow_map_frag);
        prog_static_ = link_gl_program(v, f, "shadow-depth");
        if (v) { glDeleteShader(v); }
        if (f) { glDeleteShader(f); }
        if (prog_static_ != 0) {
            u_static_vp_    = glGetUniformLocation(prog_static_, "u_light_vp");
            u_static_model_ = glGetUniformLocation(prog_static_, "u_model");
        }
    }
    if (prog_skinned_ == 0) {
        const unsigned int v = compile_gl_shader(GL_VERTEX_SHADER, k_shadow_map_skin_vert);
        const unsigned int f = compile_gl_shader(GL_FRAGMENT_SHADER, k_shadow_map_frag);
        prog_skinned_ = link_gl_program(v, f, "shadow-depth-skin");
        if (v) { glDeleteShader(v); }
        if (f) { glDeleteShader(f); }
        if (prog_skinned_ != 0) {
            u_skin_vp_     = glGetUniformLocation(prog_skinned_, "u_light_vp");
            u_skin_model_  = glGetUniformLocation(prog_skinned_, "u_model");
            u_skin_joints_ = glGetUniformLocation(prog_skinned_, "u_joint_tex");
        }
    }
    return prog_static_ != 0 && prog_skinned_ != 0;
}

bool ShadowMapPass::caster_world_center(const PendingDraw& pd, const MeshLookup& lookup,
                                        Vec3& out_center) {
    const MeshRecord* mr = lookup(pd.mesh);
    if (mr == nullptr || mr->shadow_source.positions.empty()) { return false; }
    const auto& src = mr->shadow_source;
    const auto& jp = draw_joint_palette(pd);
    const bool skinned = !jp.empty() && src.has_skin
        && src.joints.size() == src.positions.size()
        && src.weights.size() == src.positions.size();
    const bool have_hull = !src.hull_indices.empty();
    const std::size_t count = have_hull ? src.hull_indices.size() : src.positions.size();
    if (count == 0u) { return false; }
    Vec3 sum{};
    for (std::size_t k = 0; k < count; ++k) {
        const std::uint32_t vi = have_hull ? src.hull_indices[k] : static_cast<std::uint32_t>(k);
        const Vec3 local = skinned
            ? skin_shadow_position(src.positions[vi], src.joints[vi], src.weights[vi], jp)
            : src.positions[vi];
        sum += transform_point(pd.transform, local);
    }
    out_center = sum / static_cast<float>(count);
    return true;
}

void ShadowMapPass::draw_caster_depth(const Mat4& view_proj,
                                      const std::vector<PendingDraw>& casters,
                                      const MeshLookup& lookup) noexcept {
    const float* vp = reinterpret_cast<const float*>(&view_proj);
    for (const PendingDraw& pd : casters) {
        const MeshRecord* mr = lookup(pd.mesh);
        if (mr == nullptr || mr->vao == 0) { continue; }
        const auto& jp = draw_joint_palette(pd);
        const bool skinned = !jp.empty();

        if (skinned) {
            glUseProgram(prog_skinned_);
            glUniformMatrix4fv(u_skin_vp_, 1, GL_FALSE, vp);
            glUniformMatrix4fv(u_skin_model_, 1, GL_FALSE,
                reinterpret_cast<const float*>(&pd.transform));
            upload_joint_palette_texture(joint_tex_, u_skin_joints_, jp);
        } else {
            glUseProgram(prog_static_);
            glUniformMatrix4fv(u_static_vp_, 1, GL_FALSE, vp);
            glUniformMatrix4fv(u_static_model_, 1, GL_FALSE,
                reinterpret_cast<const float*>(&pd.transform));
        }

        glBindVertexArray(mr->vao);
        const std::uint32_t count = mr->info.index_count > 0
            ? mr->info.index_count : mr->info.vertex_count;
        if (mr->info.index_type == MeshIndexType::U16) {
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(count), GL_UNSIGNED_SHORT, nullptr);
        } else if (mr->info.index_type == MeshIndexType::U32) {
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(count), GL_UNSIGNED_INT, nullptr);
        } else {
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(count));
        }
    }
}

ShadowMapPass::Binding ShadowMapPass::render(
        int dim, int max_maps, float default_far,
        const DirectionalLight& dir, const std::vector<SpotLight>& spots,
        const std::vector<PendingDraw>& casters, const MeshLookup& lookup) {
    Binding out;
    out.spot_layer.fill(-1);
    for (Mat4& m : out.view_proj) { m = Mat4::identity(); }

    if (!ensure_programs()) { return out; }
    const int layers = std::clamp(max_maps, 1, kMaxShadowMaps);
    if (!atlas_.ensure(dim, layers)) { return out; }

    // Locate every caster in world space (skinning handled) and derive the focus
    // sphere the maps must cover.
    std::vector<Vec3> centers;
    centers.reserve(casters.size());
    Vec3 centroid{};
    for (const PendingDraw& pd : casters) {
        Vec3 c{};
        if (!caster_world_center(pd, lookup, c)) { continue; }
        centers.push_back(c);
        centroid += c;
    }
    if (centers.empty()) { return out; }
    centroid = centroid / static_cast<float>(centers.size());
    float radius = 1.0f;
    for (const Vec3& c : centers) { radius = std::max(radius, (c - centroid).length() + 1.0f); }
    const ShadowFocus focus{centroid, radius};

    // Choose the spotlights to shadow: rank by how near their closest caster is,
    // so torches that actually light a caster win the limited map slots. This is
    // what lets crates by different torches all cast - not just the hero's light.
    struct Candidate { int spot_index; float nearest_sq; };
    std::vector<Candidate> cands;
    for (std::size_t i = 0; i < spots.size() && i < kMaxSpotLights; ++i) {
        const SpotLight& s = spots[i];
        if (s.intensity <= 0.0f) { continue; }
        if (s.outer_cone >= k_pi - 0.01f) { continue; }     // omni point: no single frustum
        if (s.direction.length_squared() <= 1e-8f) { continue; }
        float nearest = std::numeric_limits<float>::max();
        for (const Vec3& c : centers) {
            nearest = std::min(nearest, (s.position - c).length_squared());
        }
        // Skip spots with no caster in reach so a scarce layer is not wasted.
        if (s.range > 0.0f && nearest > (s.range + radius) * (s.range + radius)) { continue; }
        cands.push_back({static_cast<int>(i), nearest});
    }
    std::sort(cands.begin(), cands.end(),
        [](const Candidate& a, const Candidate& b) { return a.nearest_sq < b.nearest_sq; });

    // Build a projector (Factory) per chosen light, up to the layer budget.
    std::vector<std::unique_ptr<IShadowProjector>> projectors;
    for (const Candidate& cand : cands) {
        if (static_cast<int>(projectors.size()) >= layers) { break; }
        projectors.push_back(ShadowProjectorFactory::for_spot(
            cand.spot_index, spots[static_cast<std::size_t>(cand.spot_index)], default_far));
    }
    // A leftover layer goes to the directional light (shadows the whole scene).
    if (static_cast<int>(projectors.size()) < layers
            && dir.intensity > 0.0f && dir.direction.length_squared() > 1e-8f) {
        projectors.push_back(ShadowProjectorFactory::for_directional(dir));
    }
    if (projectors.empty()) { return out; }

    // Render each projector's depth map into its atlas layer.
    GLint prev_fbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
    GLint prev_vp[4];
    glGetIntegerv(GL_VIEWPORT, prev_vp);

    glDisable(GL_STENCIL_TEST);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);            // caster meshes are not guaranteed closed
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.0f, 4.0f);        // push depth back to fight shadow acne
    glViewport(0, 0, atlas_.dim(), atlas_.dim());

    for (int layer = 0; layer < static_cast<int>(projectors.size()); ++layer) {
        const IShadowProjector& proj = *projectors[static_cast<std::size_t>(layer)];
        const Mat4 vp = proj.view_proj(focus);
        atlas_.bind_layer(layer);
        glClear(GL_DEPTH_BUFFER_BIT);
        draw_caster_depth(vp, casters, lookup);

        out.view_proj[static_cast<std::size_t>(layer)] = vp;
        const int si = proj.spot_index();
        if (si >= 0 && si < static_cast<int>(kMaxSpotLights)) {
            out.spot_layer[static_cast<std::size_t>(si)] = layer;
        } else if (si < 0) {
            out.dir_layer = layer;
        }
    }

    glBindVertexArray(0);
    glUseProgram(0);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(0.0f, 0.0f);
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prev_fbo));
    glViewport(prev_vp[0], prev_vp[1], prev_vp[2], prev_vp[3]);

    out.count = static_cast<int>(projectors.size());
    out.atlas_texture = atlas_.texture();
    return out;
}


// ============================================================
// Shadow technique out-of-line definitions
// ============================================================

void OverlayShadowTechnique::init_resources() noexcept {
    if (shadow_volume_program == 0) {
        const unsigned int vert = compile_gl_shader(GL_VERTEX_SHADER, k_shadow_volume_vert);
        const unsigned int frag = compile_gl_shader(GL_FRAGMENT_SHADER, k_shadow_volume_frag);
        shadow_volume_program = link_gl_program(vert, frag, "shadow-volume");
        if (vert != 0) { glDeleteShader(vert); }
        if (frag != 0) { glDeleteShader(frag); }
        if (shadow_volume_program != 0) {
            shadow_volume_vp_uniform = glGetUniformLocation(shadow_volume_program, "u_vp");
            shadow_volume_opacity_uniform = glGetUniformLocation(shadow_volume_program, "u_opacity");
        }
    }

    if (shadow_overlay_program == 0) {
        const unsigned int vert = compile_gl_shader(GL_VERTEX_SHADER, k_shadow_overlay_vert);
        const unsigned int frag = compile_gl_shader(GL_FRAGMENT_SHADER, k_shadow_overlay_frag);
        shadow_overlay_program = link_gl_program(vert, frag, "shadow-overlay");
        if (vert != 0) { glDeleteShader(vert); }
        if (frag != 0) { glDeleteShader(frag); }
        if (shadow_overlay_program != 0) {
            shadow_overlay_opacity_uniform = glGetUniformLocation(shadow_overlay_program, "u_opacity");
        }
    }

    if (shadow_volume_vao == 0) {
        glGenVertexArrays(1, &shadow_volume_vao);
        glGenBuffers(1, &shadow_volume_vbo);
        glBindVertexArray(shadow_volume_vao);
        glBindBuffer(GL_ARRAY_BUFFER, shadow_volume_vbo);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, static_cast<GLsizei>(sizeof(Vec3)), nullptr);
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    if (shadow_overlay_vao == 0) {
        glGenVertexArrays(1, &shadow_overlay_vao);
    }
}

void OverlayShadowTechnique::release() noexcept {
    if (shadow_volume_vao != 0)  { glDeleteVertexArrays(1, &shadow_volume_vao);  shadow_volume_vao = 0; }
    if (shadow_volume_vbo != 0)  { glDeleteBuffers(1, &shadow_volume_vbo);       shadow_volume_vbo = 0; }
    if (shadow_overlay_vao != 0) { glDeleteVertexArrays(1, &shadow_overlay_vao); shadow_overlay_vao = 0; }
    if (shadow_volume_program != 0) {
        glDeleteProgram(shadow_volume_program);
        shadow_volume_program = 0;
        shadow_volume_vp_uniform = -1;
        shadow_volume_opacity_uniform = -1;
    }
    if (shadow_overlay_program != 0) {
        glDeleteProgram(shadow_overlay_program);
        shadow_overlay_program = 0;
        shadow_overlay_opacity_uniform = -1;
    }
    shadow_stencil_checked = false;
    shadow_stencil_supported = false;
    shadow_volume_vertices.clear();
    shadow_planar_vertices.clear();
    shadow_world_positions.clear();
    shadow_hull_positions.clear();
    shadow_projected_points.clear();
    shadow_projected_hull.clear();
    shadow_face_facing.clear();
}

void OverlayShadowTechnique::render(const ShadowContext& ctx) {
    const ShadowVolumeSettings& settings = ctx.settings;
    ctx.counters.shadow_stencil_bits = 0;
    ctx.counters.shadow_lights = 0;
    ctx.counters.shadow_casters = 0;
    ctx.counters.shadow_batches = 0;
    ctx.counters.shadow_volume_vertices = 0;
    ctx.counters.shadow_planar_vertices = 0;
    ctx.counters.shadow_volume_overflows = 0;
    if (!settings.enabled || settings.opacity <= 0.0f || ctx.casters.empty()) { return; }
    if (ctx.render_mode == 0) { return; }

    GLint bits = 0;
    if (!shadow_stencil_checked) {
        glGetIntegerv(GL_STENCIL_BITS, &bits);
        shadow_stencil_supported = bits > 0;
        shadow_stencil_checked = true;
    } else if (shadow_stencil_supported) {
        glGetIntegerv(GL_STENCIL_BITS, &bits);
    }
    ctx.counters.shadow_stencil_bits = static_cast<std::uint32_t>(std::max(bits, 0));
    const bool stencil_available = shadow_stencil_supported;

    init_resources();
    if (shadow_volume_program == 0 || shadow_volume_vao == 0 || shadow_volume_vbo == 0
            || (stencil_available && (shadow_overlay_program == 0 || shadow_overlay_vao == 0))) {
        return;
    }

    struct ShadowLight {
        bool directional{true};
        bool cone_limited{false};
        Vec3 direction{0.0f, -1.0f, 0.0f};  // directional: light travel dir; punctual: cone axis
        Vec3 position{};
        float cos_outer{-1.0f};
        float range{0.0f};
        float extrusion_distance{50.0f};
        float opacity{0.42f};
    };

    // Build the candidate light set. Every caster is later assigned to the single
    // light nearest to IT (not to the camera, and not one global light for the
    // whole scene) - so each shadow's direction depends only on the caster and
    // its closest light, and never on the observer. The directional light is a
    // fallback used only for casters no spotlight reaches.
    std::vector<ShadowLight> shadow_lights;
    int directional_index = -1;

    if (ctx.render_mode == 3 && settings.max_shadowed_spot_lights > 0u) {
        for (const SpotLight& spot : ctx.spots) {
            if (spot.intensity <= 0.0f) { continue; }

            const bool point_light = spot.outer_cone >= k_pi - 0.01f;
            if (!point_light && spot.direction.length_squared() <= 1e-8f) { continue; }

            ShadowLight light;
            light.directional = false;
            light.cone_limited = !point_light;
            light.position = spot.position;
            light.direction = point_light ? Vec3{0.0f, -1.0f, 0.0f} : normalize(spot.direction);
            light.cos_outer = point_light ? -1.0f : std::cos(spot.outer_cone);
            light.range = spot.range;
            light.extrusion_distance = spot.range > 0.0f
                ? std::min(settings.extrusion_distance, std::max(1.0f, spot.range))
                : settings.extrusion_distance;
            light.opacity = settings.opacity;
            shadow_lights.push_back(light);
        }
    }

    if (ctx.directional.intensity > 0.0f
            && ctx.directional.direction.length_squared() > 1e-8f) {
        ShadowLight light;
        light.directional = true;
        light.direction = normalize(ctx.directional.direction);
        light.extrusion_distance = settings.extrusion_distance;
        light.opacity = settings.opacity;
        directional_index = static_cast<int>(shadow_lights.size());
        shadow_lights.push_back(light);
    }

    if (shadow_lights.empty()) { return; }

    const std::uint32_t max_vertices = settings.max_volume_vertices;

    const auto bounds_radius = [](const Aabb& bounds) noexcept {
        return bounds.half_size().length();
    };
    const auto punctual_light_affects_bounds = [&](const ShadowLight& light, const Aabb& bounds) {
        if (light.directional || !bounds.is_valid()) { return true; }

        const Vec3 center = bounds.center();
        const float radius = bounds_radius(bounds);
        const Vec3 to_center = center - light.position;
        const float dist_sq = to_center.length_squared();
        if (light.range > 0.0f) {
            const float range_with_radius = light.range + radius;
            if (dist_sq > range_with_radius * range_with_radius) { return false; }
        }
        if (light.cone_limited && dist_sq > 1e-8f) {
            const float dist = std::sqrt(dist_sq);
            const Vec3 dir_to_center = to_center / dist;
            const float cone_margin = std::min(1.0f, radius / std::max(dist, 1e-4f));
            if (dot(dir_to_center, light.direction) + cone_margin < light.cos_outer) {
                return false;
            }
        }
        return true;
    };

    // Assign every caster to the single light nearest to it. Spotlights are ranked
    // by distance from the caster's centre; a caster no spotlight reaches falls
    // back to the directional light. This makes each shadow depend only on its
    // caster and closest light - fully independent of the camera.
    std::vector<int> caster_light(ctx.casters.size(), -1);
    for (std::size_t ci = 0; ci < ctx.casters.size(); ++ci) {
        const Aabb& bounds = ctx.casters[ci].world_bounds;
        const Vec3 center = bounds.is_valid() ? bounds.center() : Vec3{};
        int best = -1;
        float best_dist_sq = std::numeric_limits<float>::max();
        for (std::size_t li = 0; li < shadow_lights.size(); ++li) {
            const ShadowLight& light = shadow_lights[li];
            if (light.directional) { continue; }
            if (!punctual_light_affects_bounds(light, bounds)) { continue; }
            const float dist_sq = (light.position - center).length_squared();
            if (dist_sq < best_dist_sq) {
                best_dist_sq = dist_sq;
                best = static_cast<int>(li);
            }
        }
        caster_light[ci] = (best >= 0) ? best : directional_index;
    }

    const auto append_hull_triangle = [&](Vec3 a, Vec3 b, Vec3 c) {
        if (shadow_planar_vertices.size() + 3u > max_vertices) { return; }
        shadow_planar_vertices.push_back(a);
        shadow_planar_vertices.push_back(b);
        shadow_planar_vertices.push_back(c);
    };

    const auto append_planar_shadow = [&](const ShadowLight& light,
                                          const std::vector<Vec3>& world_positions) {
        constexpr float k_plane_y = 0.012f;
        constexpr float k_epsilon = 1e-4f;
        constexpr float k_unique_epsilon = 1e-3f;

        shadow_projected_points.clear();
        shadow_projected_points.reserve(world_positions.size());

        for (const Vec3& p : world_positions) {
            Vec3 projected{};
            if (light.directional) {
                if (std::abs(light.direction.y) <= k_epsilon) { continue; }
                const float t = (0.0f - p.y) / light.direction.y;
                if (t < 0.0f || t > light.extrusion_distance) { continue; }
                projected = p + light.direction * t;
            } else {
                const Vec3 ray = p - light.position;
                if (std::abs(ray.y) <= k_epsilon) { continue; }
                const float t = (0.0f - light.position.y) / ray.y;
                if (t < 1.0f) { continue; }
                projected = light.position + ray * t;
                if (light.range > 0.0f && (projected - light.position).length() > light.range) {
                    continue;
                }
            }

            if (!std::isfinite(projected.x) || !std::isfinite(projected.z)) { continue; }
            shadow_projected_points.push_back({projected.x, projected.z});
        }

        if (shadow_projected_points.size() < 3u) { return; }

        std::sort(shadow_projected_points.begin(), shadow_projected_points.end(),
            [](const Vec2& a, const Vec2& b) {
                if (a.x != b.x) { return a.x < b.x; }
                return a.y < b.y;
            });
        shadow_projected_points.erase(
            std::unique(shadow_projected_points.begin(), shadow_projected_points.end(),
                [](const Vec2& a, const Vec2& b) {
                    return std::abs(a.x - b.x) <= k_unique_epsilon
                        && std::abs(a.y - b.y) <= k_unique_epsilon;
                }),
            shadow_projected_points.end());
        if (shadow_projected_points.size() < 3u) { return; }

        const auto cross2 = [](const Vec2& o, const Vec2& a, const Vec2& b) noexcept {
            return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
        };

        shadow_projected_hull.clear();
        shadow_projected_hull.reserve(shadow_projected_points.size() * 2u);
        for (const Vec2& p : shadow_projected_points) {
            while (shadow_projected_hull.size() >= 2u
                    && cross2(shadow_projected_hull[shadow_projected_hull.size() - 2u],
                              shadow_projected_hull.back(), p) <= 0.0f) {
                shadow_projected_hull.pop_back();
            }
            shadow_projected_hull.push_back(p);
        }

        const std::size_t lower_size = shadow_projected_hull.size();
        for (std::size_t i = shadow_projected_points.size(); i-- > 0u; ) {
            const Vec2& p = shadow_projected_points[i];
            while (shadow_projected_hull.size() > lower_size
                    && cross2(shadow_projected_hull[shadow_projected_hull.size() - 2u],
                              shadow_projected_hull.back(), p) <= 0.0f) {
                shadow_projected_hull.pop_back();
            }
            shadow_projected_hull.push_back(p);
        }
        if (!shadow_projected_hull.empty()) { shadow_projected_hull.pop_back(); }
        if (shadow_projected_hull.size() < 3u) { return; }

        Vec2 center{0.0f, 0.0f};
        for (const Vec2& p : shadow_projected_hull) { center += p; }
        center = center / static_cast<float>(shadow_projected_hull.size());
        const Vec3 c{center.x, k_plane_y, center.y};

        for (std::size_t i = 0; i < shadow_projected_hull.size(); ++i) {
            const Vec2& a = shadow_projected_hull[i];
            const Vec2& b = shadow_projected_hull[(i + 1u) % shadow_projected_hull.size()];
            append_hull_triangle(c, Vec3{a.x, k_plane_y, a.y}, Vec3{b.x, k_plane_y, b.y});
        }
    };

    const auto draw_shadow_batch = [&](float opacity) {
        if (!stencil_available || shadow_volume_vertices.empty()) { return; }

        glBindBuffer(GL_ARRAY_BUFFER, shadow_volume_vbo);
        glBufferData(GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(shadow_volume_vertices.size() * sizeof(Vec3)),
            shadow_volume_vertices.data(), GL_STREAM_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);

        const auto draw_volume_geometry = [&]() {
            glUseProgram(shadow_volume_program);
            if (shadow_volume_vp_uniform >= 0) {
                glUniformMatrix4fv(shadow_volume_vp_uniform, 1, GL_FALSE,
                    reinterpret_cast<const float*>(&ctx.view_proj));
            }
            glBindVertexArray(shadow_volume_vao);
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(shadow_volume_vertices.size()));
        };

        glEnable(GL_STENCIL_TEST);
        glStencilMask(0xFF);
        glClearStencil(0);
        glClear(GL_STENCIL_BUFFER_BIT);

        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_FALSE);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glDisable(GL_BLEND);
        glDisable(GL_CULL_FACE);
        glStencilFunc(GL_ALWAYS, 0, 0xFF);
        // Carmack's reverse: closed volumes update stencil on depth fail, so
        // camera/near-plane intersection does not erase otherwise valid masks.
        glStencilOpSeparate(GL_BACK,  GL_KEEP, GL_INCR_WRAP, GL_KEEP);
        glStencilOpSeparate(GL_FRONT, GL_KEEP, GL_DECR_WRAP, GL_KEEP);
        draw_volume_geometry();

        // Visibility-biased safety net: if exact front/back counting cancels
        // because a mesh is imperfectly closed or wound, mark pixels that have
        // any hidden volume surface behind the scene depth. This keeps actor and
        // crate shadows observable while the exact count still handles the
        // normal closed-volume case.
        glStencilMask(0x80);
        glStencilFunc(GL_ALWAYS, 0x80, 0x80);
        glStencilOp(GL_KEEP, GL_REPLACE, GL_KEEP);
        draw_volume_geometry();

        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glStencilMask(0x00);
        glStencilFunc(GL_NOTEQUAL, 0, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        // Multiplicative darkening so shadowed pixels reach the same deep tone as
        // ambient-only (unlit) surfaces rather than a washed-out gray overlay.
        glBlendFunc(GL_ZERO, GL_SRC_COLOR);

        glUseProgram(shadow_overlay_program);
        if (shadow_overlay_opacity_uniform >= 0) {
            glUniform1f(shadow_overlay_opacity_uniform, opacity);
        }
        glBindVertexArray(shadow_overlay_vao);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        glBindVertexArray(0);
        glUseProgram(0);
        glDisable(GL_BLEND);
        glDisable(GL_STENCIL_TEST);
        glStencilMask(0xFF);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_TRUE);
    };

    const auto draw_planar_batch = [&](float opacity, float opacity_scale) {
        if (shadow_planar_vertices.empty()) { return; }

        glBindBuffer(GL_ARRAY_BUFFER, shadow_volume_vbo);
        glBufferData(GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(shadow_planar_vertices.size() * sizeof(Vec3)),
            shadow_planar_vertices.data(), GL_STREAM_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);

        glDisable(GL_STENCIL_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        // Multiplicative darkening so shadowed pixels reach the same deep tone as
        // ambient-only (unlit) surfaces rather than a washed-out gray overlay.
        glBlendFunc(GL_ZERO, GL_SRC_COLOR);

        glUseProgram(shadow_volume_program);
        if (shadow_volume_vp_uniform >= 0) {
            glUniformMatrix4fv(shadow_volume_vp_uniform, 1, GL_FALSE,
                reinterpret_cast<const float*>(&ctx.view_proj));
        }
        if (shadow_volume_opacity_uniform >= 0) {
            glUniform1f(shadow_volume_opacity_uniform, std::min(opacity * opacity_scale, 0.85f));
        }
        glBindVertexArray(shadow_volume_vao);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(shadow_planar_vertices.size()));

        glBindVertexArray(0);
        glUseProgram(0);
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
    };

    const bool planar_only = planar_only_;

    for (std::size_t li = 0; li < shadow_lights.size(); ++li) {
        const ShadowLight& light = shadow_lights[li];
        shadow_volume_vertices.clear();
        shadow_planar_vertices.clear();
        if (!planar_only) {
            shadow_volume_vertices.reserve(std::min<std::uint32_t>(max_vertices, 65536u));
        }
        shadow_planar_vertices.reserve(256u);
        bool overflow = false;
        std::uint32_t caster_count = 0;

        const auto extrude_vertex = [&](Vec3 p) {
            if (light.directional) {
                return p + light.direction * light.extrusion_distance;
            }
            Vec3 away = p - light.position;
            if (away.length_squared() <= 1e-8f) {
                away = light.cone_limited ? light.direction : Vec3{0.0f, -1.0f, 0.0f};
            }
            return p + normalize(away) * light.extrusion_distance;
        };

        auto add_tri = [&](Vec3 a, Vec3 b, Vec3 c) {
            if (shadow_volume_vertices.size() + 3u > max_vertices) {
                overflow = true;
                return;
            }
            shadow_volume_vertices.push_back(a);
            shadow_volume_vertices.push_back(b);
            shadow_volume_vertices.push_back(c);
        };
        auto add_side = [&](Vec3 a, Vec3 b) {
            const Vec3 ae = extrude_vertex(a);
            const Vec3 be = extrude_vertex(b);
            add_tri(a, b, be);
            add_tri(a, be, ae);
        };

        for (std::size_t ci = 0; ci < ctx.casters.size(); ++ci) {
            if (caster_light[ci] != static_cast<int>(li)) { continue; }
            const PendingDraw& pd = ctx.casters[ci];
            const MeshRecord* mesh_record = ctx.mesh_lookup(pd.mesh);
            if (mesh_record == nullptr || mesh_record->shadow_source.positions.empty()
                    || mesh_record->shadow_source.faces.empty()) {
                continue;
            }
            ++caster_count;

            const auto& src = mesh_record->shadow_source;
            const auto& joint_palette = draw_joint_palette(pd);
            const bool skinned = !joint_palette.empty();
            if (skinned && (!src.has_skin || src.joints.size() != src.positions.size()
                    || src.weights.size() != src.positions.size())) {
                continue;
            }

            // Planar mode only needs the caster's footprint, so transform just the
            // precomputed extreme (hull) vertices - a handful instead of the whole
            // mesh - and skip all silhouette/volume work entirely.
            if (planar_only && !src.hull_indices.empty()) {
                shadow_hull_positions.resize(src.hull_indices.size());
                for (std::size_t i = 0; i < src.hull_indices.size(); ++i) {
                    const std::uint32_t vi = src.hull_indices[i];
                    const Vec3 local_pos = skinned
                        ? skin_shadow_position(src.positions[vi], src.joints[vi], src.weights[vi], joint_palette)
                        : src.positions[vi];
                    shadow_hull_positions[i] = transform_point(pd.transform, local_pos);
                }
                append_planar_shadow(light, shadow_hull_positions);
                continue;
            }

            shadow_world_positions.resize(src.positions.size());
            for (std::size_t i = 0; i < src.positions.size(); ++i) {
                const Vec3 local_pos = skinned
                    ? skin_shadow_position(src.positions[i], src.joints[i], src.weights[i], joint_palette)
                    : src.positions[i];
                shadow_world_positions[i] = transform_point(pd.transform, local_pos);
            }
            append_planar_shadow(light, shadow_world_positions);

            // Planar projection needs only the flattened hull above; skip the
            // expensive silhouette extraction and volume extrusion entirely.
            if (planar_only) { continue; }

            shadow_face_facing.assign(src.faces.size(), 0u);
            for (std::size_t i = 0; i < src.faces.size(); ++i) {
                const auto& face = src.faces[i];
                const std::uint32_t ia = face.a;
                const std::uint32_t ib = face.b;
                const std::uint32_t ic = face.c;
                if (ia >= shadow_world_positions.size() || ib >= shadow_world_positions.size()
                        || ic >= shadow_world_positions.size()) {
                    continue;
                }

                const Vec3 a = shadow_world_positions[ia];
                const Vec3 b = shadow_world_positions[ib];
                const Vec3 c = shadow_world_positions[ic];
                const Vec3 n = cross(b - a, c - a);
                if (n.length_squared() <= 1e-10f) { continue; }

                const Vec3 to_light = light.directional
                    ? -light.direction
                    : light.position - ((a + b + c) / 3.0f);
                if (!light.directional && to_light.length_squared() <= 1e-8f) { continue; }

                const bool facing = dot(n, to_light) > 0.0f;
                shadow_face_facing[i] = facing ? 1u : 0u;
                if (!facing) { continue; }

                add_tri(a, b, c);
                add_tri(extrude_vertex(a), extrude_vertex(c), extrude_vertex(b));
                if (overflow) { break; }
            }
            if (overflow) { break; }

            for (const auto& edge : src.edges) {
                if (edge.face_count == 0u || edge.first.face >= shadow_face_facing.size()) { continue; }

                const bool first_facing = shadow_face_facing[edge.first.face] != 0u;
                bool second_facing = false;
                if (edge.face_count > 1u && edge.second.face < shadow_face_facing.size()) {
                    second_facing = shadow_face_facing[edge.second.face] != 0u;
                }

                const MeshRecord::ShadowSource::EdgeFace* side_edge = nullptr;
                if (edge.face_count == 1u) {
                    side_edge = first_facing ? &edge.first : nullptr;
                } else if (first_facing != second_facing) {
                    side_edge = first_facing ? &edge.first : &edge.second;
                }
                if (side_edge == nullptr) { continue; }
                if (side_edge->a >= shadow_world_positions.size()
                        || side_edge->b >= shadow_world_positions.size()) {
                    continue;
                }
                add_side(shadow_world_positions[side_edge->a], shadow_world_positions[side_edge->b]);
                if (overflow) { break; }
            }
            if (overflow) { break; }
        }

        ctx.counters.shadow_casters += caster_count;
        ctx.counters.shadow_volume_vertices += static_cast<std::uint32_t>(
            std::min<std::size_t>(shadow_volume_vertices.size(),
                                  std::numeric_limits<std::uint32_t>::max()));
        ctx.counters.shadow_planar_vertices += static_cast<std::uint32_t>(
            std::min<std::size_t>(shadow_planar_vertices.size(),
                                  std::numeric_limits<std::uint32_t>::max()));
        if (overflow) { ++ctx.counters.shadow_volume_overflows; }
        if (caster_count > 0u) { ++ctx.counters.shadow_lights; }
        if (!shadow_volume_vertices.empty()
                || (planar_only && !shadow_planar_vertices.empty())) {
            ++ctx.counters.shadow_batches;
        }
        if (planar_only) {
            // Planar shadows are the only contribution, so draw them at full
            // opacity rather than the reduced blend used to layer under volumes.
            draw_planar_batch(light.opacity, 1.0f);
        } else {
            draw_shadow_batch(light.opacity);
            draw_planar_batch(light.opacity, 0.62f);
        }
    }
}


void ShadowMapTechnique::prepare(const ShadowContext& ctx) {
    binding_ = ShadowMapPass::Binding{};
    const ShadowVolumeSettings& s = ctx.settings;
    if (ctx.render_mode != 3 || !s.enabled
            || s.method != ShadowMethod::ShadowMap || ctx.casters.empty()) {
        return;
    }

    const int dim = ctx.quality.shadow_map_size > 0 ? ctx.quality.shadow_map_size : 1024;
    const int max_maps = std::clamp(static_cast<int>(s.max_shadowed_spot_lights), 1, kMaxShadowMaps);
    const float default_far = std::max(s.extrusion_distance, 20.0f);

    binding_ = pass_.render(dim, max_maps, default_far,
        ctx.directional, ctx.spots, ctx.casters, ctx.mesh_lookup);

    ctx.counters.shadow_lights = static_cast<std::uint32_t>(binding_.count);
    ctx.counters.shadow_casters = static_cast<std::uint32_t>(ctx.casters.size());
    ctx.counters.shadow_batches = static_cast<std::uint32_t>(binding_.count);
}

void ShadowMapTechnique::bind(GLuint program) const {
    if (!binding_.active()) { return; }
    constexpr int sm_unit = 7;   // high unit avoids clashing with material slots
    glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + sm_unit));
    glBindTexture(GL_TEXTURE_2D_ARRAY, binding_.atlas_texture);
    int sl = glGetUniformLocation(program, "u_shadow_atlas");
    if (sl >= 0) { glUniform1i(sl, sm_unit); }
    sl = glGetUniformLocation(program, "u_shadow_vp");
    if (sl >= 0) {
        glUniformMatrix4fv(sl, kMaxShadowMaps, GL_FALSE,
            reinterpret_cast<const float*>(binding_.view_proj.data()));
    }
    sl = glGetUniformLocation(program, "u_dir_shadow_layer");
    if (sl >= 0) { glUniform1i(sl, binding_.dir_layer); }
    sl = glGetUniformLocation(program, "u_spot_shadow_layer");
    if (sl >= 0) {
        glUniform1iv(sl, static_cast<GLsizei>(kMaxSpotLights), binding_.spot_layer.data());
    }
    glActiveTexture(GL_TEXTURE0);
}

void RenderSystem::Impl::ensure_shadow_technique() noexcept {
    const ShadowMethod method = shadow_volume_settings.method;
    if (shadow_technique_ && shadow_technique_method_ == method) { return; }
    if (shadow_technique_) { shadow_technique_->release(); }
    shadow_technique_ = ShadowTechniqueFactory::create(method);
    shadow_technique_method_ = method;
}

void RenderSystem::Impl::delete_mesh_gl(MeshRecord& mr) noexcept {
    if (mr.ibo) { glDeleteBuffers(1, &mr.ibo); mr.ibo = 0; }
    if (mr.vbo) { glDeleteBuffers(1, &mr.vbo); mr.vbo = 0; }
    if (mr.vao) { glDeleteVertexArrays(1, &mr.vao); mr.vao = 0; }
}

void RenderSystem::Impl::gl_compile_package(PackageRecord& pkg) noexcept {
    pkg.gl_programs.assign(static_cast<std::size_t>(pkg.variant_count), 0u);
    const std::string vert_name = pkg.decl.name + ".vert";
    const std::string frag_name = pkg.decl.name + ".frag";
    if (!preprocessor.has_source(vert_name) || !preprocessor.has_source(frag_name)) {
        return;  // custom package without registered named sources
    }
    for (int key = 0; key < pkg.variant_count; ++key) {
        // Build define list from variant key
        std::vector<std::pair<std::string, std::string>> defines;
        defines.reserve(pkg.decl.variant_dimensions.size());
        int radix = 1;
        for (const auto& dim : pkg.decl.variant_dimensions) {
            const int n       = static_cast<int>(dim.options.size());
            const int opt_idx = (key / radix) % n;
            // Only define when option is non-zero; #ifdef guards check presence, not value.
            const std::string& opt_val = dim.options[static_cast<std::size_t>(opt_idx)];
            if (opt_val != "0") { defines.emplace_back(dim.name, opt_val); }
            radix *= n;
        }
        // Preprocess. On web the GL context is WebGL2/GLES3, so shaders must be
        // emitted as "#version 300 es" (with the ES precision prologue), not
        // desktop "#version 330 core".
#if defined(MGL3D_PLATFORM_WEB)
        constexpr bool k_web_shaders = true;
#else
        constexpr bool k_web_shaders = false;
#endif
        auto vr = preprocessor.process(vert_name, ShaderStage::Vertex,   defines, k_web_shaders);
        auto fr = preprocessor.process(frag_name, ShaderStage::Fragment, defines, k_web_shaders);
        if (!vr.ok || !fr.ok) { continue; }
        // Compile stages
        unsigned int vert = compile_gl_shader(GL_VERTEX_SHADER,   vr.source.c_str());
        unsigned int frag = compile_gl_shader(GL_FRAGMENT_SHADER, fr.source.c_str());
        if (vert == 0 || frag == 0) {
            if (vert) { glDeleteShader(vert); }
            if (frag) { glDeleteShader(frag); }
            continue;
        }
        // Link
        unsigned int prog = glCreateProgram();
        if (prog == 0) {
            glDeleteShader(vert);
            glDeleteShader(frag);
            fprintf(stderr, "[mgl3d] glCreateProgram returned 0 (WebGL context lost?)\n");
            continue;
        }
        glAttachShader(prog, vert);
        glAttachShader(prog, frag);
        glLinkProgram(prog);
        glDeleteShader(vert);
        glDeleteShader(frag);
        int ok = GL_FALSE;
        glGetProgramiv(prog, GL_LINK_STATUS, &ok);
        if (ok != GL_TRUE) { glDeleteProgram(prog); continue; }
        pkg.gl_programs[static_cast<std::size_t>(key)] = prog;
    }
}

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
    MeshRecord record;
    record.info = info;
    record.shadow_source = build_shadow_source(desc);

    // Upload GPU resources when a GL context is available.
    if (impl_->gl_ready_ && !desc.vertex_data.empty()) {
        glGenVertexArrays(1, &record.vao);
        glBindVertexArray(record.vao);

        glGenBuffers(1, &record.vbo);
        glBindBuffer(GL_ARRAY_BUFFER, record.vbo);
        glBufferData(GL_ARRAY_BUFFER,
            static_cast<GLsizeiptr>(desc.vertex_data.size() * sizeof(float)),
            desc.vertex_data.data(), GL_STATIC_DRAW);

        // Set up interleaved vertex attributes using the declared layout.
        const GLsizei stride_bytes =
            static_cast<GLsizei>(desc.layout.stride_floats * sizeof(float));
        std::uint32_t byte_offset = 0;
        for (const auto& attr : desc.layout.attributes) {
            const int comps = semantic_components(attr.semantic);
            if (comps > 0) {
                const auto loc = static_cast<GLuint>(attr.location);
                glEnableVertexAttribArray(loc);
                glVertexAttribPointer(loc, comps, GL_FLOAT, GL_FALSE,
                    stride_bytes,
                    reinterpret_cast<const void*>(
                        static_cast<std::uintptr_t>(byte_offset)));
            }
            byte_offset += static_cast<std::uint32_t>(
                std::max(comps, 0)) * static_cast<std::uint32_t>(sizeof(float));
        }

        // Upload index buffer.
        if (!desc.indices.empty()) {
            glGenBuffers(1, &record.ibo);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, record.ibo);
            if (info.index_type == MeshIndexType::U16) {
                std::vector<std::uint16_t> idx16(desc.indices.size());
                for (std::size_t i = 0; i < desc.indices.size(); ++i) {
                    idx16[i] = static_cast<std::uint16_t>(desc.indices[i]);
                }
                glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                    static_cast<GLsizeiptr>(idx16.size() * sizeof(std::uint16_t)),
                    idx16.data(), GL_STATIC_DRAW);
            } else {
                glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                    static_cast<GLsizeiptr>(desc.indices.size() * sizeof(std::uint32_t)),
                    desc.indices.data(), GL_STATIC_DRAW);
            }
        }

        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    impl_->meshes[out_handle.index] = record;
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
    TextureRecord tr;
    tr.bytes = bytes;
    tr.width = desc.width;
    tr.height = desc.height;
    tr.format = desc.format;
    tr.generate_mips = desc.generate_mips;
    tr.srgb = desc.srgb;
    if (impl_->gl_ready_ && !desc.pixels.empty()) {
        tr.gl_id = gl_upload_texture(desc);
    }
    impl_->textures[out_handle.index] = tr;
    impl_->texture_bytes += bytes;
    return Status::success();
}

Status RenderSystem::update_texture(TextureHandle texture, std::span<const std::uint8_t> pixels) {
    if (!texture.is_valid() || !impl_->texture_pool.is_valid(texture) || texture.index >= impl_->textures.size()) {
        return Status::failure(StatusCode::invalid_argument, "Invalid texture handle");
    }
    TextureRecord& tr = impl_->textures[texture.index];
    if (!cpu_uploadable(tr.format)) {
        return Status::failure(StatusCode::invalid_argument, "Texture format has no CPU pixel upload");
    }
    const std::uint64_t expected =
        static_cast<std::uint64_t>(tr.width) * static_cast<std::uint64_t>(tr.height) * format_bpp(tr.format);
    if (pixels.size() != expected) {
        return Status::failure(StatusCode::invalid_argument,
                               "Pixel data does not match the texture's size and format");
    }
    if (!impl_->gl_ready_) {
        return Status::success();  // headless: validation only, as create_texture
    }
    if (tr.gl_id == 0) {  // created without pixels: the first update creates the GPU texture
        TextureDesc desc;
        desc.width = tr.width;
        desc.height = tr.height;
        desc.format = tr.format;
        desc.generate_mips = tr.generate_mips;
        desc.srgb = tr.srgb;
        desc.pixels.assign(pixels.begin(), pixels.end());
        tr.gl_id = gl_upload_texture(desc);
        return tr.gl_id != 0 ? Status::success()
                             : Status::failure(StatusCode::runtime_failure, "Texture upload failed");
    }
    GLenum internal_format = 0;
    GLenum base_format = 0;
    (void)gl_texture_formats(tr.format, tr.srgb, internal_format, base_format);
    glBindTexture(GL_TEXTURE_2D, tr.gl_id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, tr.width, tr.height, base_format, GL_UNSIGNED_BYTE, pixels.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (tr.generate_mips) {
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    return Status::success();
}

std::uint64_t RenderSystem::native_texture_handle(TextureHandle texture) const noexcept {
    if (!texture.is_valid() || !impl_->texture_pool.is_valid(texture) || texture.index >= impl_->textures.size()) {
        return 0;
    }
    return impl_->textures[texture.index].gl_id;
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
    impl_->last_view_proj   = view_proj;
    impl_->last_view_matrix = view.view;
    impl_->last_proj_matrix = view.projection;

    // Extract camera world position from the view matrix (inverse of rotation * translation).
    // For column-major V: cam_pos.i = -sum_j( V.columns[j][i] * V.columns[3][j] )
    {
        const Mat4& V = view.view;
        const float tx = V.columns[3].x, ty = V.columns[3].y, tz = V.columns[3].z;
        impl_->camera_pos = Vec3{
            -(V.columns[0].x * tx + V.columns[1].x * ty + V.columns[2].x * tz),
            -(V.columns[0].y * tx + V.columns[1].y * ty + V.columns[2].y * tz),
            -(V.columns[0].z * tx + V.columns[1].z * ty + V.columns[2].z * tz),
        };
    }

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

    impl_->shadow_casters.clear();

    for (std::uint32_t i = 0; i < submissions.size(); ++i) {
        RenderSubmission& s = submissions[i];
        ++impl_->counters.submitted;

        if (!s.visible || (s.layer_mask & view.layer_mask) == 0) {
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

        // Collect shadow casters BEFORE frustum culling: a shadow depends on the
        // caster and its light, never on whether the camera happens to see the
        // caster. Range/cone culling in the shadow pass keeps this bounded.
        if (impl_->gl_ready_ && s.casts_shadow && queue != RenderQueueId::Transparent) {
            const MeshHandle mh{s.mesh.index,
                impl_->mesh_pool.current_generation(s.mesh.index)};
            const MeshRecord* mr = impl_->mesh(mh);
            if (mr != nullptr && !mr->shadow_source.positions.empty()
                    && !mr->shadow_source.faces.empty()) {
                PendingDraw pd;
                pd.transform         = s.transform;
                pd.joint_palette_ref = s.joint_palette_ref;
                if (!pd.joint_palette_ref) { pd.joint_palette = s.joint_palette; }
                pd.mesh              = mh;
                pd.queue             = queue;
                pd.world_bounds      = s.world_bounds;
                pd.casts_shadow      = true;
                impl_->shadow_casters.push_back(std::move(pd));
            }
        }

        if (s.world_bounds.is_valid() && !frustum_intersects_aabb(frustum, s.world_bounds)) {
            ++impl_->counters.culled;
            continue;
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

    // Populate pending_draws for GL dispatch in draw_pending().
    impl_->pending_draws.clear();
    if (impl_->gl_ready_) {
        for (const Item& it : items) {
            const MeshRecord* mr = impl_->mesh(
                MeshHandle{it.mesh, impl_->mesh_pool.current_generation(it.mesh)});
            if (mr == nullptr || mr->vao == 0) { continue; }
            PendingDraw pd;
            pd.vao               = mr->vao;
            pd.count             = mr->info.index_count > 0
                                 ? mr->info.index_count : mr->info.vertex_count;
            pd.index_type        = mr->info.index_type;
            pd.transform         = submissions[it.index].transform;
            pd.material_instance = submissions[it.index].material;
            pd.joint_palette_ref = submissions[it.index].joint_palette_ref;
            if (!pd.joint_palette_ref) {
                pd.joint_palette = submissions[it.index].joint_palette;
            }
            pd.mesh              = MeshHandle{it.mesh, impl_->mesh_pool.current_generation(it.mesh)};
            pd.queue             = it.queue;
            pd.world_bounds      = submissions[it.index].world_bounds;
            pd.casts_shadow      = submissions[it.index].casts_shadow;
            impl_->pending_draws.push_back(std::move(pd));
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
void RenderSystem::set_spot_light(const SpotLight& light) noexcept {
    impl_->spot_lights.assign(1, light);
}
void RenderSystem::set_spot_lights(const std::vector<SpotLight>& lights) noexcept {
    impl_->spot_lights = lights;
    if (impl_->spot_lights.size() > kMaxSpotLights) {
        impl_->spot_lights.resize(kMaxSpotLights);
    }
}
DirectionalLight RenderSystem::directional_light() const noexcept {
    return impl_->directional_light;
}
AmbientLight RenderSystem::ambient_light() const noexcept {
    return impl_->ambient_light;
}
std::uint32_t RenderSystem::spot_light_count() const noexcept {
    return static_cast<std::uint32_t>(impl_->spot_lights.size());
}
void RenderSystem::set_time(float seconds) noexcept {
    impl_->time_seconds = seconds;
}
void RenderSystem::set_spot_flicker(float strength) noexcept {
    impl_->spot_flicker = strength;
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
// Stencil shadow volumes
// ============================================================

void RenderSystem::set_shadow_volume_settings(const ShadowVolumeSettings& settings) noexcept {
    impl_->shadow_volume_settings = settings;
    impl_->shadow_volume_settings.opacity =
        std::clamp(impl_->shadow_volume_settings.opacity, 0.0f, 1.0f);
    impl_->shadow_volume_settings.extrusion_distance =
        std::max(1.0f, impl_->shadow_volume_settings.extrusion_distance);
    impl_->shadow_volume_settings.max_volume_vertices =
        std::max<std::uint32_t>(3u, impl_->shadow_volume_settings.max_volume_vertices);
    impl_->shadow_volume_settings.max_shadowed_spot_lights =
        std::min<std::uint32_t>(impl_->shadow_volume_settings.max_shadowed_spot_lights, kMaxSpotLights);
}

ShadowVolumeSettings RenderSystem::shadow_volume_settings() const noexcept {
    return impl_->shadow_volume_settings;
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

    // Engine constants the GLSL must agree with, defined once in C++ and injected
    // into every shader so there is a single authoritative value.
    impl_->preprocessor.set_global_define("MGL3D_MAX_SHADOWS", std::to_string(kMaxShadowMaps));
    impl_->preprocessor.set_global_define("MGL3D_MAX_SPOTS", std::to_string(kMaxSpotLights));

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
            {VertexSemantic::Joints0,  5},
            {VertexSemantic::Weights0, 6},
        };
        d.pipeline.alpha_mode = AlphaMode::Opaque;
        // Variant dimensions: names must match #ifdef guards in the shader.
        d.variant_dimensions = {
            {"WITH_BASE_COLOR_TEX",        {"0", "1"}},
            {"WITH_NORMAL_TEX",            {"0", "1"}},
            {"WITH_METALLIC_ROUGHNESS_TEX",{"0", "1"}},
            {"WITH_SHADOW",                {"0", "1"}},
            {"WITH_OCCLUSION_TEX",         {"0", "1"}},
            {"WITH_EMISSIVE_TEX",          {"0", "1"}},
            {"WITH_SKIN",                  {"0", "1"}},
        };
        // Texture slots: name matches sampler uniform, unit matches layout.
        d.texture_slots = {
            {"u_base_color_tex",         0, true,  false},
            {"u_metallic_roughness_tex", 1, false, false},
            {"u_normal_tex",             2, false, false},
            {"u_occlusion_tex",          3, false, false},
            {"u_emissive_tex",           4, true,  false},
        };
        // Material parameters with glTF defaults.
        d.parameters = {
            {"u_base_color_factor",  ShaderParamType::Color,  1, false, ShaderParamValue::make_color(Color::white())},
            {"u_metallic_factor",    ShaderParamType::Scalar, 1, false, ShaderParamValue::make_scalar(1.0f)},
            {"u_roughness_factor",   ShaderParamType::Scalar, 1, false, ShaderParamValue::make_scalar(1.0f)},
            {"u_emissive_factor",    ShaderParamType::Vec3,   1, false, ShaderParamValue::make_vec3(Vec3{0.0f, 0.0f, 0.0f})},
            {"u_emissive_strength",  ShaderParamType::Scalar, 1, false, ShaderParamValue::make_scalar(1.0f)},
            {"u_normal_scale",       ShaderParamType::Scalar, 1, false, ShaderParamValue::make_scalar(1.0f)},
            {"u_occlusion_strength", ShaderParamType::Scalar, 1, false, ShaderParamValue::make_scalar(1.0f)},
            {"u_alpha_cutoff",       ShaderParamType::Scalar, 1, false, ShaderParamValue::make_scalar(0.5f)},
            {"u_alpha_mode",         ShaderParamType::Int,    1, false, ShaderParamValue::make_int(0)},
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
            {"WITH_BASE_COLOR_TEX", {"0", "1"}},
            {"WITH_EMISSIVE_TEX",   {"0", "1"}},
        };
        d.texture_slots = {
            {"u_base_color_tex", 0, true,  false},
            {"u_emissive_tex",   4, true,  false},
        };
        d.parameters = {
            {"u_base_color_factor", ShaderParamType::Color,  1, false, ShaderParamValue::make_color(Color::white())},
            {"u_emissive_factor",   ShaderParamType::Vec3,   1, false, ShaderParamValue::make_vec3(Vec3{0.0f, 0.0f, 0.0f})},
            {"u_emissive_strength", ShaderParamType::Scalar, 1, false, ShaderParamValue::make_scalar(1.0f)},
            {"u_alpha_cutoff",      ShaderParamType::Scalar, 1, false, ShaderParamValue::make_scalar(0.5f)},
            {"u_alpha_mode",        ShaderParamType::Int,    1, false, ShaderParamValue::make_int(0)},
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
        PackageRecord& rec = impl_->packages[i];
        if (rec.decl.name.empty()) { continue; }  // skip uninitialised slots
        ProgramCompileResult result;

        // Preprocess vertex stage (validation pass — always runs)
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

        // Compile all variant GL programs when a context is available.
        if (impl_->gl_ready_ && result.succeeded) {
            impl_->gl_compile_package(rec);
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

Status RenderSystem::read_back_buffer(int width, int height, std::vector<std::uint8_t>& out_rgba) {
    if (width <= 0 || height <= 0) {
        return Status::failure(StatusCode::invalid_argument, "read_back_buffer: empty framebuffer size");
    }
    const auto row_bytes = static_cast<std::size_t>(width) * 4u;
    out_rgba.resize(row_bytes * static_cast<std::size_t>(height));

    GLint prev_read_fbo = 0;
    GLint prev_pack_alignment = 4;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prev_read_fbo);
    glGetIntegerv(GL_PACK_ALIGNMENT, &prev_pack_alignment);
    while (glGetError() != GL_NO_ERROR) {}  // report only this read's errors

    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
#if !defined(MGL3D_PLATFORM_WEB)
    glReadBuffer(GL_BACK);
#endif
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, out_rgba.data());
    const GLenum error = glGetError();
    glPixelStorei(GL_PACK_ALIGNMENT, prev_pack_alignment);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(prev_read_fbo));
    if (error != GL_NO_ERROR) {
        return Status::failure(StatusCode::runtime_failure,
                               "read_back_buffer: glReadPixels failed (GL error " + std::to_string(error) + ")");
    }

    // OpenGL rows start at the bottom; images start at the top.
    std::vector<std::uint8_t> row(row_bytes);
    for (int y = 0; y < height / 2; ++y) {
        std::uint8_t* top = out_rgba.data() + static_cast<std::size_t>(y) * row_bytes;
        std::uint8_t* bottom = out_rgba.data() + static_cast<std::size_t>(height - 1 - y) * row_bytes;
        std::memcpy(row.data(), top, row_bytes);
        std::memcpy(top, bottom, row_bytes);
        std::memcpy(bottom, row.data(), row_bytes);
    }
    return Status::success();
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

// ============================================================
// GPU dispatch
// ============================================================

ShaderPackageHandle RenderSystem::find_package_by_name(std::string_view name) const noexcept {
    for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(impl_->packages.size()); ++i) {
        const ShaderPackageHandle h{i, impl_->package_pool.current_generation(i)};
        if (!impl_->package_pool.is_valid(h)) { continue; }
        if (impl_->packages[i].decl.name == name) { return h; }
    }
    return {};
}

void RenderSystem::set_render_mode(int mode) noexcept {
    impl_->render_mode_ = mode;
}
int RenderSystem::get_render_mode() const noexcept {
    return impl_->render_mode_;
}

void RenderSystem::notify_gl_context_ready() noexcept {
    impl_->gl_ready_ = true;
}

bool RenderSystem::has_pending_draws() const noexcept {
    return !impl_->pending_draws.empty();
}

void RenderSystem::draw_pending(const Mat4& view_proj) noexcept {
    if (!impl_->gl_ready_) { return; }
    if (impl_->pending_draws.empty() && impl_->particle_batches_buf.empty()
            && impl_->n_debug_lines == 0) { return; }

    // Select the active shadow strategy and give it the frame's inputs. Its
    // prepare() runs before the main geometry (a forward technique renders its
    // depth maps here, restoring GL state); render() runs after (overlay
    // techniques draw there). One polymorphic path serves all three methods.
    impl_->ensure_shadow_technique();
    const ShadowContext shadow_ctx{
        impl_->shadow_volume_settings,
        impl_->active,
        impl_->render_mode_,
        view_proj,
        impl_->directional_light,
        impl_->spot_lights,
        impl_->shadow_casters,
        [this](const MeshHandle& h) { return impl_->mesh(h); },
        impl_->counters,
    };
    impl_->shadow_technique_->prepare(shadow_ctx);

    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glStencilMask(0xFF);
    glDisable(GL_STENCIL_TEST);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);

    const int render_mode = impl_->render_mode_;
#if !defined(MGL3D_PLATFORM_WEB)
    // glPolygonMode has no GLES3/WebGL2 equivalent; wireframe is desktop-only.
    if (render_mode == 0) { glPolygonMode(GL_FRONT_AND_BACK, GL_LINE); }
#endif

    unsigned int active_prog = 0;
    const auto bind_prog = [&](unsigned int prog) {
        if (prog != active_prog) { glUseProgram(prog); active_prog = prog; }
    };

    for (const PendingDraw& pd : impl_->pending_draws) {
        const Mat4 mvp = view_proj * pd.transform;
        const auto& joint_palette = draw_joint_palette(pd);
        unsigned int program = 0;

        const InstanceRecord* inst = nullptr;
        const MaterialRecord* mat  = nullptr;
        const PackageRecord*  pkg  = nullptr;

        // Resolve material/package for this draw.
        inst = impl_->instance(pd.material_instance);
        if (inst) {
            mat = impl_->material(inst->base);
            if (mat) { pkg = impl_->package(mat->package); }
        }
        if (pkg && !pkg->gl_programs.empty()) {
            // Compute variant key.
            // Wireframe/solid: skin-only key (no textures — avoids bind-pose/animated-pose mismatch).
            // Textured/PBR:   full key including texture availability.
            int key = 0, radix = 1;
            for (const auto& dim : pkg->decl.variant_dimensions) {
                int opt_idx = 0;
                if (dim.name == "WITH_SKIN") {
                    opt_idx = joint_palette.empty() ? 0 : 1;
                } else if (dim.name == "WITH_SHADOW") {
                    // Shadow-mapped variant only when a depth map was produced.
                    opt_idx = (render_mode == 3
                        && impl_->shadow_technique_->forward_active()) ? 1 : 0;
                } else if (render_mode >= 2) {
                    const std::string slot = dim_to_slot_name(dim.name);
                    if (!slot.empty()) {
                        TextureHandle th;
                        if (inst) {
                            const auto it = inst->textures.find(slot);
                            if (it != inst->textures.end()) { th = it->second; }
                        }
                        if (!th.is_valid() && mat) {
                            const auto it = mat->textures.find(slot);
                            if (it != mat->textures.end()) { th = it->second; }
                        }
                        if (th.is_valid() && impl_->texture_pool.is_valid(th)
                                && impl_->textures[th.index].gl_id != 0) {
                            opt_idx = 1;
                        }
                    }
                }
                key += opt_idx * radix;
                radix *= static_cast<int>(dim.options.size());
            }
            if (key < static_cast<int>(pkg->gl_programs.size())) {
                program = pkg->gl_programs[static_cast<std::size_t>(key)];
            }
        }

        if (program == 0) {
            // Last-resort fallback: simple geo shader (no material system needed).
            if (render_mode < 2) {
                fprintf(stderr, "[mgl3d] wireframe/solid fallback to geo: pkg=%p gl[0]=%u\n",
                    (void*)pkg,
                    (pkg && !pkg->gl_programs.empty()) ? pkg->gl_programs[0] : 0u);
            }
            if (impl_->geo_program_ == 0) { impl_->init_geo_shader(); }
            if (impl_->geo_program_ == 0) { continue; }
            bind_prog(impl_->geo_program_);
            glUniformMatrix4fv(impl_->geo_mvp_uniform_, 1, GL_FALSE,
                reinterpret_cast<const float*>(&mvp));
        } else {
            bind_prog(program);

            // ---- Engine-managed uniforms ----
            int loc;
            loc = glGetUniformLocation(program, "u_mvp");
            if (loc >= 0) { glUniformMatrix4fv(loc, 1, GL_FALSE, reinterpret_cast<const float*>(&mvp)); }

            loc = glGetUniformLocation(program, "u_model");
            if (loc >= 0) { glUniformMatrix4fv(loc, 1, GL_FALSE, reinterpret_cast<const float*>(&pd.transform)); }

            // Upper-left 3×3 as normal matrix (sufficient for uniform-scale transforms).
            const float nm[9] = {
                pd.transform.columns[0].x, pd.transform.columns[0].y, pd.transform.columns[0].z,
                pd.transform.columns[1].x, pd.transform.columns[1].y, pd.transform.columns[1].z,
                pd.transform.columns[2].x, pd.transform.columns[2].y, pd.transform.columns[2].z,
            };
            loc = glGetUniformLocation(program, "u_normal_mat");
            if (loc >= 0) { glUniformMatrix3fv(loc, 1, GL_FALSE, nm); }

            const Vec3& cp = impl_->camera_pos;
            loc = glGetUniformLocation(program, "u_camera_pos");
            if (loc >= 0) { glUniform3f(loc, cp.x, cp.y, cp.z); }

            if (render_mode < 2) {
                // Wireframe / Solid: force flat grey non-textured appearance.
                // Variant key 0 has no texture or skin code paths active.
                static constexpr float k_light_dir[3] = {0.4767f, 0.7947f, 0.3974f}; // normalized(0.6,1,0.5)
                loc = glGetUniformLocation(program, "u_light_dir");
                if (loc >= 0) { glUniform3f(loc, k_light_dir[0], k_light_dir[1], k_light_dir[2]); }
                loc = glGetUniformLocation(program, "u_light_color");
                if (loc >= 0) { glUniform3f(loc, 1.0f, 1.0f, 1.0f); }
                // Wireframe: no directional light (flat colour easier to read).
                // Solid: gentle directional light for Lambertian depth cues.
                loc = glGetUniformLocation(program, "u_light_intensity");
                if (loc >= 0) { glUniform1f(loc, render_mode == 0 ? 0.0f : 0.9f); }
                loc = glGetUniformLocation(program, "u_ambient_color");
                if (loc >= 0) { glUniform3f(loc, 1.0f, 1.0f, 1.0f); }
                loc = glGetUniformLocation(program, "u_ambient_intensity");
                if (loc >= 0) { glUniform1f(loc, render_mode == 0 ? 1.0f : 0.3f); }
                // Spot lights disabled in wireframe/solid preview modes.
                loc = glGetUniformLocation(program, "u_spot_count");
                if (loc >= 0) { glUniform1i(loc, 0); }
                // Grey matte material — override any loaded material params.
                loc = glGetUniformLocation(program, "u_base_color_factor");
                if (loc >= 0) { glUniform4f(loc, 0.72f, 0.72f, 0.72f, 1.0f); }
                loc = glGetUniformLocation(program, "u_metallic_factor");
                if (loc >= 0) { glUniform1f(loc, 0.0f); }
                loc = glGetUniformLocation(program, "u_roughness_factor");
                if (loc >= 0) { glUniform1f(loc, 1.0f); }
                loc = glGetUniformLocation(program, "u_emissive_factor");
                if (loc >= 0) { glUniform3f(loc, 0.0f, 0.0f, 0.0f); }
                loc = glGetUniformLocation(program, "u_occlusion_strength");
                if (loc >= 0) { glUniform1f(loc, 0.0f); }
                // No textures; upload joint matrices so skin variant deforms correctly.
                if (!joint_palette.empty()) {
                    upload_joint_palette_texture(impl_->joint_texture_,
                        glGetUniformLocation(program, "u_joint_tex"), joint_palette);
                }
            } else {
                // Lighting — suppressed for "textured" mode (render_mode == 2).
                const DirectionalLight& dl = impl_->directional_light;
                loc = glGetUniformLocation(program, "u_light_dir");
                if (loc >= 0) { glUniform3f(loc, dl.direction.x, dl.direction.y, dl.direction.z); }
                loc = glGetUniformLocation(program, "u_light_color");
                if (loc >= 0) { glUniform3f(loc, dl.color.r, dl.color.g, dl.color.b); }
                loc = glGetUniformLocation(program, "u_light_intensity");
                if (loc >= 0) { glUniform1f(loc, render_mode == 2 ? 0.0f : dl.intensity); }

                const AmbientLight& al = impl_->ambient_light;
                if (render_mode == 2) {
                    // Textured: show base colors unlit with full white ambient.
                    loc = glGetUniformLocation(program, "u_ambient_color");
                    if (loc >= 0) { glUniform3f(loc, 1.0f, 1.0f, 1.0f); }
                    loc = glGetUniformLocation(program, "u_ambient_intensity");
                    if (loc >= 0) { glUniform1f(loc, 1.0f); }
                } else {
                    loc = glGetUniformLocation(program, "u_ambient_color");
                    if (loc >= 0) { glUniform3f(loc, al.color.r, al.color.g, al.color.b); }
                    loc = glGetUniformLocation(program, "u_ambient_intensity");
                    if (loc >= 0) { glUniform1f(loc, al.intensity); }
                }

                // ---- Spot lights (full-PBR path only) ----
                // Suppress in "textured" mode (2); shade only in full PBR (3).
                const std::vector<SpotLight>& spots = impl_->spot_lights;
                int spot_count = (render_mode == 3)
                    ? static_cast<int>(std::min<std::size_t>(spots.size(), kMaxSpotLights))
                    : 0;
                loc = glGetUniformLocation(program, "u_spot_count");
                if (loc >= 0) { glUniform1i(loc, spot_count); }
                if (spot_count > 0) {
                    // Animated torch-flicker inputs.
                    loc = glGetUniformLocation(program, "u_time");
                    if (loc >= 0) { glUniform1f(loc, impl_->time_seconds); }
                    loc = glGetUniformLocation(program, "u_spot_flicker");
                    if (loc >= 0) { glUniform1f(loc, impl_->spot_flicker); }
                    float pos[kMaxSpotLights * 3], dir[kMaxSpotLights * 3],
                          col[kMaxSpotLights * 3];
                    float inten[kMaxSpotLights], rng[kMaxSpotLights],
                          ci[kMaxSpotLights], co[kMaxSpotLights];
                    for (int i = 0; i < spot_count; ++i) {
                        const SpotLight& s = spots[static_cast<std::size_t>(i)];
                        const Vec3 sd = normalize(s.direction);
                        pos[i*3+0] = s.position.x; pos[i*3+1] = s.position.y; pos[i*3+2] = s.position.z;
                        dir[i*3+0] = sd.x;         dir[i*3+1] = sd.y;         dir[i*3+2] = sd.z;
                        col[i*3+0] = s.color.r;    col[i*3+1] = s.color.g;    col[i*3+2] = s.color.b;
                        inten[i] = s.intensity;
                        rng[i]   = s.range;
                        ci[i]    = std::cos(s.inner_cone);
                        co[i]    = std::cos(s.outer_cone);
                    }
                    const auto set3 = [&](const char* n, const float* p) {
                        const int l = glGetUniformLocation(program, n);
                        if (l >= 0) { glUniform3fv(l, spot_count, p); }
                    };
                    const auto set1 = [&](const char* n, const float* p) {
                        const int l = glGetUniformLocation(program, n);
                        if (l >= 0) { glUniform1fv(l, spot_count, p); }
                    };
                    set3("u_spot_pos", pos);
                    set3("u_spot_dir", dir);
                    set3("u_spot_color", col);
                    set1("u_spot_intensity", inten);
                    set1("u_spot_range", rng);
                    set1("u_spot_cos_inner", ci);
                    set1("u_spot_cos_outer", co);
                }

                // ---- Material parameter uniforms ----
                if (mat) {
                    const auto upload_param = [&](const std::string& name, const ShaderParamValue& v) {
                        const int l = glGetUniformLocation(program, name.c_str());
                        if (l < 0) { return; }
                        switch (v.type) {
                            case ShaderParamType::Scalar: glUniform1f(l, v.scalar); break;
                            case ShaderParamType::Int:    glUniform1i(l, v.integer); break;
                            case ShaderParamType::Bool:   glUniform1i(l, v.boolean ? 1 : 0); break;
                            case ShaderParamType::Vec2:   glUniform2f(l, v.vector.x, v.vector.y); break;
                            case ShaderParamType::Vec3:   glUniform3f(l, v.vector.x, v.vector.y, v.vector.z); break;
                            case ShaderParamType::Vec4:   glUniform4f(l, v.vector.x, v.vector.y, v.vector.z, v.vector.w); break;
                            case ShaderParamType::Color:  glUniform4f(l, v.color.r, v.color.g, v.color.b, v.color.a); break;
                            default: break;
                        }
                    };
                    for (const auto& [name, val] : mat->parameters) { upload_param(name, val); }
                    if (inst) {
                        for (const auto& [name, val] : inst->overrides) { upload_param(name, val); }
                    }
                }

                // ---- Texture bindings ----
                if (pkg) {
                    for (const TextureSlotDecl& slot_decl : pkg->decl.texture_slots) {
                        TextureHandle th;
                        if (inst) {
                            const auto it = inst->textures.find(slot_decl.name);
                            if (it != inst->textures.end()) { th = it->second; }
                        }
                        if (!th.is_valid() && mat) {
                            const auto it = mat->textures.find(slot_decl.name);
                            if (it != mat->textures.end()) { th = it->second; }
                        }
                        unsigned int gl_id = 0;
                        if (th.is_valid() && impl_->texture_pool.is_valid(th)) {
                            gl_id = impl_->textures[th.index].gl_id;
                        }
                        glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + slot_decl.unit));
                        glBindTexture(GL_TEXTURE_2D, gl_id);
                        const int sl = glGetUniformLocation(program, slot_decl.name.c_str());
                        if (sl >= 0) { glUniform1i(sl, slot_decl.unit); }
                    }
                }

                // ---- Joint matrices (skinning; bone texture, see helper) ----
                if (!joint_palette.empty()) {
                    upload_joint_palette_texture(impl_->joint_texture_,
                        glGetUniformLocation(program, "u_joint_tex"), joint_palette);
                }

                // Forward shadow techniques (shadow mapping) bind their per-draw
                // uniforms here; overlay techniques leave this a no-op.
                impl_->shadow_technique_->bind(program);
            }
        }

        glBindVertexArray(pd.vao);
        if (pd.index_type == MeshIndexType::U16) {
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(pd.count), GL_UNSIGNED_SHORT, nullptr);
        } else if (pd.index_type == MeshIndexType::U32) {
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(pd.count), GL_UNSIGNED_INT, nullptr);
        } else {
            glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(pd.count));
        }
    }

    // Overlay techniques (stencil / planar) draw their post-geometry pass here;
    // forward techniques (shadow mapping) already applied inside the lit shader
    // and leave this a no-op.
    impl_->shadow_technique_->render(shadow_ctx);

    // ---- Particle instanced billboard draw ----
    if (!impl_->particle_batches_buf.empty()) {
        // Lazy init GL resources on first particle draw
        if (impl_->particle_quad_vao == 0) {
            static constexpr float k_quad_verts[12] = {
                -0.5f, -0.5f,  0.5f, -0.5f,  0.5f,  0.5f,
                -0.5f, -0.5f,  0.5f,  0.5f, -0.5f,  0.5f,
            };
            glGenVertexArrays(1, &impl_->particle_quad_vao);
            glGenBuffers(1,     &impl_->particle_quad_vbo);
            glGenBuffers(1,     &impl_->particle_inst_vbo);

            glBindVertexArray(impl_->particle_quad_vao);

            // Location 0: quad corner (vec2, per-vertex, divisor 0)
            glBindBuffer(GL_ARRAY_BUFFER, impl_->particle_quad_vbo);
            glBufferData(GL_ARRAY_BUFFER, sizeof(k_quad_verts), k_quad_verts, GL_STATIC_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);

            // Locations 1-6: per-instance attributes from ParticleInstance
            // Layout (total 44 bytes): pos(12) size(4) color(16) opacity(4) rotation(4) atlas_frame(4)
            glBindBuffer(GL_ARRAY_BUFFER, impl_->particle_inst_vbo);
            static constexpr GLsizei k_inst_stride = 44;
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, k_inst_stride, reinterpret_cast<const void*>(0));
            glVertexAttribDivisor(1, 1);
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, k_inst_stride, reinterpret_cast<const void*>(12));
            glVertexAttribDivisor(2, 1);
            glEnableVertexAttribArray(3);
            glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, k_inst_stride, reinterpret_cast<const void*>(36));
            glVertexAttribDivisor(3, 1);
            glEnableVertexAttribArray(4);
            glVertexAttribIPointer(4, 1, GL_UNSIGNED_INT, k_inst_stride, reinterpret_cast<const void*>(40));
            glVertexAttribDivisor(4, 1);
            glEnableVertexAttribArray(5);
            glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, k_inst_stride, reinterpret_cast<const void*>(16));
            glVertexAttribDivisor(5, 1);
            glEnableVertexAttribArray(6);
            glVertexAttribPointer(6, 1, GL_FLOAT, GL_FALSE, k_inst_stride, reinterpret_cast<const void*>(32));
            glVertexAttribDivisor(6, 1);

            glBindVertexArray(0);
            glBindBuffer(GL_ARRAY_BUFFER, 0);

            // Allocate instance buffer large enough for peak particle count
            const GLsizeiptr inst_bytes =
                static_cast<GLsizeiptr>(impl_->active.particle_capacity) * k_inst_stride;
            glBindBuffer(GL_ARRAY_BUFFER, impl_->particle_inst_vbo);
            glBufferData(GL_ARRAY_BUFFER, inst_bytes, nullptr, GL_STREAM_DRAW);
            glBindBuffer(GL_ARRAY_BUFFER, 0);
            impl_->particle_upload_scratch.reserve(
                static_cast<std::size_t>(std::max(0, impl_->active.particle_capacity)));

            // 1×1 white fallback for batches without an atlas texture
            glGenTextures(1, &impl_->particle_white_tex);
            glBindTexture(GL_TEXTURE_2D, impl_->particle_white_tex);
            static constexpr GLubyte k_white[4] = {255, 255, 255, 255};
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, k_white);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glBindTexture(GL_TEXTURE_2D, 0);
        }

        // Find the "mgl3d.particle" package and its compiled programs
        const PackageRecord* part_pkg = nullptr;
        for (const PackageRecord& p : impl_->packages) {
            if (p.decl.name == "mgl3d.particle") { part_pkg = &p; break; }
        }

        if (part_pkg && part_pkg->gl_programs.size() >= 2) {
            glBindVertexArray(impl_->particle_quad_vao);
            glActiveTexture(GL_TEXTURE0);

            for (const ParticleBatchDesc& batch : impl_->particle_batches_buf) {
                if (batch.count == 0) { continue; }

                const ParticleBlend blend = batch.additive_blend
                    ? ParticleBlend::Additive : batch.blend_mode;
                const unsigned int prog = blend == ParticleBlend::Additive
                    ? part_pkg->gl_programs[1]
                    : part_pkg->gl_programs[0];
                if (prog == 0) { continue; }

                const std::uint32_t draw_count = std::min(
                    batch.count,
                    static_cast<std::uint32_t>(std::max(0, impl_->active.particle_capacity)));
                if (draw_count == 0) { continue; }

                const ParticleInstance* upload_particles = batch.particles;
                if (blend == ParticleBlend::PremultipliedAlpha && draw_count > 1) {
                    impl_->particle_upload_scratch.assign(
                        batch.particles, batch.particles + draw_count);
                    const Mat4& view = impl_->last_view_matrix;
                    std::sort(
                        impl_->particle_upload_scratch.begin(),
                        impl_->particle_upload_scratch.end(),
                        [&view](const ParticleInstance& a, const ParticleInstance& b) {
                            return transform_point(view, a.position).z
                                < transform_point(view, b.position).z;
                        });
                    upload_particles = impl_->particle_upload_scratch.data();
                }

                // Stream per-instance data for this batch
                const GLsizeiptr batch_bytes =
                    static_cast<GLsizeiptr>(draw_count) * 44;
                glBindBuffer(GL_ARRAY_BUFFER, impl_->particle_inst_vbo);
                glBufferSubData(GL_ARRAY_BUFFER, 0, batch_bytes, upload_particles);
                glBindBuffer(GL_ARRAY_BUFFER, 0);

                if (blend == ParticleBlend::Masked) {
                    glDisable(GL_BLEND);
                    glDepthMask(GL_TRUE);
                } else if (blend == ParticleBlend::Additive) {
                    glEnable(GL_BLEND);
                    glDepthMask(GL_FALSE);
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
                } else {
                    glEnable(GL_BLEND);
                    glDepthMask(GL_FALSE);
                    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                }

                glUseProgram(prog);

                int loc;
                loc = glGetUniformLocation(prog, "u_view");
                if (loc >= 0) {
                    glUniformMatrix4fv(loc, 1, GL_FALSE,
                        reinterpret_cast<const float*>(&impl_->last_view_matrix));
                }
                loc = glGetUniformLocation(prog, "u_proj");
                if (loc >= 0) {
                    glUniformMatrix4fv(loc, 1, GL_FALSE,
                        reinterpret_cast<const float*>(&impl_->last_proj_matrix));
                }
                const float inv_cols = batch.atlas_cols > 0
                    ? 1.0f / static_cast<float>(batch.atlas_cols) : 1.0f;
                const float inv_rows = batch.atlas_rows > 0
                    ? 1.0f / static_cast<float>(batch.atlas_rows) : 1.0f;
                loc = glGetUniformLocation(prog, "u_atlas_inv_cols");
                if (loc >= 0) { glUniform1f(loc, inv_cols); }
                loc = glGetUniformLocation(prog, "u_atlas_inv_rows");
                if (loc >= 0) { glUniform1f(loc, inv_rows); }
                loc = glGetUniformLocation(prog, "u_aspect_ratio");
                if (loc >= 0) { glUniform1f(loc, std::max(0.05f, batch.aspect_ratio)); }
                loc = glGetUniformLocation(prog, "u_appearance");
                if (loc >= 0) {
                    glUniform1i(loc, static_cast<int>(batch.appearance));
                }
                loc = glGetUniformLocation(prog, "u_premultiplied");
                if (loc >= 0) {
                    glUniform1i(loc, blend == ParticleBlend::PremultipliedAlpha ? 1 : 0);
                }
                loc = glGetUniformLocation(prog, "u_masked");
                if (loc >= 0) {
                    glUniform1i(loc, blend == ParticleBlend::Masked ? 1 : 0);
                }

                unsigned int atlas_gl_id = impl_->particle_white_tex;
                if (batch.atlas_texture.is_valid() &&
                    impl_->texture_pool.is_valid(batch.atlas_texture)) {
                    atlas_gl_id = impl_->textures[batch.atlas_texture.index].gl_id;
                }
                glBindTexture(GL_TEXTURE_2D, atlas_gl_id);
                loc = glGetUniformLocation(prog, "u_atlas");
                if (loc >= 0) { glUniform1i(loc, 0); }

                glDrawArraysInstanced(GL_TRIANGLES, 0, 6,
                    static_cast<GLsizei>(draw_count));
            }

            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
        }
    }

    glBindVertexArray(0);
    glUseProgram(0);
    glActiveTexture(GL_TEXTURE0);
    glDisable(GL_DEPTH_TEST);
#if !defined(MGL3D_PLATFORM_WEB)
    if (render_mode == 0) { glPolygonMode(GL_FRONT_AND_BACK, GL_FILL); }
#endif

    // ---- Debug line draw (submit_debug_line submissions) ----
    if (impl_->n_debug_lines > 0) {
        // Find the compiled mgl3d.debug_draw program (single variant, key 0).
        unsigned int debug_prog = 0;
        for (const PackageRecord& pr : impl_->packages) {
            if (pr.decl.name == "mgl3d.debug_draw" && !pr.gl_programs.empty()) {
                debug_prog = pr.gl_programs[0];
                break;
            }
        }

        if (debug_prog != 0) {
            // Lazy-init VAO/VBO.
            if (impl_->debug_line_vao == 0) {
                glGenVertexArrays(1, &impl_->debug_line_vao);
                glGenBuffers(1,     &impl_->debug_line_vbo);
                glBindVertexArray(impl_->debug_line_vao);
                glBindBuffer(GL_ARRAY_BUFFER, impl_->debug_line_vbo);
                // layout(location=0) vec3 position, layout(location=4) vec4 color
                // stride = 7 floats = 28 bytes
                glEnableVertexAttribArray(0);
                glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE,
                    7 * static_cast<GLsizei>(sizeof(float)), nullptr);
                glEnableVertexAttribArray(4);
                glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE,
                    7 * static_cast<GLsizei>(sizeof(float)),
                    reinterpret_cast<const void*>(3 * sizeof(float)));
                glBindVertexArray(0);
                glBindBuffer(GL_ARRAY_BUFFER, 0);
            }

            // Expand DebugLineEntry{a,b,color} → two interleaved vertices per line.
            struct DLV { float x, y, z, r, g, b, a; };
            std::vector<DLV> verts;
            verts.reserve(static_cast<std::size_t>(impl_->n_debug_lines) * 2);
            for (std::uint32_t li = 0; li < impl_->n_debug_lines; ++li) {
                const Impl::DebugLineEntry& e = impl_->debug_lines_buf[li];
                verts.push_back({e.a.x, e.a.y, e.a.z,
                                 e.color.r, e.color.g, e.color.b, e.color.a});
                verts.push_back({e.b.x, e.b.y, e.b.z,
                                 e.color.r, e.color.g, e.color.b, e.color.a});
            }

            glBindBuffer(GL_ARRAY_BUFFER, impl_->debug_line_vbo);
            glBufferData(GL_ARRAY_BUFFER,
                static_cast<GLsizeiptr>(verts.size() * sizeof(DLV)),
                verts.data(), GL_STREAM_DRAW);
            glBindBuffer(GL_ARRAY_BUFFER, 0);

            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_LEQUAL);
            glUseProgram(debug_prog);
            const int vp_loc = glGetUniformLocation(debug_prog, "u_vp");
            if (vp_loc >= 0) {
                glUniformMatrix4fv(vp_loc, 1, GL_FALSE,
                    reinterpret_cast<const float*>(&view_proj));
            }
            glBindVertexArray(impl_->debug_line_vao);
            glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(verts.size()));
            glBindVertexArray(0);
            glUseProgram(0);
            glDisable(GL_DEPTH_TEST);
        }
    }
}

void RenderSystem::shutdown_gl() noexcept {
    if (!impl_->gl_ready_) { return; }
    for (auto& mr : impl_->meshes) { impl_->delete_mesh_gl(mr); }
    for (auto& tr : impl_->textures) {
        if (tr.gl_id != 0) { glDeleteTextures(1, &tr.gl_id); tr.gl_id = 0; }
    }
    for (auto& pkg : impl_->packages) {
        for (auto& prog : pkg.gl_programs) {
            if (prog != 0) { glDeleteProgram(prog); prog = 0; }
        }
        pkg.gl_programs.clear();
    }
    if (impl_->geo_program_ != 0) {
        glDeleteProgram(impl_->geo_program_);
        impl_->geo_program_     = 0;
        impl_->geo_mvp_uniform_ = -1;
    }
    if (impl_->particle_quad_vao  != 0) { glDeleteVertexArrays(1, &impl_->particle_quad_vao);  impl_->particle_quad_vao  = 0; }
    if (impl_->particle_quad_vbo  != 0) { glDeleteBuffers(1,       &impl_->particle_quad_vbo);  impl_->particle_quad_vbo  = 0; }
    if (impl_->particle_inst_vbo  != 0) { glDeleteBuffers(1,       &impl_->particle_inst_vbo);  impl_->particle_inst_vbo  = 0; }
    if (impl_->particle_white_tex != 0) { glDeleteTextures(1,      &impl_->particle_white_tex); impl_->particle_white_tex = 0; }
    if (impl_->debug_line_vao     != 0) { glDeleteVertexArrays(1, &impl_->debug_line_vao);      impl_->debug_line_vao     = 0; }
    if (impl_->debug_line_vbo     != 0) { glDeleteBuffers(1,      &impl_->debug_line_vbo);      impl_->debug_line_vbo     = 0; }
    if (impl_->joint_texture_     != 0) { glDeleteTextures(1,      &impl_->joint_texture_);     impl_->joint_texture_     = 0; }
    // The active shadow strategy owns all its own GL resources.
    if (impl_->shadow_technique_) { impl_->shadow_technique_->release(); }
    impl_->shadow_casters.clear();
    impl_->gl_ready_ = false;
}

}  // namespace mgl3d
