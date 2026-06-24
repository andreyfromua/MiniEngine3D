// ============================================================
// engine_showcase — Interactive Engine Showcase Application (E6)
//
// Demonstrates the full engine feature surface through public
// APIs only: model loading, skeletal animation, PBR lighting,
// particle effects with socket attachment, material/quality
// control, and live diagnostics.
//
// Controls:
//   Mouse drag (left)  — orbit camera
//   Mouse drag (right) — pan target
//   Mouse scroll       — zoom
//   WASD               — move camera target
//   Space              — play / pause animation
//   Left / Right arrow — seek animation ±1 s
//   Up / Down arrow    — speed +/- 0.25
//   L                  — toggle loop mode
//   N / P              — next / previous clip
//   F                  — fire particle burst
//   Q / E              — decrease / increase density tier
//   F1                 — toggle diagnostic overlay
//   F2                 — toggle lighting panel
//   F3                 — toggle animation panel
//   F4                 — toggle particle panel
//   R                  — reset camera
//   Escape             — exit
// ============================================================

#include <mgl3d/mgl3d.hpp>

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#if defined(MGL3D_SHOWCASE_IMGUI) && !defined(MGL3D_PLATFORM_WEB)
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#define SHOWCASE_HAS_IMGUI 1
#endif

using namespace mgl3d;

// ============================================================
// Particle preset helpers
// ============================================================

static EmitterResourceDesc make_fire_preset() {
    EmitterResourceDesc d;
    d.emission_modes   = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate    = 55.0f;
    d.spawn_shape.type = SpawnShape::Circle;
    d.spawn_shape.radius = 0.12f;
    d.lifetime         = {0.45f, 1.0f};
    d.speed            = {0.8f, 1.8f};
    d.direction        = {0.0f, 1.0f, 0.0f};
    d.spread_angle     = 0.32f;
    d.acceleration     = {0.0f, 0.9f, 0.0f};
    d.turbulence_strength = 0.8f;
    d.turbulence_frequency = 7.0f;
    d.initial_size     = {0.16f, 0.30f};
    d.end_size_scale   = 0.28f;
    d.fade_in_fraction = 0.08f;
    d.color_start      = Color{1.0f, 0.88f, 0.28f, 1.0f};
    d.color_end        = Color{0.75f, 0.05f, 0.0f, 0.0f};
    d.opacity_start    = {0.85f, 1.0f};
    d.opacity_end      = {0.0f, 0.0f};
    d.rotation_initial = {-0.3f, 0.3f};
    d.angular_velocity = {-1.2f, 1.2f};
    d.max_particles    = 256;
    d.blend_mode       = ParticleBlend::Additive;
    d.appearance       = ParticleAppearance::Flame;
    d.aspect_ratio     = 0.62f;
    d.readability      = ReadabilityTier::Decorative;
    return d;
}

static EmitterResourceDesc make_ambient_smoke_preset() {
    EmitterResourceDesc d;
    d.emission_modes   = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate    = 9.0f;
    d.spawn_shape.type = SpawnShape::Sphere;
    d.spawn_shape.radius = 0.12f;
    d.lifetime         = {2.8f, 4.6f};
    d.speed            = {0.25f, 0.55f};
    d.direction        = {0.0f, 1.0f, 0.0f};
    d.spread_angle     = 0.55f;
    d.acceleration     = {0.0f, 0.12f, 0.0f};
    d.drag             = {0.08f, 0.22f};
    d.turbulence_strength = 0.22f;
    d.turbulence_frequency = 1.7f;
    d.initial_size     = {0.22f, 0.42f};
    d.end_size_scale   = 3.2f;
    d.fade_in_fraction = 0.16f;
    d.color_start      = Color{0.22f, 0.20f, 0.18f, 1.0f};
    d.color_end        = Color{0.48f, 0.49f, 0.50f, 1.0f};
    d.opacity_start    = {0.32f, 0.46f};
    d.opacity_end      = {0.0f, 0.0f};
    d.rotation_initial = {0.0f, 6.2831853f};
    d.angular_velocity = {-0.35f, 0.35f};
    d.max_particles    = 96;
    d.blend_mode       = ParticleBlend::PremultipliedAlpha;
    d.appearance       = ParticleAppearance::Smoke;
    d.readability      = ReadabilityTier::Decorative;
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
};

// ============================================================
// ShowcaseApplication
// ============================================================

class ShowcaseApplication final : public Application {
public:
    explicit ShowcaseApplication(std::string model_path)
        : model_path_(std::move(model_path)) {}

    // -- Application interface ----------------------------------

    Status on_initialize(EngineServices& services) override;
    void   on_fixed_update(const FixedUpdateContext& ctx) override;
    void   on_frame(const FrameContext& ctx) override;
    void   on_imgui() noexcept override;
    void   on_resize(int width, int height) noexcept override;
    void   on_shutdown() noexcept override;

private:
    // -- Helpers ------------------------------------------------
    void load_model(EngineServices& services);
    void setup_particles(EngineServices& services);
    void setup_lighting(EngineServices& services);
    void setup_shaders(EngineServices& services);
    void bridge_particles(EngineServices& services);
    void update_socket_emitter(EngineServices& services);

#if defined(SHOWCASE_HAS_IMGUI)
    void imgui_lighting_panel(EngineServices& services);
    void imgui_animation_panel(EngineServices& services);
    void imgui_particle_panel(EngineServices& services);
    void imgui_diagnostic_panel(EngineServices& services);
    void imgui_render_mode_panel(EngineServices& services);
#endif

    // -- State --------------------------------------------------
    EngineServices* services_{nullptr};

    std::string model_path_;

    // Window
    int viewport_w_{1280};
    int viewport_h_{720};

    // Camera
    OrbitCamera camera_;
    Vec2  prev_mouse_{};
    bool  left_dragging_{false};
    bool  right_dragging_{false};

    // Model
    ModelHandle model_handle_{};
    bool model_loaded_{false};
    bool model_failed_{false};
    std::string model_error_;

    // Scene nodes (model node_index → EntityHandle)
    std::vector<EntityHandle> node_entities_;
    bool model_has_skin_{false};

    // Animation
    std::vector<AnimClipHandle> anim_clips_;
    AnimatorHandle animator_{};
    SkeletonHandle skeleton_{};
    int  active_clip_index_{0};
    bool anim_playing_{false};
    LoopMode anim_loop_{LoopMode::Loop};
    float anim_speed_{1.0f};

    // Socket attachment for spark emitter
    SocketHandle socket_{};
    bool has_socket_{false};

    // Particle resources
    EmitterResourceHandle fire_res_{};
    EmitterResourceHandle smoke_res_{};
    EmitterResourceHandle spark_res_{};

    EmitterHandle fire_emitter_{};
    EmitterHandle smoke_emitter_{};
    EmitterHandle spark_emitter_{};

    // Particle quality
    int density_tier_index_{0};  // 0=Full, 1=Reduced, 2=Disabled

    // Render submissions
    std::vector<RenderSubmission> submissions_;

    // Lighting (local copies for ImGui editing)
    DirectionalLight dir_light_{};
    AmbientLight     amb_light_{};

    // Post-processing
    PostProcessingProfile post_profile_{};

    // UI panel visibility
    bool show_diagnostic_{true};
    bool show_lighting_{true};
    bool show_animation_{true};
    bool show_particles_{true};
    bool show_render_modes_{true};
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
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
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

    // -- Model loading ---------------------------------------
    load_model(services);

    return Status::success();
}

void ShowcaseApplication::setup_shaders(EngineServices& services) {
    (void)services.render().register_built_in_shaders();
    (void)services.render().compile_programs();
}

void ShowcaseApplication::setup_lighting(EngineServices& services) {
    dir_light_.direction = {-0.5f, -1.0f, -0.7f};
    dir_light_.color     = Color::white();
    dir_light_.intensity = 2.2f;
    services.render().set_directional_light(dir_light_);

    amb_light_.color     = Color{0.4f, 0.5f, 0.7f, 1.0f};
    amb_light_.intensity = 0.25f;
    services.render().set_ambient_light(amb_light_);
}

void ShowcaseApplication::setup_particles(EngineServices& services) {
    auto& particles = services.particles();

    fire_res_  = particles.register_emitter_resource(make_fire_preset());
    smoke_res_ = particles.register_emitter_resource(make_ambient_smoke_preset());
    spark_res_ = particles.register_emitter_resource(make_spark_burst_preset());

    fire_emitter_  = particles.create_emitter(fire_res_);
    smoke_emitter_ = particles.create_emitter(smoke_res_);
    spark_emitter_ = particles.create_emitter(spark_res_);

    // Fire and smoke co-located at origin
    particles.set_emitter_transform(fire_emitter_,  Mat4::identity());
    particles.set_emitter_transform(smoke_emitter_, Mat4::identity());

    // Spark emitter starts beside the fire; may be re-parented to a socket later
    {
        Mat4 offset = Mat4::identity();
        offset.columns[3].x = 0.5f;
        particles.set_emitter_transform(spark_emitter_, offset);
    }

    particles.start(fire_emitter_);
    particles.start(smoke_emitter_);
    // Spark is burst-only; started on demand
}

void ShowcaseApplication::load_model(EngineServices& services) {
    if (model_path_.empty()) { return; }

    std::ifstream f(model_path_, std::ios::binary | std::ios::ate);
    if (!f.is_open()) {
        model_failed_ = true;
        model_error_  = "Cannot open: " + model_path_;
        std::fprintf(stderr, "[engine_showcase] %s\n", model_error_.c_str());
        return;
    }

    const auto size = f.tellg();
    f.seekg(0);
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    f.read(reinterpret_cast<char*>(bytes.data()), size);
    if (!f) {
        model_failed_ = true;
        model_error_  = "Read error: " + model_path_;
        std::fprintf(stderr, "[engine_showcase] %s\n", model_error_.c_str());
        return;
    }

    model_handle_ = services.assets().load_model_from_bytes(
        {bytes.data(), bytes.size()}, services.render());

    if (services.assets().model_state(model_handle_) == AssetState::Failed) {
        model_failed_ = true;
        model_error_  = services.assets().model_error(model_handle_);
        std::fprintf(stderr, "[engine_showcase] Model load failed: %s\n", model_error_.c_str());
        return;
    }

    model_loaded_ = true;
    const ModelResource* res = services.assets().model(model_handle_);
    if (!res) { return; }

    // Register model nodes with the SceneSystem so world transforms propagate.
    {
        auto& scene = services.scene();
        const std::size_t nc = res->nodes.size();
        node_entities_.resize(nc);
        for (std::size_t ni = 0; ni < nc; ++ni) {
            node_entities_[ni] = scene.create_entity();
        }
        for (std::size_t ni = 0; ni < nc; ++ni) {
            const ModelNode& mn = res->nodes[ni];
            if (mn.parent_index >= 0
                    && static_cast<std::size_t>(mn.parent_index) < nc) {
                scene.set_parent(node_entities_[ni],
                    node_entities_[static_cast<std::size_t>(mn.parent_index)],
                    ReparentPolicy::KeepLocalTransform);
            }
            LocalTransform lt;
            lt.translation = mn.translation;
            lt.rotation    = mn.rotation;
            lt.scale       = mn.scale;
            scene.set_local_transform(node_entities_[ni], lt);
        }
    }

    // Register skeleton and clips if present
    model_has_skin_ = !res->skins.empty();
    if (model_has_skin_) {
        skeleton_ = services.animators().register_skeleton(res->skins[0]);
        animator_ = services.animators().create_animator(skeleton_);

        for (const auto& clip : res->anim_clips) {
            auto h = services.animators().register_anim_clip(clip, skeleton_);
            anim_clips_.push_back(h);
        }

        // Attach spark emitter to the first named joint as a socket
        if (services.animators().joint_count(animator_) > 0) {
            SocketDesc sd;
            sd.animator    = animator_;
            sd.joint_index = 0;
            sd.semantic_id = "spark_attach";
            socket_     = services.animators().create_socket(sd);
            has_socket_ = services.animators().socket_valid(socket_);
        }

        // Start first clip if available
        if (!anim_clips_.empty()) {
            PlaybackRequest req;
            req.clip      = anim_clips_[0];
            req.loop_mode = anim_loop_;
            req.speed     = anim_speed_;
            services.animators().play(animator_, req);
            anim_playing_ = true;
        }
    }

    // Center camera on model bounds
    if (!res->primitives.empty()) {
        Aabb combined{};
        bool first = true;
        for (const auto& prim : res->primitives) {
            combined = first ? prim.bounds : aabb_union(combined, prim.bounds);
            first = false;
        }
        camera_.target   = combined.center();
        camera_.distance = combined.size().length() * 0.85f + 1.0f;
    }
}

// ============================================================
// on_fixed_update
// ============================================================

void ShowcaseApplication::on_fixed_update(const FixedUpdateContext&) {
    if (!services_) { return; }
    auto& input     = services_->input();
    auto& particles = services_->particles();
    const InputSnapshot& snap = input.current_snapshot();

    // -- Exit ------------------------------------------------
    if (snap.key_pressed(KeyCode::Escape)) {
        services_->request_exit();
    }

    // -- Camera reset ----------------------------------------
    if (snap.key_pressed(KeyCode::R)) {
        camera_.reset();
    }

    // -- Camera orbit (mouse left drag) ----------------------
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
        // Only orbit when ImGui is not capturing the mouse
#if defined(SHOWCASE_HAS_IMGUI)
        if (!ImGui::GetIO().WantCaptureMouse)
#endif
        {
            camera_.azimuth   -= mouse_delta.x * 0.008f;
            camera_.elevation += mouse_delta.y * 0.008f;
            camera_.elevation  = clamp(camera_.elevation, -k_half_pi + 0.05f, k_half_pi - 0.05f);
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
        const Vec3 forward{ -std::sin(az), 0.0f, -std::cos(az) };
        const Vec3 right_dir{ std::cos(az), 0.0f, -std::sin(az) };

        if (snap.key_held(KeyCode::W)) { camera_.target = camera_.target + forward * spd; }
        if (snap.key_held(KeyCode::S)) { camera_.target = camera_.target - forward * spd; }
        if (snap.key_held(KeyCode::A)) { camera_.target = camera_.target - right_dir * spd; }
        if (snap.key_held(KeyCode::D)) { camera_.target = camera_.target + right_dir * spd; }
    }

    // -- Animation controls (keyboard) -----------------------
    if (model_loaded_ && services_->animators().animator_valid(animator_)) {
        auto& anim = services_->animators();

        if (snap.key_pressed(KeyCode::Space)) {
            if (anim_playing_) {
                anim.pause(animator_);
                anim_playing_ = false;
            } else {
                anim.resume(animator_);
                anim_playing_ = true;
            }
        }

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

    // -- Update socket-attached emitter transform ------------
    update_socket_emitter(*services_);
}

void ShowcaseApplication::update_socket_emitter(EngineServices& services) {
    if (!has_socket_) { return; }
    const Mat4 socket_xf = services.animators().socket_world_transform(socket_);
    services.particles().set_emitter_transform(spark_emitter_, socket_xf);
}

// ============================================================
// on_frame
// ============================================================

void ShowcaseApplication::on_frame(const FrameContext&) {
    if (!services_) { return; }
    auto& renderer = services_->render();

    // -- Submit model primitives -----------------------------
    submissions_.clear();
    const float aspect = viewport_h_ > 0
        ? static_cast<float>(viewport_w_) / static_cast<float>(viewport_h_)
        : 16.0f / 9.0f;
    const float fov = renderer.active_camera_fov();

    if (model_loaded_) {
        const ModelResource* res = services_->assets().model(model_handle_);
        if (res) {
            // Build joint palette once for the whole model (if skinned).
            std::vector<Mat4> joint_palette;
            if (model_has_skin_ && services_->animators().animator_valid(animator_)) {
                auto& anim = services_->animators();
                const std::uint32_t jcount = anim.joint_palette_count(animator_);
                const JointPaletteEntry* pal = anim.joint_palette(animator_);
                if (pal && jcount > 0) {
                    joint_palette.resize(jcount);
                    for (std::uint32_t ji = 0; ji < jcount; ++ji) {
                        const JointPaletteEntry& e = pal[ji];
                        // Convert row-major 3×4 palette entry to column-major Mat4.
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
                sub.mesh        = prim.mesh;
                sub.material    = prim.material_instance.is_valid()
                                    ? prim.material_instance
                                    : services_->assets().fallback_material_instance();
                // Use the node's world transform from SceneSystem.
                if (prim.node_index >= 0
                        && static_cast<std::size_t>(prim.node_index) < node_entities_.size()
                        && services_->scene().entity_valid(node_entities_[static_cast<std::size_t>(prim.node_index)])) {
                    sub.transform = services_->scene().world_transform(
                        node_entities_[static_cast<std::size_t>(prim.node_index)]);
                }
                sub.world_bounds = prim.bounds;
                sub.visible      = true;
                sub.joint_palette = joint_palette;
                submissions_.push_back(std::move(sub));
            }
        }
    }

    // -- Bridge particle render data -------------------------
    bridge_particles(*services_);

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
    view.include_debug     = show_diagnostic_;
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

    bridge(fire_emitter_);
    bridge(smoke_emitter_);
    bridge(spark_emitter_);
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
    ImGui::End();
}

void ShowcaseApplication::imgui_lighting_panel(EngineServices& services) {
    if (!show_lighting_) { return; }

    ImGui::SetNextWindowPos({10.0f, 10.0f}, ImGuiCond_Once);
    ImGui::SetNextWindowSize({300.0f, 220.0f}, ImGuiCond_Once);
    if (!ImGui::Begin("Lighting [F2]", &show_lighting_)) { ImGui::End(); return; }

    bool dirty = false;
    float dir[3]{dir_light_.direction.x, dir_light_.direction.y, dir_light_.direction.z};
    if (ImGui::SliderFloat3("Direction", dir, -1.0f, 1.0f)) {
        dir_light_.direction = {dir[0], dir[1], dir[2]};
        dirty = true;
    }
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

    ImGui::End();
}

void ShowcaseApplication::imgui_animation_panel(EngineServices& services) {
    if (!show_animation_) { return; }
    if (!model_loaded_ || anim_clips_.empty()) { return; }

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
    ImGui::SetNextWindowSize({300.0f, 170.0f}, ImGuiCond_Once);
    if (!ImGui::Begin("Particles [F4]", &show_particles_)) { ImGui::End(); return; }

    auto& particles = services.particles();

    // Density tier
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

    // Rate scale
    float rate_scale = cur_q.rate_scale;
    if (ImGui::SliderFloat("Rate Scale", &rate_scale, 0.0f, 2.0f)) {
        ParticleQualitySettings q = cur_q;
        q.rate_scale = rate_scale;
        particles.apply_quality(q);
    }

    // Decorative toggle
    bool disable_deco = cur_q.disable_decorative;
    if (ImGui::Checkbox("Disable Decorative", &disable_deco)) {
        ParticleQualitySettings q = cur_q;
        q.disable_decorative = disable_deco;
        particles.apply_quality(q);
    }

    ImGui::Separator();

    // Preset selector
    static int preset_index = 0;
    const char* preset_names[] = {"Fire + Smoke", "Smoke Only"};
    ImGui::Combo("Effect Preset", &preset_index, preset_names, 2);

    if (ImGui::Button("Apply Preset")) {
        if (preset_index == 0) {
            particles.set_enabled(fire_emitter_,  true);
            particles.set_enabled(smoke_emitter_, true);
        } else {
            particles.set_enabled(fire_emitter_,  false);
            particles.set_enabled(smoke_emitter_, true);
        }
    }
    ImGui::SameLine();

    // Force burst
    if (ImGui::Button("Burst (F)")) {
        particles.burst(spark_emitter_, 48);
        if (!particles.is_playing(spark_emitter_)) {
            particles.start(spark_emitter_);
        }
    }

    // Live counts
    const ParticleDiagnostics diag = particles.diagnostics();
    ImGui::Text("Live: %u  Active emitters: %u", diag.live_particles, diag.active_emitters);

    ImGui::End();
}

void ShowcaseApplication::imgui_diagnostic_panel(EngineServices& services) {
    if (!show_diagnostic_) { return; }

    ImGui::SetNextWindowPos(
        {static_cast<float>(viewport_w_) - 320.0f, 10.0f}, ImGuiCond_Always);
    ImGui::SetNextWindowSize({310.0f, 280.0f}, ImGuiCond_Always);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove
                           | ImGuiWindowFlags_NoCollapse;
    if (!ImGui::Begin("Diagnostics [F1]", &show_diagnostic_, flags)) { ImGui::End(); return; }

    // Render counters
    const RenderCounters& rc = services.render().counters();
    ImGui::Text("Views: %u  Submitted: %u  Drawn: %u", rc.views, rc.submitted, rc.drawn);
    ImGui::Text("Draw calls: %u  Triangles: %u", rc.draw_calls, rc.triangles);
    ImGui::Text("Particle batches: %u  Instances: %u", rc.particle_batches, rc.particle_instances);
    ImGui::Text("Debug lines: %u  Spheres: %u", rc.debug_lines, rc.debug_spheres);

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

    // Model state
    if (!model_path_.empty()) {
        if (model_failed_) {
            ImGui::TextColored({1.0f, 0.3f, 0.3f, 1.0f}, "Model FAILED: %s", model_error_.c_str());
        } else if (model_loaded_) {
            ImGui::TextColored({0.3f, 1.0f, 0.3f, 1.0f}, "Model loaded OK");
            ImGui::Text("Clips: %u  Socket: %s",
                static_cast<unsigned>(anim_clips_.size()), has_socket_ ? "yes" : "no");
        }
    } else {
        ImGui::Text("No model (using fallback)");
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
        if (particles.emitter_valid(fire_emitter_))  { particles.destroy_emitter(fire_emitter_);  }
        if (particles.emitter_valid(smoke_emitter_)) { particles.destroy_emitter(smoke_emitter_); }
        if (particles.emitter_valid(spark_emitter_)) { particles.destroy_emitter(spark_emitter_); }
        if (particles.resource_valid(fire_res_))  { particles.release_emitter_resource(fire_res_);  }
        if (particles.resource_valid(smoke_res_)) { particles.release_emitter_resource(smoke_res_); }
        if (particles.resource_valid(spark_res_)) { particles.release_emitter_resource(spark_res_); }

        auto& anim = services_->animators();
        if (has_socket_ && anim.socket_valid(socket_)) {
            anim.destroy_socket(socket_);
        }
        if (anim.animator_valid(animator_)) {
            anim.destroy_animator(animator_);
        }

        if (model_loaded_) {
            services_->assets().release_model(model_handle_);
        }
    }

    services_ = nullptr;
}

// ============================================================
// main
// ============================================================

namespace {

struct Args {
    std::string model_path;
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
        else if (arg == "--model") {
            if (i + 1 < argc) { a.model_path = argv[++i]; }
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
        std::puts("engine_showcase [--model <path.glb>] [--hidden] [--no-vsync] [--frames N]");
        return 0;
    }
    if (args.error) { return 2; }

    EngineConfig config;
    config.application_name = "MGL3D Engine Showcase";
    config.display_width    = 1280;
    config.display_height   = 720;
    config.window_visible   = !args.hidden;
    config.vertical_sync    = !args.no_vsync;
    config.maximum_frames   = args.max_frames;
    config.clear_color      = {0.22f, 0.22f, 0.22f, 1.0f};  // Blender-style light grey

#if defined(__EMSCRIPTEN__)
    static ShowcaseApplication application{args.model_path};
    static Engine engine;
#else
    ShowcaseApplication application{args.model_path};
    Engine engine;
#endif

    const Status status = engine.initialize(application, config);
    if (!status) {
        std::fprintf(stderr, "Engine initialization failed: %s\n", status.message().c_str());
        return 1;
    }
    return engine.run();
}
