// ============================================================
// engine_showcase — Interactive Engine Showcase Application (E6)
//
// Demonstrates the full engine feature surface through public
// APIs only.  Scene content is loaded from a JSON manifest;
// the startup scene is read from game.cfg (overrideable with
// --scene <path>).
//
// Controls:
//   Mouse drag (left)  — orbit camera
//   Mouse drag (right) — pan target
//   Mouse scroll       — zoom
//   WASD               — move camera target
//   Space              — play / pause animation
//   Left / Right arrow — move hero along path (play/pause animation automatically)
//                        (seeks animation ±1 s when no player-controlled entity)
//   Up / Down arrow    — speed +/- 0.25
//   L                  — toggle loop mode
//   N / P              — next / previous clip
//   F                  — fire particle burst
//   Q / E              — decrease / increase density tier
//   F1                 — toggle diagnostic overlay
//   F2                 — toggle lighting panel
//   F3                 — toggle animation panel
//   F4                 — toggle particle panel
//   F5                 — toggle render mode panel
//   F6                 — toggle path debug overlay
//   F7                 — toggle scene selector panel
//   R                  — reset camera
//   Escape             — exit
// ============================================================

#include <mgl3d/mgl3d.hpp>

#include "scene_loader.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#if defined(MGL3D_SHOWCASE_IMGUI) && !defined(MGL3D_PLATFORM_WEB)
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#define SHOWCASE_HAS_IMGUI 1
#endif

using namespace mgl3d;

// ============================================================
// Particle preset helpers — layered fire/smoke construction
// ============================================================

// Layer 1 — inner combustion core: near-white/yellow, fast, very short-lived
static EmitterResourceDesc make_fire_core_preset(float intensity) {
    EmitterResourceDesc d;
    d.emission_modes       = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate        = 80.0f * intensity;
    d.spawn_shape.type     = SpawnShape::Circle;
    d.spawn_shape.radius   = 0.06f;
    d.lifetime             = {0.18f, 0.35f};
    d.speed                = {1.4f, 2.2f};
    d.direction            = {0.0f, 1.0f, 0.0f};
    d.spread_angle         = 0.25f;
    d.acceleration         = {0.0f, 1.5f, 0.0f};
    d.turbulence_strength  = 0.4f;
    d.turbulence_frequency = 12.0f;
    d.initial_size         = {0.06f, 0.14f};
    d.end_size_scale       = 0.10f;
    d.fade_in_fraction     = 0.05f;
    d.color_start          = Color{1.0f, 0.98f, 0.85f, 1.0f};
    d.color_end            = Color{1.0f, 0.82f, 0.08f, 0.0f};
    d.opacity_start        = {0.90f, 1.00f};
    d.opacity_end          = {0.0f, 0.0f};
    d.rotation_initial     = {-0.5f, 0.5f};
    d.angular_velocity     = {-2.0f, 2.0f};
    d.max_particles        = 64;
    d.blend_mode           = ParticleBlend::Additive;
    d.appearance           = ParticleAppearance::Flame;
    d.aspect_ratio         = 0.52f;
    d.readability          = ReadabilityTier::Decorative;
    return d;
}

// Layer 2 — main flame body: orange-yellow, turbulent rise
static EmitterResourceDesc make_fire_body_preset(float intensity) {
    EmitterResourceDesc d;
    d.emission_modes       = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate        = 55.0f * intensity;
    d.spawn_shape.type     = SpawnShape::Circle;
    d.spawn_shape.radius   = 0.10f;
    d.lifetime             = {0.40f, 0.85f};
    d.speed                = {0.9f, 1.7f};
    d.direction            = {0.0f, 1.0f, 0.0f};
    d.spread_angle         = 0.30f;
    d.acceleration         = {0.0f, 0.8f, 0.0f};
    d.turbulence_strength  = 0.75f;
    d.turbulence_frequency = 8.0f;
    d.initial_size         = {0.14f, 0.28f};
    d.end_size_scale       = 0.18f;
    d.fade_in_fraction     = 0.08f;
    d.color_start          = Color{1.0f, 0.72f, 0.05f, 1.0f};
    d.color_end            = Color{0.90f, 0.14f, 0.00f, 0.0f};
    d.opacity_start        = {0.80f, 1.00f};
    d.opacity_end          = {0.0f, 0.0f};
    d.rotation_initial     = {-0.4f, 0.4f};
    d.angular_velocity     = {-1.5f, 1.5f};
    d.max_particles        = 160;
    d.blend_mode           = ParticleBlend::Additive;
    d.appearance           = ParticleAppearance::Flame;
    d.aspect_ratio         = 0.60f;
    d.readability          = ReadabilityTier::Decorative;
    return d;
}

// Layer 3 — outer mantle: dark red/orange tongues, high turbulence
static EmitterResourceDesc make_fire_outer_preset(float intensity) {
    EmitterResourceDesc d;
    d.emission_modes       = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate        = 28.0f * intensity;
    d.spawn_shape.type     = SpawnShape::Circle;
    d.spawn_shape.radius   = 0.15f;
    d.lifetime             = {0.50f, 1.10f};
    d.speed                = {0.5f, 1.0f};
    d.direction            = {0.0f, 1.0f, 0.0f};
    d.spread_angle         = 0.45f;
    d.acceleration         = {0.0f, 0.4f, 0.0f};
    d.turbulence_strength  = 1.15f;
    d.turbulence_frequency = 5.0f;
    d.initial_size         = {0.22f, 0.44f};
    d.end_size_scale       = 0.07f;
    d.fade_in_fraction     = 0.12f;
    d.color_start          = Color{0.85f, 0.20f, 0.02f, 1.0f};
    d.color_end            = Color{0.38f, 0.02f, 0.00f, 0.0f};
    d.opacity_start        = {0.55f, 0.75f};
    d.opacity_end          = {0.0f, 0.0f};
    d.rotation_initial     = {-0.8f, 0.8f};
    d.angular_velocity     = {-1.0f, 1.0f};
    d.max_particles        = 96;
    d.blend_mode           = ParticleBlend::Additive;
    d.appearance           = ParticleAppearance::Flame;
    d.aspect_ratio         = 0.65f;
    d.readability          = ReadabilityTier::Decorative;
    return d;
}

// Layer 4 — embers: tiny bright sparks that drift and slowly fade
static EmitterResourceDesc make_fire_embers_preset(float intensity) {
    EmitterResourceDesc d;
    d.emission_modes       = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate        = 18.0f * intensity;
    d.spawn_shape.type     = SpawnShape::Circle;
    d.spawn_shape.radius   = 0.08f;
    d.lifetime             = {1.0f, 2.5f};
    d.speed                = {0.8f, 2.5f};
    d.direction            = {0.0f, 1.0f, 0.0f};
    d.spread_angle         = 0.60f;
    d.acceleration         = {0.0f, -1.2f, 0.0f};
    d.drag                 = {0.10f, 0.30f};
    d.turbulence_strength  = 1.5f;
    d.turbulence_frequency = 3.5f;
    d.initial_size         = {0.018f, 0.042f};
    d.end_size_scale       = 0.50f;
    d.color_start          = Color{1.0f, 0.92f, 0.30f, 1.0f};
    d.color_end            = Color{1.0f, 0.28f, 0.00f, 0.0f};
    d.opacity_start        = {1.0f, 1.0f};
    d.opacity_end          = {0.0f, 0.0f};
    d.max_particles        = 80;
    d.blend_mode           = ParticleBlend::Additive;
    d.appearance           = ParticleAppearance::SoftDisc;
    d.aspect_ratio         = 1.0f;
    d.readability          = ReadabilityTier::Decorative;
    return d;
}

// Smoke layer 1 — dark soot/char at the flame tip, transition zone
static EmitterResourceDesc make_smoke_dark_preset(float density) {
    EmitterResourceDesc d;
    d.emission_modes         = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate          = 6.0f * density;
    d.spawn_shape.type       = SpawnShape::Circle;
    d.spawn_shape.center     = {0.0f, 0.55f, 0.0f};  // spawns above flame tip
    d.spawn_shape.radius     = 0.10f;
    d.lifetime               = {1.5f, 2.8f};
    d.speed                  = {0.20f, 0.45f};
    d.direction              = {0.0f, 1.0f, 0.0f};
    d.spread_angle           = 0.40f;
    d.acceleration           = {0.0f, 0.05f, 0.0f};
    d.drag                   = {0.12f, 0.25f};
    d.turbulence_strength    = 0.30f;
    d.turbulence_frequency   = 1.8f;
    d.initial_size           = {0.18f, 0.30f};
    d.end_size_scale         = 2.5f;
    d.fade_in_fraction       = 0.20f;
    d.color_start            = Color{0.12f, 0.10f, 0.08f, 1.0f};
    d.color_end              = Color{0.30f, 0.28f, 0.25f, 1.0f};
    d.opacity_start          = {0.40f, 0.55f};
    d.opacity_end            = {0.0f, 0.0f};
    d.rotation_initial       = {0.0f, 6.28318f};
    d.angular_velocity       = {-0.25f, 0.25f};
    d.max_particles          = 48;
    d.blend_mode             = ParticleBlend::PremultipliedAlpha;
    d.appearance             = ParticleAppearance::Smoke;
    d.readability            = ReadabilityTier::Decorative;
    return d;
}

// Smoke layer 2 — rising grey column above the dark soot
static EmitterResourceDesc make_smoke_rise_preset(float density) {
    EmitterResourceDesc d;
    d.emission_modes         = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate          = 9.0f * density;
    d.spawn_shape.type       = SpawnShape::Sphere;
    d.spawn_shape.center     = {0.0f, 0.80f, 0.0f};  // starts above dark smoke
    d.spawn_shape.radius     = 0.12f;
    d.lifetime               = {3.5f, 6.0f};
    d.speed                  = {0.22f, 0.55f};
    d.direction              = {0.0f, 1.0f, 0.0f};
    d.spread_angle           = 0.50f;
    d.acceleration           = {0.0f, 0.08f, 0.0f};
    d.drag                   = {0.08f, 0.20f};
    d.turbulence_strength    = 0.20f;
    d.turbulence_frequency   = 1.5f;
    d.initial_size           = {0.25f, 0.45f};
    d.end_size_scale         = 3.8f;
    d.fade_in_fraction       = 0.18f;
    d.color_start            = Color{0.35f, 0.33f, 0.30f, 1.0f};
    d.color_end              = Color{0.55f, 0.55f, 0.55f, 1.0f};
    d.opacity_start          = {0.28f, 0.42f};
    d.opacity_end            = {0.0f, 0.0f};
    d.rotation_initial       = {0.0f, 6.28318f};
    d.angular_velocity       = {-0.30f, 0.30f};
    d.max_particles          = 96;
    d.blend_mode             = ParticleBlend::PremultipliedAlpha;
    d.appearance             = ParticleAppearance::Smoke;
    d.readability            = ReadabilityTier::Decorative;
    return d;
}

static EmitterResourceDesc make_spark_burst_preset() {
    EmitterResourceDesc d;
    d.emission_modes   = static_cast<std::uint8_t>(EmissionMode::Burst);
    d.bursts           = {{0.0f, 48}};
    d.spawn_shape.type = SpawnShape::Shell;
    d.spawn_shape.radius = 0.08f;
    d.spawn_shape.inner_radius = 0.02f;
    d.lifetime         = {0.5f, 1.0f};
    d.speed            = {4.0f, 9.0f};
    d.direction        = {0.0f, 1.0f, 0.0f};
    d.spread_angle     = k_half_pi;
    d.acceleration     = {0.0f, -9.8f, 0.0f};
    d.drag             = {0.4f, 0.8f};
    d.initial_size     = {0.025f, 0.05f};
    d.color_start      = Color{1.0f, 0.9f, 0.3f, 1.0f};
    d.color_end        = Color{1.0f, 0.4f, 0.0f, 0.0f};
    d.opacity_start    = {1.0f, 1.0f};
    d.opacity_end      = {0.0f, 0.0f};
    d.max_particles    = 96;
    d.blend_mode       = ParticleBlend::Additive;
    d.appearance       = ParticleAppearance::SoftDisc;
    d.aspect_ratio     = 0.28f;
    d.readability      = ReadabilityTier::Essential;
    return d;
}

// ============================================================
// Orbit camera helpers
// ============================================================

struct OrbitCamera {
    float azimuth{0.5f};         // radians, horizontal angle
    float elevation{0.35f};      // radians, vertical angle
    float distance{5.0f};        // camera-target distance
    Vec3  target{0.0f, 1.0f, 0.0f};

    [[nodiscard]] Vec3 eye() const noexcept {
        return target + Vec3{
            std::sin(azimuth) * std::cos(elevation) * distance,
            std::sin(elevation) * distance,
            std::cos(azimuth) * std::cos(elevation) * distance
        };
    }

    // Unit view direction (from the eye toward the target). Includes the
    // vertical component from elevation, so moving along it changes height.
    [[nodiscard]] Vec3 forward() const noexcept {
        return Vec3{
            -std::sin(azimuth) * std::cos(elevation),
            -std::sin(elevation),
            -std::cos(azimuth) * std::cos(elevation)
        };
    }

    [[nodiscard]] Mat4 view_matrix() const noexcept {
        return look_at(eye(), target, Vec3::up());
    }

    [[nodiscard]] Mat4 projection_matrix(float fov, float aspect) const noexcept {
        return make_perspective(fov, aspect, 0.01f, 1000.0f);
    }

    void reset() noexcept {
        azimuth   = 0.5f;
        elevation = 0.35f;
        distance  = 5.0f;
        target    = {0.0f, 1.0f, 0.0f};
    }

    // Place the eye at `eye_pos` (looking at the current target) by deriving
    // the orbit azimuth/elevation/distance to match. Inverse of eye().
    void set_from_eye(Vec3 eye_pos) noexcept {
        const Vec3 off = eye_pos - target;
        distance = off.length();
        if (distance < 1e-4f) { distance = 0.1f; return; }
        elevation = std::asin(clamp(off.y / distance, -1.0f, 1.0f));
        azimuth   = std::atan2(off.x, off.z);
    }
};

// ============================================================
// HeroAnimState — state machine for the player-controlled hero
// ============================================================

enum class HeroAnimState : std::uint8_t {
    Idle,     // Stationary: "Idle" clip looping (kept playing — never paused,
              // since a paused animator is skipped by tick_skeletal and would
              // fall back to the rest pose, corrupting the skinned mesh).
    Running,  // Moving: "Run" clip looping.
    Jumping,  // "Jump" clip playing once; returns to Run/Idle when done.
};

// ============================================================
// ShowcaseApplication
// ============================================================

class ShowcaseApplication final : public Application {
public:
    ShowcaseApplication(std::string config_path, std::string cli_scene)
        : config_path_(std::move(config_path))
        , cli_scene_(std::move(cli_scene)) {}

    // -- Application interface ----------------------------------

    Status on_initialize(EngineServices& services) override;
    void   on_fixed_update(const FixedUpdateContext& ctx) override;
    void   on_frame(const FrameContext& ctx) override;
    void   on_imgui() noexcept override;
    void   on_resize(int width, int height) noexcept override;
    void   on_shutdown() noexcept override;

private:
    // -- Helpers ------------------------------------------------
    // Tear down the current scene and load the manifest at `path`.
    Status load_scene(EngineServices& services, const std::string& path);

    // Recompute the displayed light source position from the current
    // directional-light direction and reference distance.
    void refresh_light_position() {
        dir_light_pos_ = normalize(dir_light_.direction) * (-dir_light_distance_);
    }

    void setup_primary_entity(EngineServices& services);
    void setup_particles(EngineServices& services);
    void setup_lighting(EngineServices& services);
    void setup_shaders(EngineServices& services);
    void bridge_particles(EngineServices& services);
    void update_socket_emitter(EngineServices& services);
    void rebuild_fire_emitters(EngineServices& services);
    void rebuild_smoke_emitters(EngineServices& services);
    // Resolve fire/smoke source positions from the active scene config
    // (e.g. one per spot light) and (re)build the emitter stacks there.
    void place_particle_sources(EngineServices& services);
    // Stop emitting for sources that are far from the camera (off-screen), and
    // resume them when near — saves simulating/drawing unseen particles.
    void cull_distant_particle_sources();
    // Infinite corridor: measure the tile period and (re)position the two
    // tiling segments so they always straddle the hero, recycling out-of-sight.
    void setup_infinite_corridor(EngineServices& services);
    void update_infinite_corridor();
    void draw_path_debug(EngineServices& services);

    // Look up a hero animation clip by its authored name (e.g. "Run",
    // "Jump", "Idle"). Returns the index into anim_clips_, or -1 if no
    // clip with that name exists.
    int clip_index_by_name(std::string_view name) const {
        for (std::size_t i = 0; i < anim_clip_names_.size(); ++i) {
            if (anim_clip_names_[i] == name) { return static_cast<int>(i); }
        }
        return -1;
    }

#if defined(SHOWCASE_HAS_IMGUI)
    void imgui_lighting_panel(EngineServices& services);
    void imgui_animation_panel(EngineServices& services);
    void imgui_particle_panel(EngineServices& services);
    void imgui_diagnostic_panel(EngineServices& services);
    void imgui_render_mode_panel(EngineServices& services);
    void imgui_scene_panel(EngineServices& services);
    // Overlay X/Y/Z letters at the world-axis tips so the colored axes are
    // unambiguous from any view angle.
    void draw_axis_labels();
#endif

    // -- State --------------------------------------------------
    EngineServices* services_{nullptr};

    std::string config_path_;  // path to game.cfg (scene registry)
    std::string cli_scene_;    // --scene override (empty when unused)
    std::string scene_path_;   // path to currently loaded manifest

    // Scene registry (selectable scenes) and switching
    SceneRegistry scene_registry_;
    int         current_scene_idx_{-1};
    bool        scene_switch_pending_{false};
    std::string pending_scene_path_;

    // Window
    int viewport_w_{1280};
    int viewport_h_{720};

    // Camera
    OrbitCamera camera_;
    Vec2  prev_mouse_{};
    bool  left_dragging_{false};
    bool  right_dragging_{false};

    // Scene — loaded from manifest
    SceneLoader   loader_;
    SceneManifest scene_manifest_;

    // Primary entity — first skinned entity in manifest
    int primary_entity_idx_{-1};
    // Player-controlled entity (moves on left/right arrow)
    int controlled_entity_idx_{-1};
    // Hero-follow camera state: track the hero by its per-frame movement delta
    // so the camera keeps the user's framing (free-look angle/distance) instead
    // of snapping to a fixed offset each time the hero moves.
    Vec3 hero_follow_prev_{};
    bool hero_follow_valid_{false};

    // Infinite corridor: indices of the (up to two) X-tiling segment entities,
    // the tile period (segment X extent), and the model's centre X at zero
    // offset. The two segments are recycled around the hero as it moves.
    std::vector<int> tile_segment_indices_;
    float tile_length_{0.0f};
    float tile_center_x_{0.0f};
    float tile_off0_{0.0f};
    float tile_off1_{0.0f};
    bool  tile_placed_{false};   // false => force a rebuild of tiled lights

    // Animation UI state (applied to primary entity's animator)
    AnimatorHandle      animator_{};
    std::vector<AnimClipHandle> anim_clips_;
    std::vector<std::string>    anim_clip_names_;  // source name per clip (parallel to anim_clips_)
    bool     model_has_skin_{false};
    int      active_clip_index_{0};
    bool     anim_playing_{false};
    LoopMode anim_loop_{LoopMode::Loop};
    float    anim_speed_{1.0f};

    // Hero animation state machine
    HeroAnimState hero_anim_state_{HeroAnimState::Idle};

    // Semantic hero clips resolved by authored name at load (not by index —
    // clip ordering differs across models). -1 when the model lacks the clip.
    int run_clip_index_{-1};
    int jump_clip_index_{-1};
    int running_jump_clip_index_{-1};  // used when jumping while moving
    int idle_clip_index_{-1};

    // Socket attachment for spark emitter (showcase-specific)
    SocketHandle socket_{};
    bool has_socket_{false};

    // Path debug overlay
    bool show_path_debug_{false};

    // Data-driven fire/smoke sources. Each configured anchor (e.g. a spot
    // light) gets a full fire stack (4 layers) and/or smoke stack (2 layers).
    std::vector<Vec3>                  particle_source_positions_;
    std::vector<EmitterResourceHandle> fire_resources_;
    std::vector<EmitterHandle>         fire_emitters_;
    std::vector<EmitterResourceHandle> smoke_resources_;
    std::vector<EmitterHandle>         smoke_emitters_;
    bool src_emit_fire_{false};    // resolved from the active scene config
    bool src_emit_smoke_{false};
    std::vector<char> source_active_;  // per-source: emitting (near) vs culled (far)

    // Spark burst — attached to the hero socket (unchanged)
    EmitterResourceHandle spark_res_{};
    EmitterHandle         spark_emitter_{};

    // Fire/smoke parameters (drive rebuild on change)
    float fire_intensity_{1.0f};
    float smoke_density_{1.0f};
    bool  fire_needs_rebuild_{false};
    bool  smoke_needs_rebuild_{false};

    // Particle quality
    int density_tier_index_{0};  // 0=Full, 1=Reduced, 2=Disabled

    // Render submissions
    std::vector<RenderSubmission> submissions_;

    // Lighting (local copies for ImGui editing)
    DirectionalLight dir_light_{};
    AmbientLight     amb_light_{};
    // A directional light has no true position (it is at infinity). For the UI
    // we expose a world-space source point at a reference distance along the
    // light's direction; the light shines from there toward the scene origin.
    Vec3  dir_light_pos_{};
    float dir_light_distance_{10.0f};
    // Spot lights sent to the renderer (may be tiled copies of the base set).
    std::vector<SpotLight> spot_lights_{};
    // Authored/base spot+point lights (one segment's worth). For the infinite
    // corridor the rendered spot_lights_ are two offset copies of these.
    std::vector<SpotLight> spot_lights_base_{};
    float spot_flicker_{1.0f};   // torch-fire flicker strength (0 = steady)

    // Post-processing
    PostProcessingProfile post_profile_{};

    // Framerate measurement — computed from the engine's monotonic wall clock
    // (FrameContext::elapsed_seconds), averaged over a short window for a stable
    // readout. This reflects the real present rate, independent of ImGui timing.
    double fps_last_elapsed_{0.0};
    double fps_accum_time_{0.0};
    int    fps_accum_frames_{0};
    float  fps_{0.0f};

    // UI panel visibility
    bool show_diagnostic_{true};
    bool show_lighting_{true};
    bool show_animation_{true};
    bool show_particles_{true};
    bool show_render_modes_{true};
    bool show_scene_panel_{true};
    int  render_mode_{3};  // 0=wireframe 1=solid 2=textured 3=full PBR

    // ImGui init guard
    bool imgui_initialized_{false};
};

// ============================================================
// on_initialize
// ============================================================

Status ShowcaseApplication::on_initialize(EngineServices& services) {
    services_ = &services;
    viewport_w_ = 1280;
    viewport_h_ = 720;

    // -- Dear ImGui (native only) ----------------------------
#if defined(SHOWCASE_HAS_IMGUI)
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    // Keyboard navigation is intentionally NOT enabled: the arrow keys drive the
    // hero, and ImGui nav would otherwise use them to tweak the nav-highlighted
    // widget of an unfocused panel. UI widgets stay mouse-driven (typing into a
    // field still works when it is actively clicked/edited).
    io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
    ImGui::StyleColorsDark();

    void* win = services.native_window_handle();
    if (win) {
        ImGui_ImplGlfw_InitForOpenGL(static_cast<struct GLFWwindow*>(win), true);
        ImGui_ImplOpenGL3_Init("#version 330 core");
        imgui_initialized_ = true;
    }
#endif

    // -- Built-in shaders ------------------------------------
    setup_shaders(services);

    // -- Lighting defaults -----------------------------------
    setup_lighting(services);

    // -- Post-processing default profile ---------------------
    post_profile_.tonemap    = true;
    post_profile_.exposure   = 1.0f;
    post_profile_.fxaa       = true;
    post_profile_.bloom.enabled   = false;
    post_profile_.bloom.threshold = 0.8f;
    post_profile_.bloom.intensity = 0.5f;
    services.render().set_post_profile(0, post_profile_);

    // -- Particle effects ------------------------------------
    setup_particles(services);

    // -- Scene registry --------------------------------------
    scene_registry_ = load_scene_registry(config_path_);

    // Startup scene: a --scene CLI override wins; otherwise the registry's
    // startup scene. The override is added to the registry so the UI can
    // still switch back to it.
    const std::string startup = cli_scene_.empty() ? scene_registry_.startup_path
                                                    : cli_scene_;
    if (startup.empty()) {
        return Status::failure(StatusCode::application_initialization_failed,
            "no scene to load — check apps/engine_showcase/game.cfg or pass --scene");
    }
    if (!cli_scene_.empty()) {
        bool present = false;
        for (const auto& e : scene_registry_.scenes) {
            if (e.path == startup) { present = true; break; }
        }
        if (!present) { scene_registry_.scenes.push_back({"CLI Scene", startup}); }
    }

    const Status loaded = load_scene(services, startup);
    if (!loaded) { return loaded; }

    return Status::success();
}

// ============================================================
// load_scene — tear down the current scene (if any) and load a new
// manifest, then re-derive per-scene state (entity, camera, effects).
// ============================================================

Status ShowcaseApplication::load_scene(EngineServices& services,
                                       const std::string& path) {
    // -- Tear down the previous scene ------------------------
    // The socket references the old animator, so it must go first.
    if (has_socket_) {
        auto& anim = services.animators();
        if (anim.socket_valid(socket_)) { anim.destroy_socket(socket_); }
        socket_     = {};
        has_socket_ = false;
    }
    if (scene_manifest_.valid) {
        loader_.unload(scene_manifest_, services);
    }

    // -- Load the new manifest -------------------------------
    scene_path_     = path;
    scene_manifest_ = loader_.load(path, services);
    if (!scene_manifest_.valid) {
        return Status::failure(StatusCode::runtime_failure,
                               "failed to load scene: " + path);
    }

    // -- Lighting --------------------------------------------
    if (scene_manifest_.has_lights) {
        dir_light_ = scene_manifest_.dir_light;
        amb_light_ = scene_manifest_.amb_light;
        refresh_light_position();
        services.render().set_directional_light(dir_light_);
        services.render().set_ambient_light(amb_light_);
    } else {
        // No explicit manifest lights: adopt the first embedded DIRECTIONAL
        // light in the scene's models, if any.
        for (const auto& L : scene_manifest_.embedded_lights) {
            if (L.type != ModelLight::Type::Directional) { continue; }
            dir_light_.direction = L.direction;
            dir_light_.color     = L.color;
            dir_light_.intensity = clamp(L.intensity, 0.0f, 10.0f);
            refresh_light_position();
            services.render().set_directional_light(dir_light_);
            std::fprintf(stdout,
                "[ShowcaseApp] Applied embedded directional light '%s'\n",
                L.name.c_str());
            break;
        }
    }

    // Adopt every embedded SPOT and POINT light (up to kMaxSpotLights),
    // independent of the directional + ambient lights above. Point lights use
    // the same machinery as a spot with a full 360-degree cone (outer cone =
    // PI, so the shader's cone term collapses to 1). Position / direction /
    // cone come from the glb so each lights where it was authored.
    //
    // Intensity normalization: glTF stores luminous intensity in candela
    // (lm/sr) — Blender converts light power (W) using the 683 lm/W luminous-
    // efficacy constant, which yields very large numbers (the castle spots are
    // ~487000 cd). Our shader is not photometric, so we divide that constant
    // back out to recover a radiometric-scale intensity that, with inverse-
    // square falloff + tonemapping, reads about as bright as it does in Blender.
    constexpr float k_lumens_per_watt = 683.0f;
    spot_lights_base_.clear();
    for (const auto& L : scene_manifest_.embedded_lights) {
        const bool is_spot  = (L.type == ModelLight::Type::Spot);
        const bool is_point = (L.type == ModelLight::Type::Point);
        if (!is_spot && !is_point) { continue; }
        if (spot_lights_base_.size() >= kMaxSpotLights) { break; }
        SpotLight s;
        s.position   = L.position;
        s.direction  = is_spot ? L.direction : Vec3{0.0f, -1.0f, 0.0f};
        s.color      = L.color;
        s.range      = L.range;
        // Point light: full sphere (outer cone = PI => cos = -1 sentinel).
        s.inner_cone = is_spot ? L.inner_cone : k_pi;
        s.outer_cone = is_spot ? L.outer_cone : k_pi;
        s.intensity  = clamp(L.intensity / k_lumens_per_watt, 0.0f, 4000.0f);
        spot_lights_base_.push_back(s);
        std::fprintf(stdout,
            "[ShowcaseApp] Applied embedded %s light '%s' (%.0f cd -> intensity %.1f)\n",
            is_spot ? "spot" : "point", L.name.c_str(), L.intensity, s.intensity);
    }
    // Non-tiled scenes render the base set directly; the infinite corridor
    // overwrites spot_lights_ with two offset copies in update_infinite_corridor.
    spot_lights_ = spot_lights_base_;
    services.render().set_spot_lights(spot_lights_);

    // -- Camera ----------------------------------------------
    if (scene_manifest_.camera.present) {
        camera_.azimuth   = scene_manifest_.camera.azimuth;
        camera_.elevation = scene_manifest_.camera.elevation;
        camera_.distance  = scene_manifest_.camera.distance;
        camera_.target    = scene_manifest_.camera.target;
        // An explicit eye position overrides azimuth/elevation/distance.
        if (scene_manifest_.camera.has_position) {
            camera_.set_from_eye(scene_manifest_.camera.position);
        }
    }

    // -- Identify primary entity and setup socket ------------
    setup_primary_entity(services);

    // -- Snap path-follower entities to path start -----------
    // Entity roots are created at the scene origin; position them at path
    // distance 0 so they appear at the correct spot on the first frame.
    for (auto& inst : scene_manifest_.entities) {
        if (!services.paths().follower_valid(inst.follower))   { continue; }
        if (!services.paths().path_valid(inst.follower_path))  { continue; }
        if (!services.scene().entity_valid(inst.entity_root))  { continue; }
        const PathSample s0 = services.paths().sample_by_distance(inst.follower_path, 0.0f);
        LocalTransform lt   = services.scene().local_transform(inst.entity_root);
        lt.translation      = s0.position;
        lt.translation.y    = std::max(lt.translation.y, 0.0f);
        services.scene().set_local_transform(inst.entity_root, lt);
    }

    // -- Point camera at the hero's starting position --------
    // Sample the first valid path at distance 0. If there is no path (e.g. the
    // hero showcase), the camera keeps the manifest target (the hero at origin).
    for (const auto& [pname, ph] : scene_manifest_.paths) {
        if (!services.paths().path_valid(ph)) { continue; }
        PathSample s0    = services.paths().sample_by_distance(ph, 0.0f);
        camera_.target   = s0.position;
        camera_.target.y = std::max(camera_.target.y, 0.0f);
        std::fprintf(stdout,
            "[ShowcaseApp] Camera targeting '%s' start (%.2f, %.2f, %.2f)\n",
            pname.c_str(), camera_.target.x, camera_.target.y, camera_.target.z);
        break;
    }

    // Reset hero-follow tracking so the first frame records the hero's start
    // position without shifting the camera by a stale delta.
    hero_follow_valid_ = false;

    // -- Data-driven fire/smoke sources (e.g. at spot lights) --
    place_particle_sources(services);

    // -- Infinite corridor: measure tile period, place segments, tile lights --
    setup_infinite_corridor(services);

    // -- Track which registry entry is active ----------------
    current_scene_idx_ = -1;
    for (std::size_t i = 0; i < scene_registry_.scenes.size(); ++i) {
        if (scene_registry_.scenes[i].path == path) {
            current_scene_idx_ = static_cast<int>(i);
            break;
        }
    }
    return Status::success();
}

void ShowcaseApplication::setup_shaders(EngineServices& services) {
    (void)services.render().register_built_in_shaders();
    (void)services.render().compile_programs();
}

namespace {
// Global emission/particle-count scale applied to every fire/smoke emitter.
// Scenes place many torch sources (up to 6 in the infinite corridor), so the
// per-torch budget is trimmed to keep the total particle/fillrate cost sane.
constexpr float k_particle_budget = 0.6f;

// Column-major translation matrix for placing an emitter at a world point.
Mat4 translation_matrix(const Vec3& p) {
    Mat4 m = Mat4::identity();
    m.columns[3] = Vec4{p.x, p.y, p.z, 1.0f};
    return m;
}

// Apply the global budget scale to an emitter preset (fewer particles).
EmitterResourceDesc scale_budget(EmitterResourceDesc d) {
    d.emission_rate *= k_particle_budget;
    d.max_particles  = std::max<std::uint32_t>(
        1u, static_cast<std::uint32_t>(static_cast<float>(d.max_particles) * k_particle_budget));
    return d;
}
}  // namespace

void ShowcaseApplication::rebuild_fire_emitters(EngineServices& services) {
    auto& particles = services.particles();

    // Tear down any existing fire emitters/resources.
    for (auto& e : fire_emitters_)  { if (particles.emitter_valid(e))  { particles.destroy_emitter(e); } }
    for (auto& r : fire_resources_) { if (particles.resource_valid(r)) { particles.release_emitter_resource(r); } }
    fire_emitters_.clear();
    fire_resources_.clear();

    if (!src_emit_fire_ || fire_intensity_ <= 0.0f) { return; }

    const float s = fire_intensity_;
    for (const Vec3& pos : particle_source_positions_) {
        const Mat4 xf = translation_matrix(pos);
        const EmitterResourceDesc presets[] = {
            make_fire_core_preset(s),  make_fire_body_preset(s),
            make_fire_outer_preset(s), make_fire_embers_preset(s),
        };
        for (const auto& base : presets) {
            const EmitterResourceDesc  desc = scale_budget(base);
            const EmitterResourceHandle r = particles.register_emitter_resource(desc);
            const EmitterHandle         e = particles.create_emitter(r);
            particles.set_emitter_transform(e, xf);
            particles.start(e);
            fire_resources_.push_back(r);
            fire_emitters_.push_back(e);
        }
    }
}

void ShowcaseApplication::rebuild_smoke_emitters(EngineServices& services) {
    auto& particles = services.particles();

    for (auto& e : smoke_emitters_)  { if (particles.emitter_valid(e))  { particles.destroy_emitter(e); } }
    for (auto& r : smoke_resources_) { if (particles.resource_valid(r)) { particles.release_emitter_resource(r); } }
    smoke_emitters_.clear();
    smoke_resources_.clear();

    if (!src_emit_smoke_ || smoke_density_ <= 0.0f) { return; }

    const float d = smoke_density_;
    for (const Vec3& pos : particle_source_positions_) {
        const Mat4 xf = translation_matrix(pos);
        const EmitterResourceDesc presets[] = {
            make_smoke_dark_preset(d), make_smoke_rise_preset(d),
        };
        for (const auto& base : presets) {
            const EmitterResourceDesc  desc = scale_budget(base);
            const EmitterResourceHandle r = particles.register_emitter_resource(desc);
            const EmitterHandle         e = particles.create_emitter(r);
            particles.set_emitter_transform(e, xf);
            particles.start(e);
            smoke_resources_.push_back(r);
            smoke_emitters_.push_back(e);
        }
    }
}

void ShowcaseApplication::place_particle_sources(EngineServices& services) {
    // Resolve the anchor points from the active scene's config.
    const ParticleSourcesConfig& cfg = scene_manifest_.particle_sources;
    src_emit_fire_  = cfg.fire;
    src_emit_smoke_ = cfg.smoke;

    particle_source_positions_.clear();
    if (cfg.at_spot_lights) {
        for (const SpotLight& sl : spot_lights_) {
            // Spot lights only (skip point lights, marked by the PI cone sentinel).
            if (sl.outer_cone >= k_pi - 0.01f) { continue; }
            particle_source_positions_.push_back(sl.position);
        }
    }

    rebuild_fire_emitters(services);
    rebuild_smoke_emitters(services);

    // All sources start active; culling toggles them by distance each frame.
    source_active_.assign(particle_source_positions_.size(), 1);

    std::fprintf(stdout,
        "[ShowcaseApp] Particle sources: %zu anchor(s), fire=%s smoke=%s\n",
        particle_source_positions_.size(),
        src_emit_fire_ ? "on" : "off", src_emit_smoke_ ? "on" : "off");
}

void ShowcaseApplication::cull_distant_particle_sources() {
    if (!services_ || particle_source_positions_.empty()) { return; }
    auto& particles = services_->particles();

    // Keep torches within k_near of the camera focus emitting; stop those past
    // k_far (hysteresis avoids flicker at the boundary). stop_emitting lets the
    // already-spawned particles finish, so torches fade rather than pop.
    const Vec3 focus = camera_.target;
    constexpr float k_near = 12.0f;   // resume emitting inside this radius
    constexpr float k_far  = 16.0f;   // stop emitting outside this radius
    const float near2 = k_near * k_near;
    const float far2  = k_far * k_far;

    if (source_active_.size() != particle_source_positions_.size()) {
        source_active_.assign(particle_source_positions_.size(), 1);
    }

    for (std::size_t i = 0; i < particle_source_positions_.size(); ++i) {
        const Vec3  d   = particle_source_positions_[i] - focus;
        const float dsq = d.length_squared();
        const bool was_active = source_active_[i] != 0;
        bool active = was_active;
        if (was_active && dsq > far2)       { active = false; }
        else if (!was_active && dsq < near2) { active = true;  }
        if (active == was_active) { continue; }
        source_active_[i] = active ? 1 : 0;

        auto toggle = [&](EmitterHandle e) {
            if (!particles.emitter_valid(e)) { return; }
            if (active) { particles.start(e); } else { particles.stop_emitting(e); }
        };
        for (int l = 0; l < 4; ++l) {
            const std::size_t idx = i * 4 + static_cast<std::size_t>(l);
            if (idx < fire_emitters_.size()) { toggle(fire_emitters_[idx]); }
        }
        for (int l = 0; l < 2; ++l) {
            const std::size_t idx = i * 2 + static_cast<std::size_t>(l);
            if (idx < smoke_emitters_.size()) { toggle(smoke_emitters_[idx]); }
        }
    }
}

void ShowcaseApplication::setup_infinite_corridor(EngineServices& services) {
    tile_segment_indices_.clear();
    tile_length_   = 0.0f;
    tile_center_x_ = 0.0f;
    tile_placed_   = false;   // force the first update to build tiled lights

    for (std::size_t i = 0; i < scene_manifest_.entities.size(); ++i) {
        if (scene_manifest_.entities[i].tile_x) {
            tile_segment_indices_.push_back(static_cast<int>(i));
        }
    }
    if (tile_segment_indices_.size() < 2) { tile_segment_indices_.clear(); return; }

    // Measure the tile period from the first segment's world-space X extent
    // (with its entity_root still at the origin). For a "repeatable" mesh this
    // equals the seamless repeat length.
    auto& scene = services.scene();
    scene.propagate_transforms();
    const auto& seg = scene_manifest_.entities[static_cast<std::size_t>(tile_segment_indices_[0])];
    const ModelResource* res = services.assets().model(seg.model_handle);
    float xmin = std::numeric_limits<float>::max();
    float xmax = std::numeric_limits<float>::lowest();
    if (res) {
        for (const auto& prim : res->primitives) {
            Mat4 xf = Mat4::identity();
            if (prim.node_index >= 0
                    && static_cast<std::size_t>(prim.node_index) < seg.node_entities.size()
                    && scene.entity_valid(seg.node_entities[static_cast<std::size_t>(prim.node_index)])) {
                xf = scene.world_transform(seg.node_entities[static_cast<std::size_t>(prim.node_index)]);
            }
            const Aabb wb = aabb_transform(prim.bounds, xf);
            xmin = std::min(xmin, wb.min.x);
            xmax = std::max(xmax, wb.max.x);
        }
    }
    if (xmax <= xmin) { tile_segment_indices_.clear(); return; }
    // The step between segments is the bounds width minus a configurable overlap
    // ("negative offset"), so pillar columns at the seam meet with no gap. The
    // overlap is clamped so the step stays positive.
    const float bounds_w = xmax - xmin;
    const float overlap  = clamp(scene_manifest_.segment_overlap, 0.0f, bounds_w * 0.9f);
    tile_length_   = bounds_w - overlap;
    tile_center_x_ = 0.5f * (xmin + xmax);

    std::fprintf(stdout,
        "[ShowcaseApp] Infinite corridor: %zu segments, bounds %.2f, overlap %.2f, step %.2f\n",
        tile_segment_indices_.size(), bounds_w, overlap, tile_length_);

    update_infinite_corridor();
}

void ShowcaseApplication::update_infinite_corridor() {
    if (tile_segment_indices_.size() < 2 || tile_length_ <= 0.0f) { return; }
    if (controlled_entity_idx_ < 0 || !services_) { return; }
    auto& scene = services_->scene();

    const auto& hero =
        scene_manifest_.entities[static_cast<std::size_t>(controlled_entity_idx_)];
    if (!scene.entity_valid(hero.entity_root)) { return; }
    const float hero_x = scene.local_transform(hero.entity_root).translation.x;

    // Nearest segment centre to the hero, plus the neighbour on the side the
    // hero leans toward — so the two segments always straddle the hero. As the
    // hero crosses a segment centre, the far segment jumps two tiles ahead while
    // it is behind the camera (out of sight), giving a seamless endless corridor.
    const float L  = tile_length_;
    const int   n  = static_cast<int>(std::lround((hero_x - tile_center_x_) / L));
    const float off0 = static_cast<float>(n) * L;
    const int   s  = (hero_x - (tile_center_x_ + off0)) >= 0.0f ? 1 : -1;
    const float off1 = static_cast<float>(n + s) * L;

    // Position the two geometry segments.
    auto place = [&](int ent_idx, float ox) {
        const auto& e = scene_manifest_.entities[static_cast<std::size_t>(ent_idx)];
        if (!scene.entity_valid(e.entity_root)) { return; }
        LocalTransform lt = scene.local_transform(e.entity_root);
        lt.translation.x  = ox;
        scene.set_local_transform(e.entity_root, lt);
    };
    place(tile_segment_indices_[0], off0);
    place(tile_segment_indices_[1], off1);

    // Only rebuild the tiled lights + particle sources when the segments were
    // recycled (offsets changed) — this happens once per tile the hero crosses,
    // not every frame, so the expensive emitter rebuild is amortized.
    if (tile_placed_ && off0 == tile_off0_ && off1 == tile_off1_) { return; }
    tile_off0_ = off0;
    tile_off1_ = off1;
    tile_placed_ = true;

    // Two X-offset copies of each authored light — one per active segment — so
    // torches and their lighting line the endless corridor with the geometry.
    spot_lights_.clear();
    for (const SpotLight& b : spot_lights_base_) {
        if (spot_lights_.size() + 2 > kMaxSpotLights) { break; }
        SpotLight a = b; a.position.x = b.position.x + off0; spot_lights_.push_back(a);
        SpotLight c = b; c.position.x = b.position.x + off1; spot_lights_.push_back(c);
    }
    services_->render().set_spot_lights(spot_lights_);

    // Fire/smoke follow the (now tiled) spot positions.
    place_particle_sources(*services_);
}

void ShowcaseApplication::setup_lighting(EngineServices& services) {
    dir_light_.direction = {-0.5f, -1.0f, -0.7f};
    dir_light_.color     = Color::white();
    dir_light_.intensity = 2.2f;
    refresh_light_position();
    services.render().set_directional_light(dir_light_);

    amb_light_.color     = Color{0.4f, 0.5f, 0.7f, 1.0f};
    amb_light_.intensity = 0.25f;
    services.render().set_ambient_light(amb_light_);
}

void ShowcaseApplication::setup_particles(EngineServices& services) {
    auto& particles = services.particles();

    spark_res_     = particles.register_emitter_resource(make_spark_burst_preset());
    spark_emitter_ = particles.create_emitter(spark_res_);
    {
        Mat4 offset = Mat4::identity();
        offset.columns[3].x = 0.5f;
        particles.set_emitter_transform(spark_emitter_, offset);
    }
    // Spark is burst-only; started on demand.
    // Fire/smoke sources are placed per-scene by place_particle_sources()
    // during load_scene() — there is no default source at the origin.
}

void ShowcaseApplication::setup_primary_entity(EngineServices& services) {
    primary_entity_idx_    = -1;
    controlled_entity_idx_ = -1;
    int first_skinned_idx  = -1;
    for (std::size_t i = 0; i < scene_manifest_.entities.size(); ++i) {
        const auto& e = scene_manifest_.entities[i];
        if (first_skinned_idx < 0 && e.has_skin) {
            first_skinned_idx = static_cast<int>(i);
        }
        if (controlled_entity_idx_ < 0 && e.player_controlled) {
            controlled_entity_idx_ = static_cast<int>(i);
        }
    }
    // The "primary" entity owns the animation controls, socket, and hero state
    // machine, so it must be the player-controlled character when there is one —
    // not merely the first skinned entity (an environment mesh may also be
    // skinned, e.g. a rigged prop). Fall back to the first skinned entity.
    if (controlled_entity_idx_ >= 0
            && scene_manifest_.entities[static_cast<std::size_t>(controlled_entity_idx_)].has_skin) {
        primary_entity_idx_ = controlled_entity_idx_;
    } else {
        primary_entity_idx_ = first_skinned_idx;
    }

    model_has_skin_    = false;
    animator_          = {};
    anim_clips_.clear();
    anim_clip_names_.clear();
    has_socket_        = false;
    hero_anim_state_   = HeroAnimState::Idle;
    run_clip_index_    = -1;
    jump_clip_index_   = -1;
    running_jump_clip_index_ = -1;
    idle_clip_index_   = -1;

    if (primary_entity_idx_ < 0) { return; }

    auto& inst      = scene_manifest_.entities[static_cast<std::size_t>(primary_entity_idx_)];
    model_has_skin_ = inst.has_skin;
    animator_       = inst.animator;
    anim_clips_      = inst.anim_clips;
    anim_clip_names_ = inst.anim_clip_names;
    anim_playing_   = inst.anim_playing;  // reflects actual post-load playback state

    // Resolve the semantic hero clips by name (order-independent).
    run_clip_index_  = clip_index_by_name("Run");
    jump_clip_index_ = clip_index_by_name("Jump_High");
    running_jump_clip_index_ = clip_index_by_name("RunningJump");
    idle_clip_index_ = clip_index_by_name("Idle");

    // Start the hero in its Idle state with the "Idle" clip looping,
    // independent of the manifest's clip index. We keep it playing (never
    // pause): the AnimatorSystem only fills the joint palette while playing,
    // so a paused animator falls back to the rest pose and corrupts the mesh.
    if (idle_clip_index_ >= 0 && services.animators().animator_valid(animator_)) {
        PlaybackRequest req;
        req.clip      = anim_clips_[static_cast<std::size_t>(idle_clip_index_)]; // "Idle"
        req.loop_mode = LoopMode::Loop;
        req.speed     = anim_speed_;
        services.animators().play(animator_, req);
        anim_playing_      = true;
        active_clip_index_ = idle_clip_index_;
        hero_anim_state_   = HeroAnimState::Idle;
    }

    // Spark socket on the first joint of the primary entity
    if (services.animators().joint_count(animator_) > 0) {
        SocketDesc sd;
        sd.animator    = animator_;
        sd.joint_index = 0;
        sd.semantic_id = "spark_attach";
        socket_     = services.animators().create_socket(sd);
        has_socket_ = services.animators().socket_valid(socket_);
    }
}


// ============================================================
// on_fixed_update
// ============================================================

void ShowcaseApplication::on_fixed_update(const FixedUpdateContext& ctx) {
    if (!services_) { return; }

    // -- Deferred scene switch (requested from the UI) -------
    // Done here (not inside on_imgui) so we never unload GL resources while
    // ImGui is mid-frame building draw data against the current scene.
    if (scene_switch_pending_) {
        scene_switch_pending_ = false;
        const Status s = load_scene(*services_, pending_scene_path_);
        if (!s) {
            std::fprintf(stderr, "[ShowcaseApp] Scene switch failed: %s\n",
                         s.message().c_str());
        }
    }

    auto& input     = services_->input();
    auto& particles = services_->particles();

    // -- Rebuild fire/smoke emitters when UI parameters changed --
    if (fire_needs_rebuild_) {
        rebuild_fire_emitters(*services_);
        fire_needs_rebuild_ = false;
    }
    if (smoke_needs_rebuild_) {
        rebuild_smoke_emitters(*services_);
        smoke_needs_rebuild_ = false;
    }
    const InputSnapshot& snap = input.current_snapshot();

    // -- Exit ------------------------------------------------
    if (snap.key_pressed(KeyCode::Escape)) {
        services_->request_exit();
    }

    // -- Camera reset (back to hero current position) --------
    if (snap.key_pressed(KeyCode::R)) {
        camera_.reset();
        // Prefer entity_root live position; fall back to path start.
        bool found = false;
        for (const auto& inst : scene_manifest_.entities) {
            if (!services_->paths().follower_valid(inst.follower)) { continue; }
            if (services_->scene().entity_valid(inst.entity_root)) {
                camera_.target = services_->scene()
                    .local_transform(inst.entity_root).translation;
                found = true;
            }
            break;
        }
        if (!found) {
            for (const auto& [pname, ph] : scene_manifest_.paths) {
                (void)pname;
                if (!services_->paths().path_valid(ph)) { continue; }
                PathSample s0    = services_->paths().sample_by_distance(ph, 0.0f);
                camera_.target   = s0.position;
                camera_.target.y = std::max(camera_.target.y, 0.0f);
                break;
            }
        }
    }

    // -- Camera look (mouse left drag) -----------------------
    const Vec2 mouse_pos = snap.mouse_position();
    const Vec2 mouse_delta = snap.mouse_delta();

    if (snap.mouse_button_pressed(MouseButton::Left)) {
        left_dragging_ = true;
        prev_mouse_    = mouse_pos;
    }
    if (snap.mouse_button_released(MouseButton::Left)) {
        left_dragging_ = false;
    }
    if (left_dragging_) {
        // Only look when ImGui is not capturing the mouse
#if defined(SHOWCASE_HAS_IMGUI)
        if (!ImGui::GetIO().WantCaptureMouse)
#endif
        {
            // Free-look: rotate about the camera's own position rather than
            // orbiting the target. Pin the eye, then move the target so the
            // view direction changes while the eye stays put in space.
            const Vec3 eye_before = camera_.eye();
            camera_.azimuth   -= mouse_delta.x * 0.008f;
            camera_.elevation += mouse_delta.y * 0.008f;
            camera_.elevation  = clamp(camera_.elevation, -k_half_pi + 0.05f, k_half_pi - 0.05f);
            camera_.target = eye_before - (camera_.eye() - camera_.target);
        }
    }

    // -- Camera pan (mouse right drag) -----------------------
    if (snap.mouse_button_pressed(MouseButton::Right)) {
        right_dragging_ = true;
    }
    if (snap.mouse_button_released(MouseButton::Right)) {
        right_dragging_ = false;
    }
    if (right_dragging_) {
#if defined(SHOWCASE_HAS_IMGUI)
        if (!ImGui::GetIO().WantCaptureMouse)
#endif
        {
            const float pan_scale = camera_.distance * 0.001f;
            camera_.target.x -= mouse_delta.x * pan_scale;
            camera_.target.y += mouse_delta.y * pan_scale;
        }
    }

    // -- Camera zoom (scroll) --------------------------------
    const float scroll = snap.scroll_y();
    if (scroll != 0.0f) {
#if defined(SHOWCASE_HAS_IMGUI)
        if (!ImGui::GetIO().WantCaptureMouse)
#endif
        {
            camera_.distance *= (1.0f - scroll * 0.1f);
            camera_.distance = clamp(camera_.distance, 0.1f, 500.0f);
        }
    }

    // -- WASD target movement --------------------------------
    {
        const float spd = camera_.distance * 0.01f;
        const float az  = camera_.azimuth;
        // W/S move along the full 3D view direction (includes vertical pitch);
        // A/D strafe horizontally.
        const Vec3 forward = camera_.forward();
        const Vec3 right_dir{ std::cos(az), 0.0f, -std::sin(az) };

        if (snap.key_held(KeyCode::W)) { camera_.target = camera_.target + forward * spd; }
        if (snap.key_held(KeyCode::S)) { camera_.target = camera_.target - forward * spd; }
        if (snap.key_held(KeyCode::A)) { camera_.target = camera_.target - right_dir * spd; }
        if (snap.key_held(KeyCode::D)) { camera_.target = camera_.target + right_dir * spd; }
    }

    // -- Player-controlled entity movement (Left / Right) ----
    if (controlled_entity_idx_ >= 0) {
        auto& cinst  = scene_manifest_.entities[
            static_cast<std::size_t>(controlled_entity_idx_)];
        auto& paths  = services_->paths();
        auto& scene  = services_->scene();
        const float dt = static_cast<float>(ctx.delta_seconds);

        const bool move_fwd = snap.key_held(KeyCode::Right);
        const bool move_bwd = snap.key_held(KeyCode::Left);
        const bool has_follower = paths.follower_valid(cinst.follower);

        if (cinst.move_along_x && !has_follower) {
            // Free X-axis locomotion (corridor scenes, no path). Right = forward
            // (+X), Left = backward (-X). The hero always faces its travel
            // direction — it turns 180 degrees to reverse, so it never walks
            // backwards. Z is pinned to 0; movement stays in the X/Y plane.
            if ((move_fwd || move_bwd) && scene.entity_valid(cinst.entity_root)) {
                constexpr float k_move_speed = 6.0f;   // units / second
                // Yaw about +Y to face +X / -X. Assumes the model's forward is
                // +Z; if the ninja ends up running backwards, negate these two.
                constexpr float k_yaw_plus_x  =  k_half_pi;
                constexpr float k_yaw_minus_x = -k_half_pi;
                LocalTransform lt = scene.local_transform(cinst.entity_root);
                lt.translation.x += (move_fwd ? 1.0f : -1.0f) * k_move_speed * dt;
                lt.translation.z  = 0.0f;
                lt.rotation = quat_from_axis_angle(Vec3{0.0f, 1.0f, 0.0f},
                                  move_fwd ? k_yaw_plus_x : k_yaw_minus_x);
                scene.set_local_transform(cinst.entity_root, lt);
            }
        } else if (move_fwd && has_follower) {
            if (!paths.follower_playing(cinst.follower)) {
                paths.play_follower(cinst.follower);
            }
            const FollowerResult fr = paths.update_follower(cinst.follower, dt);
            if (scene.entity_valid(cinst.entity_root)) {
                LocalTransform lt  = scene.local_transform(cinst.entity_root);
                lt.translation     = fr.sample.position;
                lt.translation.y   = std::max(lt.translation.y, 0.0f);
                scene.set_local_transform(cinst.entity_root, lt);
            }
        } else if (move_bwd && paths.follower_valid(cinst.follower)
                             && paths.path_valid(cinst.follower_path)) {
            const float path_len = paths.path_length(cinst.follower_path);
            float dist = paths.follower_distance(cinst.follower)
                         - cinst.follower_speed * dt;
            // wrap for looping paths
            if (dist < 0.0f) { dist += path_len; }
            paths.seek_follower(cinst.follower, dist);
            PathSample s = paths.sample_by_distance(cinst.follower_path, dist);
            if (scene.entity_valid(cinst.entity_root)) {
                LocalTransform lt  = scene.local_transform(cinst.entity_root);
                lt.translation     = s.position;
                lt.translation.y   = std::max(lt.translation.y, 0.0f);
                scene.set_local_transform(cinst.entity_root, lt);
            }
        } else {
            // Neither key held — stop movement
            if (paths.follower_valid(cinst.follower)
                    && paths.follower_playing(cinst.follower)) {
                paths.pause_follower(cinst.follower);
            }
        }

        // Camera follows the hero by its own movement delta (not by snapping the
        // target onto the hero — that would teleport the eye by up to `distance`
        // and throw away the user's free-look angle). Shifting the target by the
        // hero's delta translates the whole rig, preserving framing.
        if (scene.entity_valid(cinst.entity_root)) {
            const Vec3 hero_pos = scene.local_transform(cinst.entity_root).translation;
            if (hero_follow_valid_) {
                camera_.target = camera_.target + (hero_pos - hero_follow_prev_);
            }
            hero_follow_prev_  = hero_pos;
            hero_follow_valid_ = true;
        }

        // Recycle the infinite-corridor segments around the hero's new position.
        update_infinite_corridor();

        // -- Hero animation state machine (Idle / Run / Jump) ----------------
        // Clips are addressed by their resolved indices (run_clip_index_ etc.),
        // looked up by authored name at load — never hard-coded. All states keep
        // the animator PLAYING; we never pause it (a paused animator is skipped
        // by tick_skeletal and reverts to the rest pose, corrupting the mesh).
        if (model_has_skin_ && services_->animators().animator_valid(animator_)
                && run_clip_index_ >= 0 && idle_clip_index_ >= 0) {
            auto& anim = services_->animators();
            const bool is_moving = move_fwd || move_bwd;

            // Smoothly blend into the next clip over `dur` seconds instead of a
            // hard cut, so cycle transitions (Idle<->Run) and jumps ease in/out.
            // Locomotion loops get a longer blend; jumps a snappier one.
            constexpr float k_locomotion_fade = 0.18f;
            constexpr float k_jump_fade        = 0.10f;
            auto fade_to_clip = [&](int idx, LoopMode loop, float dur) {
                CrossFadeRequest cfr;
                cfr.target_clip   = anim_clips_[static_cast<std::size_t>(idx)];
                cfr.fade_duration = dur;
                cfr.loop_mode     = loop;
                cfr.speed         = anim_speed_;
                anim.cross_fade(animator_, cfr);
                anim_playing_      = true;
                active_clip_index_ = idx;
            };

            // Jump (one-shot) takes priority: it interrupts Run/Idle and returns
            // to whichever suits the movement state when the clip finishes.
            // Jumping while moving uses the "RunningJump" clip (a forward leap)
            // when available; a standing jump uses "Jump_High".
            const bool jump_pressed = snap.key_pressed(KeyCode::Space);
            const int  jump_variant = (is_moving && running_jump_clip_index_ >= 0)
                                        ? running_jump_clip_index_ : jump_clip_index_;
            if (jump_pressed && jump_variant >= 0
                    && hero_anim_state_ != HeroAnimState::Jumping) {
                fade_to_clip(jump_variant, LoopMode::Once, k_jump_fade);
                hero_anim_state_ = HeroAnimState::Jumping;
            } else if (hero_anim_state_ == HeroAnimState::Jumping) {
                // While the blend INTO the jump is still running the animator
                // reports CrossFading, not Playing — don't treat that as "done".
                bool jump_done = false;
                const AnimatorState st = anim.state(animator_);
                if (st != AnimatorState::CrossFading) {
                    jump_done = (st != AnimatorState::Playing)
                             || anim.phase(animator_).normalized >= 0.999f;
                }
                if (jump_done) {
                    fade_to_clip(is_moving ? run_clip_index_ : idle_clip_index_,
                                 LoopMode::Loop, k_jump_fade);
                    hero_anim_state_ = is_moving ? HeroAnimState::Running
                                                 : HeroAnimState::Idle;
                }
            } else if (is_moving) {
                if (hero_anim_state_ != HeroAnimState::Running) {
                    fade_to_clip(run_clip_index_, LoopMode::Loop, k_locomotion_fade); // "Run"
                    hero_anim_state_ = HeroAnimState::Running;
                }
            } else {
                if (hero_anim_state_ != HeroAnimState::Idle) {
                    fade_to_clip(idle_clip_index_, LoopMode::Loop, k_locomotion_fade); // "Idle"
                    hero_anim_state_ = HeroAnimState::Idle;
                }
            }
        }
    }

    // -- Animation controls (keyboard) -----------------------
    if (model_has_skin_ && services_->animators().animator_valid(animator_)) {
        auto& anim = services_->animators();

        // Space toggles pause, except when it drives the player hero's jump
        // (handled by the hero state machine above).
        const bool space_is_jump = controlled_entity_idx_ >= 0 && jump_clip_index_ >= 0;
        if (snap.key_pressed(KeyCode::Space) && !space_is_jump) {
            if (anim_playing_) {
                anim.pause(animator_);
                anim_playing_ = false;
            } else {
                anim.resume(animator_);
                anim_playing_ = true;
            }
        }

        // Arrow-key animation controls are debug tools that apply ONLY when no
        // entity is player-controlled. With a controllable hero the arrow keys
        // belong to the hero, so they must not seek or change animation speed.
        if (controlled_entity_idx_ < 0) {
            if (snap.key_pressed(KeyCode::Left))  { anim.seek(animator_, anim.phase(animator_).time - 1.0f); }
            if (snap.key_pressed(KeyCode::Right)) { anim.seek(animator_, anim.phase(animator_).time + 1.0f); }
            if (snap.key_pressed(KeyCode::Up)) {
                anim_speed_ = clamp(anim_speed_ + 0.25f, 0.1f, 4.0f);
                anim.set_speed(animator_, anim_speed_);
            }
            if (snap.key_pressed(KeyCode::Down)) {
                anim_speed_ = clamp(anim_speed_ - 0.25f, 0.1f, 4.0f);
                anim.set_speed(animator_, anim_speed_);
            }
        }

        if (snap.key_pressed(KeyCode::L)) {
            anim_loop_ = (anim_loop_ == LoopMode::Loop) ? LoopMode::Once : LoopMode::Loop;
            if (!anim_clips_.empty()) {
                PlaybackRequest req;
                req.clip      = anim_clips_[static_cast<std::size_t>(active_clip_index_)];
                req.loop_mode = anim_loop_;
                req.speed     = anim_speed_;
                req.start_time = anim.phase(animator_).time;
                anim.play(animator_, req);
            }
        }

        auto switch_clip = [&](int delta) {
            if (anim_clips_.empty()) { return; }
            active_clip_index_ = (active_clip_index_ + delta + static_cast<int>(anim_clips_.size()))
                                  % static_cast<int>(anim_clips_.size());
            PlaybackRequest req;
            req.clip      = anim_clips_[static_cast<std::size_t>(active_clip_index_)];
            req.loop_mode = anim_loop_;
            req.speed     = anim_speed_;
            anim.play(animator_, req);
            anim_playing_ = true;
        };
        if (snap.key_pressed(KeyCode::N)) { switch_clip(+1); }
        if (snap.key_pressed(KeyCode::P)) { switch_clip(-1); }
    }

    // -- Particle controls (keyboard) ------------------------
    if (snap.key_pressed(KeyCode::F)) {
        particles.burst(spark_emitter_, 32);
        if (!particles.is_playing(spark_emitter_)) {
            particles.start(spark_emitter_);
        }
    }

    auto cycle_density = [&](int delta) {
        density_tier_index_ = std::clamp(density_tier_index_ + delta, 0, 2);
        ParticleQualitySettings q;
        switch (density_tier_index_) {
            case 0: q.tier = DensityTier::Full;     break;
            case 1: q.tier = DensityTier::Reduced;  break;
            default: q.tier = DensityTier::Disabled; break;
        }
        particles.apply_quality(q);
    };
    if (snap.key_pressed(KeyCode::Q)) { cycle_density(-1); }
    if (snap.key_pressed(KeyCode::E)) { cycle_density(+1); }

    // -- UI panel toggles ------------------------------------
    if (snap.key_pressed(KeyCode::F1)) { show_diagnostic_   = !show_diagnostic_;   }
    if (snap.key_pressed(KeyCode::F2)) { show_lighting_     = !show_lighting_;     }
    if (snap.key_pressed(KeyCode::F3)) { show_animation_    = !show_animation_;    }
    if (snap.key_pressed(KeyCode::F4)) { show_particles_    = !show_particles_;    }
    if (snap.key_pressed(KeyCode::F5)) { show_render_modes_ = !show_render_modes_; }
    if (snap.key_pressed(KeyCode::F6)) { show_path_debug_   = !show_path_debug_;   }
    if (snap.key_pressed(KeyCode::F7)) { show_scene_panel_  = !show_scene_panel_;  }

    // -- Path follower updates --------------------------------
    {
        auto& paths = services_->paths();
        auto& scene = services_->scene();
        for (auto& inst : scene_manifest_.entities) {
            if (inst.player_controlled) { continue; }  // driven by input, not here
            if (!paths.follower_valid(inst.follower)) { continue; }
            const FollowerResult fr = paths.update_follower(inst.follower, static_cast<float>(ctx.delta_seconds));
            if (scene.entity_valid(inst.entity_root)) {
                LocalTransform lt = scene.local_transform(inst.entity_root);
                lt.translation   = fr.sample.position;
                // Floor constraint: Blender ground plane is Z=0 → engine Y=0.
                // Clamp so the entity never sinks below the floor regardless of
                // minor path-authoring variance.
                lt.translation.y = std::max(lt.translation.y, 0.0f);
                scene.set_local_transform(inst.entity_root, lt);
            }
        }
    }

    // -- Update socket-attached emitter transform ------------
    update_socket_emitter(*services_);

    // -- Cull off-screen torch particle sources --------------
    cull_distant_particle_sources();
}

void ShowcaseApplication::update_socket_emitter(EngineServices& services) {
    if (!has_socket_) { return; }
    const Mat4 socket_xf = services.animators().socket_world_transform(socket_);
    services.particles().set_emitter_transform(spark_emitter_, socket_xf);
}

// ============================================================
// on_frame
// ============================================================

void ShowcaseApplication::on_frame(const FrameContext& ctx) {
    if (!services_) { return; }
    auto& renderer = services_->render();

    // Feed wall-clock time to the renderer for animated shader effects
    // (torch-fire flicker on spot lights).
    renderer.set_time(static_cast<float>(ctx.elapsed_seconds));

    // -- Framerate (real present rate from the engine wall clock) ----
    // elapsed_seconds is monotonic time since start; the per-frame delta is the
    // true frame time. Average over ~0.5 s so the number does not flicker.
    const double dt = ctx.elapsed_seconds - fps_last_elapsed_;
    fps_last_elapsed_ = ctx.elapsed_seconds;
    if (dt > 0.0) {
        fps_accum_time_ += dt;
        ++fps_accum_frames_;
        if (fps_accum_time_ >= 0.5) {
            fps_ = static_cast<float>(fps_accum_frames_ / fps_accum_time_);
            fps_accum_time_   = 0.0;
            fps_accum_frames_ = 0;
        }
    }

    // -- Submit model primitives -----------------------------
    submissions_.clear();
    const float aspect = viewport_h_ > 0
        ? static_cast<float>(viewport_w_) / static_cast<float>(viewport_h_)
        : 16.0f / 9.0f;
    const float fov = renderer.active_camera_fov();

    // -- Submit scene manifest entity primitives -------------
    for (const auto& inst : scene_manifest_.entities) {
        const ModelResource* res = services_->assets().model(inst.model_handle);
        if (!res) { continue; }

        std::vector<Mat4> joint_palette;
        if (inst.has_skin && services_->animators().animator_valid(inst.animator)) {
            auto& anim = services_->animators();
            const std::uint32_t jcount = anim.joint_palette_count(inst.animator);
            const JointPaletteEntry* pal = anim.joint_palette(inst.animator);
            if (pal && jcount > 0) {
                joint_palette.resize(jcount);
                for (std::uint32_t ji = 0; ji < jcount; ++ji) {
                    const JointPaletteEntry& e = pal[ji];
                    joint_palette[ji] = Mat4{
                        Vec4{e.row0.x, e.row1.x, e.row2.x, 0.0f},
                        Vec4{e.row0.y, e.row1.y, e.row2.y, 0.0f},
                        Vec4{e.row0.z, e.row1.z, e.row2.z, 0.0f},
                        Vec4{e.row0.w, e.row1.w, e.row2.w, 1.0f},
                    };
                }
            }
        }

        for (const auto& prim : res->primitives) {
            RenderSubmission sub;
            sub.mesh     = prim.mesh;
            sub.material = prim.material_instance.is_valid()
                            ? prim.material_instance
                            : services_->assets().fallback_material_instance();
            bool have_node_xf = false;
            if (prim.node_index >= 0
                    && static_cast<std::size_t>(prim.node_index) < inst.node_entities.size()
                    && services_->scene().entity_valid(
                           inst.node_entities[static_cast<std::size_t>(prim.node_index)])) {
                sub.transform = services_->scene().world_transform(
                    inst.node_entities[static_cast<std::size_t>(prim.node_index)]);
                have_node_xf = true;
            }
            // World-space bounds for frustum culling.
            //
            // Skinned meshes: leave bounds INVALID (default Aabb) so the culler
            // skips them and always draws the character. A skinned mesh is
            // deformed by its joint palette (and can carry root motion), so the
            // static bind-pose bounds — even transformed by the node — do not
            // track where the mesh actually renders, and pitching the camera
            // would wrongly cull the hero while it is still on screen.
            //
            // Static meshes: map local bounds into world space using the node's
            // full world transform (scale/rotation/translation) — a node may be
            // scaled or offset (e.g. a Blender-exported environment), so shifting
            // by translation alone would leave a mis-placed box.
            Aabb world_bounds;  // default-constructed == invalid => not culled
            if (!inst.has_skin) {
                world_bounds = prim.bounds;
                if (have_node_xf) {
                    world_bounds = aabb_transform(prim.bounds, sub.transform);
                } else if (services_->scene().entity_valid(inst.entity_root)) {
                    const Vec3 off = services_->scene()
                        .local_transform(inst.entity_root).translation;
                    world_bounds = Aabb{world_bounds.min + off, world_bounds.max + off};
                }
            }
            sub.world_bounds  = world_bounds;
            sub.visible       = true;
            sub.joint_palette = joint_palette;
            submissions_.push_back(std::move(sub));
        }
    }

    // -- Bridge particle render data -------------------------
    bridge_particles(*services_);

    // -- Debug overlays --------------------------------------
    services_->render().clear_debug_submissions();
    draw_path_debug(*services_);

    // -- Build render view -----------------------------------
    RenderViewDesc view;
    view.id         = 0;
    view.view       = camera_.view_matrix();
    view.projection = camera_.projection_matrix(fov, aspect);
    view.viewport   = {0.0f, 0.0f,
                       static_cast<float>(viewport_w_),
                       static_cast<float>(viewport_h_)};
    view.clear.clear_color = true;
    view.clear.color       = {0.05f, 0.07f, 0.12f, 1.0f};
    view.clear.clear_depth = true;
    view.include_debug     = show_diagnostic_ || show_path_debug_;
    view.post_profile      = 0;

    renderer.set_render_mode(render_mode_);
    (void)renderer.build_view(view, submissions_);

    // -- UiSystem diagnostic data ----------------------------
    auto& ui = services_->ui();
    ui.populate_particle_health(services_->particles());
}

void ShowcaseApplication::bridge_particles(EngineServices& services) {
    auto& renderer  = services.render();
    auto& particles = services.particles();
    renderer.clear_particle_submissions();

    auto bridge = [&](EmitterHandle h) {
        EmitterRenderData rd = particles.emitter_render_data(h);
        if (rd.count == 0) { return; }
        static_assert(sizeof(ParticleRenderEntry) == sizeof(ParticleInstance),
            "ParticleRenderEntry and ParticleInstance must have the same layout");
        ParticleBatchDesc batch;
        batch.particles              = reinterpret_cast<const ParticleInstance*>(rd.particles);
        batch.count                  = rd.count;
        batch.blend_mode             = rd.blend_mode;
        batch.appearance             = rd.appearance;
        batch.aspect_ratio           = rd.aspect_ratio;
        batch.atlas_cols             = rd.atlas_cols;
        batch.atlas_rows             = rd.atlas_rows;
        batch.soft_depth             = rd.soft_depth;
        batch.emitter_world_transform = rd.world_transform;
        renderer.submit_particle_batch(batch);
    };

    for (const auto& e : fire_emitters_)  { bridge(e); }
    for (const auto& e : smoke_emitters_) { bridge(e); }
    bridge(spark_emitter_);
}

void ShowcaseApplication::draw_path_debug(EngineServices& services) {
    if (!show_path_debug_) { return; }

    auto& paths    = services.paths();
    auto& renderer = services.render();

    constexpr int   k_segs   = 128;
    constexpr Color k_blue = {0.0f, 0.45f, 1.0f, 1.0f};
    constexpr Color k_cyan = {0.0f, 0.90f, 1.0f, 1.0f};

    for (const auto& [name, ph] : scene_manifest_.paths) {
        if (!paths.path_valid(ph)) { continue; }
        const float total = paths.path_length(ph);
        if (total <= 0.0f) { continue; }

        const float tick_len = total / static_cast<float>(k_segs) * 0.5f;
        PathSample prev = paths.sample_by_distance(ph, 0.0f);
        for (int i = 1; i <= k_segs; ++i) {
            const float d    = total * (static_cast<float>(i) / k_segs);
            const PathSample curr = paths.sample_by_distance(ph, d);
            renderer.submit_debug_line(prev.position, curr.position, k_blue);
            if (i % 8 == 0) {
                const Vec3 tip = prev.position + prev.tangent * tick_len;
                renderer.submit_debug_line(prev.position, tip, k_cyan);
            }
            prev = curr;
        }
    }
}

// ============================================================
// on_imgui
// ============================================================

void ShowcaseApplication::on_imgui() noexcept {
    if (!services_) { return; }

#if defined(SHOWCASE_HAS_IMGUI)
    if (!imgui_initialized_) { return; }

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    draw_axis_labels();

    imgui_scene_panel(*services_);
    imgui_render_mode_panel(*services_);
    imgui_lighting_panel(*services_);
    imgui_animation_panel(*services_);
    imgui_particle_panel(*services_);
    imgui_diagnostic_panel(*services_);

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
#endif
}

#if defined(SHOWCASE_HAS_IMGUI)

void ShowcaseApplication::draw_axis_labels() {
    if (!imgui_initialized_ || !services_) { return; }

    const float aspect = viewport_h_ > 0
        ? static_cast<float>(viewport_w_) / static_cast<float>(viewport_h_)
        : 16.0f / 9.0f;
    const float fov = services_->render().active_camera_fov();
    // Same view-projection the engine uses to draw the colored axis lines.
    const Mat4 vp = camera_.projection_matrix(fov, aspect) * camera_.view_matrix();

    const ImGuiIO& io = ImGui::GetIO();
    const float sw = io.DisplaySize.x;
    const float sh = io.DisplaySize.y;

    struct AxisLabel { Vec3 pos; const char* text; ImU32 color; };
    const float k_tip = 10.5f;  // just past the 10-unit axis lines
    const AxisLabel labels[] = {
        { {k_tip, 0.0f, 0.0f}, "X", IM_COL32(217,  38,  38, 255) },  // red
        { {0.0f, k_tip, 0.0f}, "Y", IM_COL32( 38, 191,  38, 255) },  // green
        { {0.0f, 0.0f, k_tip}, "Z", IM_COL32( 38,  89, 230, 255) },  // blue
    };

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    for (const auto& L : labels) {
        const Vec4 clip = vp * Vec4{L.pos.x, L.pos.y, L.pos.z, 1.0f};
        if (clip.w <= 1e-4f) { continue; }  // behind the camera
        const float ndc_x = clip.x / clip.w;
        const float ndc_y = clip.y / clip.w;
        const ImVec2 screen{ (ndc_x * 0.5f + 0.5f) * sw,
                             (1.0f - (ndc_y * 0.5f + 0.5f)) * sh };
        // Black drop-shadow first for legibility over any background.
        dl->AddText(ImVec2{screen.x + 1.0f, screen.y + 1.0f}, IM_COL32(0, 0, 0, 210), L.text);
        dl->AddText(screen, L.color, L.text);
    }
}

void ShowcaseApplication::imgui_scene_panel(EngineServices& /*services*/) {
    if (!show_scene_panel_) { return; }
    ImGui::SetNextWindowSize({320, 0}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos({10, 320}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Scene [F7]", &show_scene_panel_)) { ImGui::End(); return; }

    const auto& scenes = scene_registry_.scenes;
    if (scenes.empty()) {
        ImGui::TextDisabled("No scenes registered in game.cfg");
        ImGui::End();
        return;
    }

    const char* current = (current_scene_idx_ >= 0
            && current_scene_idx_ < static_cast<int>(scenes.size()))
        ? scenes[static_cast<std::size_t>(current_scene_idx_)].name.c_str()
        : "(unknown)";

    if (ImGui::BeginCombo("Active scene", current)) {
        for (int i = 0; i < static_cast<int>(scenes.size()); ++i) {
            const bool selected = (i == current_scene_idx_);
            if (ImGui::Selectable(scenes[static_cast<std::size_t>(i)].name.c_str(), selected)
                    && i != current_scene_idx_ && !scene_switch_pending_) {
                // Defer the actual load to on_fixed_update (safe teardown point).
                scene_switch_pending_ = true;
                pending_scene_path_   = scenes[static_cast<std::size_t>(i)].path;
            }
            if (selected) { ImGui::SetItemDefaultFocus(); }
        }
        ImGui::EndCombo();
    }

    if (scene_switch_pending_) {
        ImGui::TextColored({1.0f, 0.8f, 0.2f, 1.0f}, "Loading...");
    }

    ImGui::End();
}

void ShowcaseApplication::imgui_render_mode_panel(EngineServices& /*services*/) {
    if (!show_render_modes_) { return; }
    ImGui::SetNextWindowSize({320, 0}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos({10, 10}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Render Mode [F5]", &show_render_modes_)) { ImGui::End(); return; }

    static const char* const k_modes[] = {
        "Wireframe",
        "Solid (Lambert grey)",
        "Textured (no lighting)",
        "Full PBR",
    };
    ImGui::Combo("Mode", &render_mode_, k_modes, 4);

    ImGui::Separator();
    ImGui::TextUnformatted("Debug Overlays");
    ImGui::Checkbox("Show path curves [F6]", &show_path_debug_);
    if (show_path_debug_ && !scene_manifest_.paths.empty()) {
        ImGui::Indent();
        for (const auto& [name, ph] : scene_manifest_.paths) {
            (void)ph;
            ImGui::BulletText("%s", name.c_str());
        }
        ImGui::Unindent();
    }

    ImGui::End();
}

void ShowcaseApplication::imgui_lighting_panel(EngineServices& services) {
    if (!show_lighting_) { return; }

    ImGui::SetNextWindowPos({10.0f, 10.0f}, ImGuiCond_Once);
    ImGui::SetNextWindowSize({300.0f, 340.0f}, ImGuiCond_Once);
    if (!ImGui::Begin("Lighting [F2]", &show_lighting_)) { ImGui::End(); return; }

    bool dirty = false;
    float dir[3]{dir_light_.direction.x, dir_light_.direction.y, dir_light_.direction.z};
    if (ImGui::SliderFloat3("Direction", dir, -1.0f, 1.0f)) {
        dir_light_.direction = {dir[0], dir[1], dir[2]};
        refresh_light_position();     // keep the source point in sync
        dirty = true;
    }

    // World-space light source position. A directional light is positionless
    // (at infinity), so this is a virtual source point: the light shines from
    // here toward the scene origin. Editing it updates the direction.
    float pos[3]{dir_light_pos_.x, dir_light_pos_.y, dir_light_pos_.z};
    if (ImGui::DragFloat3("Position", pos, 0.1f)) {
        dir_light_pos_ = {pos[0], pos[1], pos[2]};
        const Vec3 to_origin = Vec3{0.0f, 0.0f, 0.0f} - dir_light_pos_;
        if (to_origin.length() > 1e-4f) {
            dir_light_.direction = normalize(to_origin);
            dir_light_distance_  = dir_light_pos_.length();
            dirty = true;
        }
    }
    ImGui::TextDisabled("(shines from Position toward origin)");

    dirty |= ImGui::SliderFloat("Intensity", &dir_light_.intensity, 0.0f, 10.0f);
    float col[3]{dir_light_.color.r, dir_light_.color.g, dir_light_.color.b};
    if (ImGui::ColorEdit3("Light Color", col)) {
        dir_light_.color = {col[0], col[1], col[2], 1.0f};
        dirty = true;
    }
    if (dirty) { services.render().set_directional_light(dir_light_); }

    ImGui::Separator();
    bool amb_dirty = false;
    amb_dirty |= ImGui::SliderFloat("Ambient Intensity", &amb_light_.intensity, 0.0f, 2.0f);
    float acol[3]{amb_light_.color.r, amb_light_.color.g, amb_light_.color.b};
    if (ImGui::ColorEdit3("Ambient Color", acol)) {
        amb_light_.color = {acol[0], acol[1], acol[2], 1.0f};
        amb_dirty = true;
    }
    if (amb_dirty) { services.render().set_ambient_light(amb_light_); }

    // -- Punctual lights: spot + point (KHR_lights_punctual) ---
    ImGui::Separator();
    ImGui::Text("Punctual Lights: %zu / %u", spot_lights_.size(), kMaxSpotLights);
    ImGui::SameLine();
    if (ImGui::SmallButton("Add Spot") && spot_lights_.size() < kMaxSpotLights) {
        SpotLight s;
        s.position   = camera_.target;   // drop it where the camera is looking
        s.intensity  = 25.0f;
        spot_lights_.push_back(s);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Add Point") && spot_lights_.size() < kMaxSpotLights) {
        SpotLight s;
        s.position   = camera_.target;
        s.intensity  = 25.0f;
        s.inner_cone = k_pi;   // omnidirectional sentinel
        s.outer_cone = k_pi;
        spot_lights_.push_back(s);
    }
    bool spot_dirty = false;
    int  remove_idx = -1;
    for (std::size_t i = 0; i < spot_lights_.size(); ++i) {
        SpotLight& s = spot_lights_[i];
        // Outer cone at (near) 180 deg marks an omnidirectional point light.
        const bool is_point = s.outer_cone >= k_pi - 0.01f;
        ImGui::PushID(static_cast<int>(i));
        char hdr[40];
        std::snprintf(hdr, sizeof(hdr), "%s %zu", is_point ? "Point" : "Spot", i);
        if (ImGui::TreeNode(hdr)) {
            spot_dirty |= ImGui::SliderFloat("Intensity", &s.intensity, 0.0f, 2000.0f,
                                             "%.0f", ImGuiSliderFlags_Logarithmic);
            float sp[3]{s.position.x, s.position.y, s.position.z};
            if (ImGui::DragFloat3("Position", sp, 0.1f)) {
                s.position = {sp[0], sp[1], sp[2]}; spot_dirty = true;
            }
            float scol[3]{s.color.r, s.color.g, s.color.b};
            if (ImGui::ColorEdit3("Color", scol)) {
                s.color = {scol[0], scol[1], scol[2], 1.0f}; spot_dirty = true;
            }
            if (is_point) {
                ImGui::TextDisabled("(omnidirectional point light)");
            } else {
                // Spot only: direction + cone.
                float sd[3]{s.direction.x, s.direction.y, s.direction.z};
                if (ImGui::SliderFloat3("Direction", sd, -1.0f, 1.0f)) {
                    s.direction = {sd[0], sd[1], sd[2]}; spot_dirty = true;
                }
                float inner_deg = s.inner_cone * k_rad_to_deg;
                float outer_deg = s.outer_cone * k_rad_to_deg;
                if (ImGui::SliderFloat("Inner Cone (deg)", &inner_deg, 0.0f, 89.0f)) {
                    s.inner_cone = inner_deg * k_deg_to_rad; spot_dirty = true;
                }
                if (ImGui::SliderFloat("Outer Cone (deg)", &outer_deg, 0.0f, 90.0f)) {
                    s.outer_cone = outer_deg * k_deg_to_rad; spot_dirty = true;
                }
                if (s.inner_cone > s.outer_cone) { s.inner_cone = s.outer_cone; }
            }
            spot_dirty |= ImGui::SliderFloat("Range (0=inf)", &s.range, 0.0f, 200.0f);
            if (ImGui::SmallButton("Remove")) { remove_idx = static_cast<int>(i); }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    if (remove_idx >= 0) {
        spot_lights_.erase(spot_lights_.begin() + remove_idx);
        spot_dirty = true;
    }
    if (ImGui::SliderFloat("Torch flicker", &spot_flicker_, 0.0f, 1.0f)) {
        services.render().set_spot_flicker(spot_flicker_);
    }
    ImGui::TextDisabled("(punctual lights shade in Full PBR mode only)");
    if (spot_dirty) { services.render().set_spot_lights(spot_lights_); }

    ImGui::Separator();
    float fov_deg = services.render().active_camera_fov() * k_rad_to_deg;
    if (ImGui::SliderFloat("Camera FOV", &fov_deg, 20.0f, 120.0f)) {
        services.render().set_active_camera_fov(fov_deg * k_deg_to_rad);
    }

    ImGui::Separator();
    bool pp_dirty = false;
    pp_dirty |= ImGui::Checkbox("Tonemap", &post_profile_.tonemap);
    pp_dirty |= ImGui::SliderFloat("Exposure", &post_profile_.exposure, 0.1f, 5.0f);
    pp_dirty |= ImGui::Checkbox("FXAA", &post_profile_.fxaa);
    pp_dirty |= ImGui::Checkbox("Bloom", &post_profile_.bloom.enabled);
    if (post_profile_.bloom.enabled) {
        pp_dirty |= ImGui::SliderFloat("Bloom Threshold", &post_profile_.bloom.threshold, 0.0f, 2.0f);
        pp_dirty |= ImGui::SliderFloat("Bloom Intensity", &post_profile_.bloom.intensity, 0.0f, 2.0f);
    }
    if (pp_dirty) { services.render().set_post_profile(0, post_profile_); }

    // -- Fog ---------------------------------------------------
    ImGui::Separator();
    ImGui::TextUnformatted("Fog");
    bool fog_dirty = false;
    fog_dirty |= ImGui::Checkbox("Enable Fog", &post_profile_.fog.enabled);
    if (post_profile_.fog.enabled) {
        float fog_col[3]{post_profile_.fog.color.r, post_profile_.fog.color.g, post_profile_.fog.color.b};
        if (ImGui::ColorEdit3("Fog Color", fog_col)) {
            post_profile_.fog.color = {fog_col[0], fog_col[1], fog_col[2], 1.0f};
            fog_dirty = true;
        }
        fog_dirty |= ImGui::SliderFloat("Fog Density", &post_profile_.fog.density, 0.0f, 0.5f);
        fog_dirty |= ImGui::SliderFloat("Fog Start",   &post_profile_.fog.start,   0.0f,  50.0f);
        fog_dirty |= ImGui::SliderFloat("Fog End",     &post_profile_.fog.end,     1.0f, 500.0f);
    }
    if (fog_dirty) { services.render().set_post_profile(0, post_profile_); }

    ImGui::End();
}

void ShowcaseApplication::imgui_animation_panel(EngineServices& services) {
    if (!show_animation_) { return; }
    if (!model_has_skin_ || anim_clips_.empty()) { return; }

    ImGui::SetNextWindowPos({10.0f, 240.0f}, ImGuiCond_Once);
    ImGui::SetNextWindowSize({300.0f, 200.0f}, ImGuiCond_Once);
    if (!ImGui::Begin("Animation [F3]", &show_animation_)) { ImGui::End(); return; }

    auto& anim = services.animators();
    const AnimatorPhase phase = anim.phase(animator_);
    const float duration = anim.clip_duration(anim_clips_[static_cast<std::size_t>(active_clip_index_)]);

    // Clip selector
    if (ImGui::BeginCombo("Clip", std::to_string(active_clip_index_).c_str())) {
        for (int i = 0; i < static_cast<int>(anim_clips_.size()); ++i) {
            const bool selected = (i == active_clip_index_);
            if (ImGui::Selectable(std::to_string(i).c_str(), selected)) {
                active_clip_index_ = i;
                PlaybackRequest req;
                req.clip      = anim_clips_[static_cast<std::size_t>(i)];
                req.loop_mode = anim_loop_;
                req.speed     = anim_speed_;
                anim.play(animator_, req);
                anim_playing_ = true;
            }
            if (selected) { ImGui::SetItemDefaultFocus(); }
        }
        ImGui::EndCombo();
    }

    // Timeline seek
    float t = phase.time;
    if (ImGui::SliderFloat("Time", &t, 0.0f, duration > 0.0f ? duration : 1.0f)) {
        anim.seek(animator_, t);
    }
    ImGui::Text("Normalised: %.2f  Loop: %u", phase.normalized, phase.loop_count);

    // Playback controls
    if (ImGui::Button(anim_playing_ ? "Pause" : "Play")) {
        if (anim_playing_) { anim.pause(animator_); anim_playing_ = false; }
        else               { anim.resume(animator_); anim_playing_ = true; }
    }
    ImGui::SameLine();
    if (ImGui::Button("Restart")) { anim.restart(animator_); anim_playing_ = true; }

    // Speed
    if (ImGui::SliderFloat("Speed", &anim_speed_, 0.1f, 4.0f)) {
        anim.set_speed(animator_, anim_speed_);
    }

    // Loop mode
    const char* loop_names[] = {"Once", "Loop", "PingPong"};
    int loop_idx = static_cast<int>(anim_loop_);
    if (ImGui::Combo("Loop Mode", &loop_idx, loop_names, 3)) {
        anim_loop_ = static_cast<LoopMode>(loop_idx);
        PlaybackRequest req;
        req.clip      = anim_clips_[static_cast<std::size_t>(active_clip_index_)];
        req.loop_mode = anim_loop_;
        req.speed     = anim_speed_;
        req.start_time = phase.time;
        anim.play(animator_, req);
    }

    // Cross-fade button
    if (anim_clips_.size() > 1) {
        if (ImGui::Button("Cross-fade to next")) {
            const int next = (active_clip_index_ + 1) % static_cast<int>(anim_clips_.size());
            CrossFadeRequest cfr;
            cfr.target_clip   = anim_clips_[static_cast<std::size_t>(next)];
            cfr.fade_duration = 0.4f;
            cfr.loop_mode     = anim_loop_;
            cfr.speed         = anim_speed_;
            anim.cross_fade(animator_, cfr);
            active_clip_index_ = next;
            anim_playing_ = true;
        }
    }

    ImGui::End();
}

void ShowcaseApplication::imgui_particle_panel(EngineServices& services) {
    if (!show_particles_) { return; }

    ImGui::SetNextWindowPos({10.0f, 450.0f}, ImGuiCond_Once);
    ImGui::SetNextWindowSize({300.0f, 370.0f}, ImGuiCond_Once);
    if (!ImGui::Begin("Particles [F4]", &show_particles_)) { ImGui::End(); return; }

    auto& particles = services.particles();

    // -- Fire --------------------------------------------------
    ImGui::Separator();
    ImGui::TextUnformatted("Fire");
    ImGui::SliderFloat("Intensity##fire", &fire_intensity_, 0.0f, 3.0f);
    if (ImGui::IsItemDeactivatedAfterEdit()) { fire_needs_rebuild_ = true; }

    // -- Smoke -------------------------------------------------
    ImGui::Separator();
    ImGui::TextUnformatted("Smoke");
    ImGui::SliderFloat("Density##smoke", &smoke_density_, 0.0f, 3.0f);
    if (ImGui::IsItemDeactivatedAfterEdit()) { smoke_needs_rebuild_ = true; }

    // -- Sparks ------------------------------------------------
    ImGui::Separator();
    ImGui::TextUnformatted("Sparks");
    if (ImGui::Button("Burst (F)")) {
        particles.burst(spark_emitter_, 48);
        if (!particles.is_playing(spark_emitter_)) {
            particles.start(spark_emitter_);
        }
    }

    // -- Global quality ----------------------------------------
    ImGui::Separator();
    ImGui::TextUnformatted("Quality");

    const char* tier_names[] = {"Full", "Reduced", "Disabled"};
    if (ImGui::Combo("Density Tier", &density_tier_index_, tier_names, 3)) {
        ParticleQualitySettings q;
        switch (density_tier_index_) {
            case 0: q.tier = DensityTier::Full;     break;
            case 1: q.tier = DensityTier::Reduced;  break;
            default: q.tier = DensityTier::Disabled; break;
        }
        particles.apply_quality(q);
    }

    const ParticleQualitySettings cur_q = particles.quality();
    float rate_scale = cur_q.rate_scale;
    if (ImGui::SliderFloat("Rate Scale", &rate_scale, 0.0f, 2.0f)) {
        ParticleQualitySettings q = cur_q;
        q.rate_scale = rate_scale;
        particles.apply_quality(q);
    }
    bool disable_deco = cur_q.disable_decorative;
    if (ImGui::Checkbox("Disable Decorative", &disable_deco)) {
        ParticleQualitySettings q = cur_q;
        q.disable_decorative = disable_deco;
        particles.apply_quality(q);
    }

    // -- Live counts -------------------------------------------
    ImGui::Separator();
    const ParticleDiagnostics diag = particles.diagnostics();
    ImGui::Text("Total live: %u  Active emitters: %u", diag.live_particles, diag.active_emitters);
    unsigned fire_live = 0, smoke_live = 0;
    for (const auto& e : fire_emitters_)  { fire_live  += particles.emitter_live_count(e); }
    for (const auto& e : smoke_emitters_) { smoke_live += particles.emitter_live_count(e); }
    ImGui::Text("Sources: %zu  Fire: %u  Smoke: %u",
        particle_source_positions_.size(), fire_live, smoke_live);

    ImGui::End();
}

void ShowcaseApplication::imgui_diagnostic_panel(EngineServices& services) {
    if (!show_diagnostic_) { return; }

    // Pin to the top-right corner using ImGui's *logical* display size (not the
    // framebuffer pixel size viewport_w_, which is 2x on HiDPI and would push
    // the panel off-screen on resize). Clamp so it can never go off the left.
    const float panel_w = 310.0f;
    const float disp_w  = ImGui::GetIO().DisplaySize.x;
    ImGui::SetNextWindowPos({std::max(0.0f, disp_w - panel_w - 10.0f), 10.0f},
                            ImGuiCond_Always);
    ImGui::SetNextWindowSize({panel_w, 360.0f}, ImGuiCond_FirstUseEver);
    // NoCollapse removed so the panel can be minimized via the title-bar arrow.
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
    if (!ImGui::Begin("Diagnostics [F1]", &show_diagnostic_, flags)) { ImGui::End(); return; }

    // Framerate — measured from the engine's monotonic clock (see on_frame),
    // so it reflects the real present rate rather than ImGui's internal timing.
    const float ms = (fps_ > 0.0f) ? 1000.0f / fps_ : 0.0f;
    ImGui::Text("Framerate: %.1f FPS (%.2f ms/frame)", fps_, ms);

    ImGui::Separator();

    // Render counters
    const RenderCounters& rc = services.render().counters();
    ImGui::Text("Views: %u  Submitted: %u  Drawn: %u", rc.views, rc.submitted, rc.drawn);
    ImGui::Text("Draw calls: %u  Triangles: %u", rc.draw_calls, rc.triangles);
    ImGui::Text("Particle batches: %u  Instances: %u", rc.particle_batches, rc.particle_instances);
    ImGui::Text("Debug lines: %u  Spheres: %u", rc.debug_lines, rc.debug_spheres);

    ImGui::Separator();
    ImGui::TextUnformatted("Debug Overlays");
    ImGui::Checkbox("Show hero path [F6]", &show_path_debug_);

    ImGui::Separator();

    // Particle health from UiSystem
    const UiSystem& ui = services.ui();
    ImGui::Text("UiSystem subsystems: %u", ui.subsystem_count());
    ImGui::Text("Residency entries: %u", ui.residency_count());

    ImGui::Separator();

    // Quality
    const QualitySettings& qs = services.render().active_quality();
    const char* preset_str = "Unknown";
    switch (qs.preset) {
        case QualityPreset::PortableBaseline: preset_str = "PortableBaseline"; break;
        case QualityPreset::Low:              preset_str = "Low";  break;
        case QualityPreset::Standard:         preset_str = "Standard"; break;
        case QualityPreset::High:             preset_str = "High"; break;
    }
    ImGui::Text("Quality: %s  Scale: %.2f", preset_str, qs.render_scale);

    ImGui::Separator();

    // Manifest state
    if (scene_manifest_.valid) {
        ImGui::TextColored({0.3f, 1.0f, 0.3f, 1.0f}, "Manifest: OK  entities: %zu  paths: %zu  assets: %zu",
            scene_manifest_.entities.size(),
            scene_manifest_.paths.size(),
            scene_manifest_.assets.size());
    } else {
        ImGui::TextColored({1.0f, 0.3f, 0.3f, 1.0f}, "Manifest: %s", scene_manifest_.error.c_str());
    }
    if (model_has_skin_) {
        ImGui::Text("Primary entity: clips %u  socket: %s",
            static_cast<unsigned>(anim_clips_.size()), has_socket_ ? "yes" : "no");
    }

    // Embedded (glTF KHR_lights_punctual) lights + engine support status
    if (!scene_manifest_.embedded_lights.empty()) {
        ImGui::Separator();
        ImGui::Text("Embedded lights: %zu",
            scene_manifest_.embedded_lights.size());
        for (const auto& L : scene_manifest_.embedded_lights) {
            const char* type = (L.type == ModelLight::Type::Directional) ? "Directional"
                             : (L.type == ModelLight::Type::Point)       ? "Point"
                                                                         : "Spot";
            if (L.engine_supported) {
                ImGui::TextColored({0.3f, 1.0f, 0.3f, 1.0f},
                    "  %s '%s': supported", type, L.name.c_str());
            } else {
                ImGui::TextColored({1.0f, 0.7f, 0.2f, 1.0f},
                    "  %s '%s': not shaded (directional-only renderer)",
                    type, L.name.c_str());
            }
        }
    }
    // Per-path lengths
    for (const auto& [name, ph] : scene_manifest_.paths) {
        if (services.paths().path_valid(ph)) {
            ImGui::Text("%s: %.1f m", name.c_str(), services.paths().path_length(ph));
        }
    }

    ImGui::Separator();

    // Camera
    const Vec3 eye = camera_.eye();
    ImGui::Text("Camera: (%.1f, %.1f, %.1f)", eye.x, eye.y, eye.z);
    ImGui::Text("Target: (%.1f, %.1f, %.1f)", camera_.target.x, camera_.target.y, camera_.target.z);

    ImGui::End();
}

#endif  // SHOWCASE_HAS_IMGUI

// ============================================================
// on_resize
// ============================================================

void ShowcaseApplication::on_resize(int width, int height) noexcept {
    viewport_w_ = width  > 0 ? width  : 1;
    viewport_h_ = height > 0 ? height : 1;
}

// ============================================================
// on_shutdown
// ============================================================

void ShowcaseApplication::on_shutdown() noexcept {
#if defined(SHOWCASE_HAS_IMGUI)
    if (imgui_initialized_) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        imgui_initialized_ = false;
    }
#endif

    if (services_) {
        auto& particles = services_->particles();

        auto safe_destroy = [&](EmitterHandle& e, EmitterResourceHandle& r) {
            if (particles.emitter_valid(e))  { particles.destroy_emitter(e);          e = {}; }
            if (particles.resource_valid(r)) { particles.release_emitter_resource(r); r = {}; }
        };
        for (auto& e : fire_emitters_)  { if (particles.emitter_valid(e))  { particles.destroy_emitter(e); } }
        for (auto& r : fire_resources_) { if (particles.resource_valid(r)) { particles.release_emitter_resource(r); } }
        for (auto& e : smoke_emitters_)  { if (particles.emitter_valid(e))  { particles.destroy_emitter(e); } }
        for (auto& r : smoke_resources_) { if (particles.resource_valid(r)) { particles.release_emitter_resource(r); } }
        fire_emitters_.clear();  fire_resources_.clear();
        smoke_emitters_.clear(); smoke_resources_.clear();
        safe_destroy(spark_emitter_, spark_res_);

        // Socket must be destroyed before loader_.unload() destroys the animator
        if (has_socket_) {
            auto& anim = services_->animators();
            if (anim.socket_valid(socket_)) {
                anim.destroy_socket(socket_);
            }
            has_socket_ = false;
        }

        loader_.unload(scene_manifest_, *services_);
    }

    services_ = nullptr;
}

// ============================================================
// main
// ============================================================

namespace {

struct Args {
    std::string scene_path;   // overrides game.cfg startup_scene
    bool hidden{false};
    bool no_vsync{false};
    std::uint64_t max_frames{0};
    bool help{false};
    bool error{false};
};

Args parse_args(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg{argv[i]};
        if (arg == "--hidden")    { a.hidden = true; }
        else if (arg == "--no-vsync") { a.no_vsync = true; }
        else if (arg == "--scene") {
            if (i + 1 < argc) { a.scene_path = argv[++i]; }
            else { a.error = true; }
        } else if (arg == "--frames") {
            if (i + 1 < argc) { a.max_frames = static_cast<std::uint64_t>(std::stoll(argv[++i])); }
            else { a.error = true; }
        } else if (arg == "--help") {
            a.help = true;
        } else {
            std::fprintf(stderr, "Unknown argument: %s\n", argv[i]);
            a.error = true;
        }
    }
    return a;
}

}  // namespace

int main(int argc, char** argv) {
    const Args args = parse_args(argc, argv);

    if (args.help) {
        std::puts("engine_showcase [--scene <path.json>] [--hidden] [--no-vsync] [--frames N]");
        return 0;
    }
    if (args.error) { return 2; }

    // The app reads its scene registry from game.cfg; --scene overrides the
    // startup scene. Both are resolved inside on_initialize.
    const std::string config_path = "apps/engine_showcase/game.cfg";

    EngineConfig config;
    config.application_name = "MGL3D Engine Showcase";
    config.display_width    = 1280;
    config.display_height   = 720;
    config.window_visible   = !args.hidden;
    config.vertical_sync    = !args.no_vsync;
    config.maximum_frames   = args.max_frames;
    config.clear_color      = {0.22f, 0.22f, 0.22f, 1.0f};  // Blender-style light grey

#if defined(__EMSCRIPTEN__)
    static ShowcaseApplication application{config_path, args.scene_path};
    static Engine engine;
#else
    ShowcaseApplication application{config_path, args.scene_path};
    Engine engine;
#endif

    const Status status = engine.initialize(application, config);
    if (!status) {
        std::fprintf(stderr, "Engine initialization failed: %s\n", status.message().c_str());
        return 1;
    }
    return engine.run();
}
