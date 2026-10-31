#include "showcase_gui_controller.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <string>
#include <utility>

#if defined(MGL3D_SHOWCASE_IMGUI) && !defined(MGL3D_PLATFORM_WEB)
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#define SHOWCASE_GUI_HAS_IMGUI 1
#endif

using namespace mgl3d;

bool ShowcaseGuiController::initialize(EngineServices& services) {
#if defined(SHOWCASE_GUI_HAS_IMGUI)
    if (initialized_) { return true; }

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
    if (!win) { return false; }

    ImGui_ImplGlfw_InitForOpenGL(static_cast<struct GLFWwindow*>(win), true);
    ImGui_ImplOpenGL3_Init("#version 330 core");
    initialized_ = true;
    return true;
#else
    (void)services;
    return false;
#endif
}

void ShowcaseGuiController::shutdown() noexcept {
#if defined(SHOWCASE_GUI_HAS_IMGUI)
    if (!initialized_) { return; }
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    initialized_ = false;
#endif
}

void ShowcaseGuiController::render(DrawContext& ctx) noexcept {
#if defined(SHOWCASE_GUI_HAS_IMGUI)
    if (!initialized_) { return; }

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    draw_axis_labels(ctx);
    draw_scene_panel(ctx);
    draw_debug_panel();
    draw_render_mode_panel(ctx);
    draw_lighting_panel(ctx);
    draw_animation_panel(ctx);
    draw_particle_panel(ctx);
    draw_diagnostic_panel(ctx);

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
#else
    (void)ctx;
#endif
}

void ShowcaseGuiController::handle_shortcuts(const InputSnapshot& snap) noexcept {
    if (snap.key_pressed(KeyCode::F1)) { show_diagnostic_ = !show_diagnostic_; }
    if (snap.key_pressed(KeyCode::F2)) { show_lighting_ = !show_lighting_; }
    if (snap.key_pressed(KeyCode::F3)) { show_animation_ = !show_animation_; }
    if (snap.key_pressed(KeyCode::F4)) { show_particles_ = !show_particles_; }
    if (snap.key_pressed(KeyCode::F5)) { show_render_modes_ = !show_render_modes_; }
    if (snap.key_pressed(KeyCode::F6)) { show_path_debug_ = !show_path_debug_; }
    if (snap.key_pressed(KeyCode::F7)) { show_scene_panel_ = !show_scene_panel_; }
    if (snap.key_pressed(KeyCode::F8)) { show_debug_panel_ = !show_debug_panel_; }
}

bool ShowcaseGuiController::wants_mouse_capture() const noexcept {
#if defined(SHOWCASE_GUI_HAS_IMGUI)
    return initialized_ && ImGui::GetIO().WantCaptureMouse;
#else
    return false;
#endif
}

std::optional<std::string> ShowcaseGuiController::consume_scene_switch_request() {
    auto request = std::move(scene_switch_request_);
    scene_switch_request_.reset();
    return request;
}

#if defined(SHOWCASE_GUI_HAS_IMGUI)

void ShowcaseGuiController::draw_axis_labels(const DrawContext& ctx) {
    const float aspect = ctx.viewport_height > 0
        ? static_cast<float>(ctx.viewport_width) / static_cast<float>(ctx.viewport_height)
        : 16.0f / 9.0f;
    const float fov = ctx.services.render().active_camera_fov();
    const Mat4 vp = ctx.camera.projection_matrix(fov, aspect) * ctx.camera.view_matrix();

    const ImGuiIO& io = ImGui::GetIO();
    const float sw = io.DisplaySize.x;
    const float sh = io.DisplaySize.y;

    struct AxisLabel { Vec3 pos; const char* text; ImU32 color; };
    constexpr float k_tip = 10.5f;
    const AxisLabel labels[] = {
        { {k_tip, 0.0f, 0.0f}, "X", IM_COL32(217,  38,  38, 255) },
        { {0.0f, k_tip, 0.0f}, "Y", IM_COL32( 38, 191,  38, 255) },
        { {0.0f, 0.0f, k_tip}, "Z", IM_COL32( 38,  89, 230, 255) },
    };

    ImDrawList* dl = ImGui::GetForegroundDrawList();
    for (const auto& label : labels) {
        const Vec4 clip = vp * Vec4{label.pos.x, label.pos.y, label.pos.z, 1.0f};
        if (clip.w <= 1e-4f) { continue; }
        const float ndc_x = clip.x / clip.w;
        const float ndc_y = clip.y / clip.w;
        const ImVec2 screen{ (ndc_x * 0.5f + 0.5f) * sw,
                             (1.0f - (ndc_y * 0.5f + 0.5f)) * sh };
        dl->AddText(ImVec2{screen.x + 1.0f, screen.y + 1.0f}, IM_COL32(0, 0, 0, 210), label.text);
        dl->AddText(screen, label.color, label.text);
    }
}

void ShowcaseGuiController::draw_scene_panel(const DrawContext& ctx) {
    if (!show_scene_panel_) { return; }
    ImGui::SetNextWindowSize({320, 0}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos({10, 320}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Scene [F7]", &show_scene_panel_)) { ImGui::End(); return; }

    const auto& scenes = ctx.scene_registry.scenes;
    if (scenes.empty()) {
        ImGui::TextDisabled("No scenes registered in game.cfg");
        ImGui::End();
        return;
    }

    const char* current = (ctx.current_scene_idx >= 0
            && ctx.current_scene_idx < static_cast<int>(scenes.size()))
        ? scenes[static_cast<std::size_t>(ctx.current_scene_idx)].name.c_str()
        : "(unknown)";

    if (ImGui::BeginCombo("Active scene", current)) {
        for (int i = 0; i < static_cast<int>(scenes.size()); ++i) {
            const bool selected = (i == ctx.current_scene_idx);
            if (ImGui::Selectable(scenes[static_cast<std::size_t>(i)].name.c_str(), selected)
                    && i != ctx.current_scene_idx && !scene_switch_request_) {
                scene_switch_request_ = scenes[static_cast<std::size_t>(i)].path;
            }
            if (selected) { ImGui::SetItemDefaultFocus(); }
        }
        ImGui::EndCombo();
    }

    if (scene_switch_request_) {
        ImGui::TextColored({1.0f, 0.8f, 0.2f, 1.0f}, "Loading...");
    }

    ImGui::End();
}

void ShowcaseGuiController::draw_debug_panel() {
    if (!show_debug_panel_) { return; }
    ImGui::SetNextWindowSize({260, 0}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos({10, 470}, ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Debug [F8]", &show_debug_panel_)) { ImGui::End(); return; }

    ImGui::Checkbox("Show bounding boxes", &show_bounds_);
    ImGui::Checkbox("Show obstacle test vectors", &show_obstacle_vectors_);
    if (show_bounds_) {
        ImGui::Indent();
        ImGui::TextColored({0.20f, 1.00f, 0.35f, 1.0f}, "Hero");
        ImGui::SameLine();
        ImGui::TextColored({1.00f, 0.80f, 0.15f, 1.0f}, "Crates / objects");
        ImGui::Unindent();
    }
    if (show_obstacle_vectors_) {
        ImGui::Indent();
        ImGui::TextColored({0.10f, 0.75f, 1.00f, 1.0f}, "Rear");
        ImGui::SameLine();
        ImGui::TextColored({0.45f, 1.00f, 0.35f, 1.0f}, "Center");
        ImGui::SameLine();
        ImGui::TextColored({1.00f, 0.95f, 0.20f, 1.0f}, "Front");
        ImGui::SameLine();
        ImGui::TextColored({1.00f, 0.30f, 0.12f, 1.0f}, "Forward");
        ImGui::Unindent();
    }

    ImGui::End();
}

void ShowcaseGuiController::draw_render_mode_panel(const DrawContext& ctx) {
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
    if (show_path_debug_ && !ctx.scene_manifest.paths.empty()) {
        ImGui::Indent();
        for (const auto& [name, ph] : ctx.scene_manifest.paths) {
            (void)ph;
            ImGui::BulletText("%s", name.c_str());
        }
        ImGui::Unindent();
    }

    ImGui::End();
}

void ShowcaseGuiController::draw_lighting_panel(DrawContext& ctx) {
    if (!show_lighting_) { return; }

    ImGui::SetNextWindowPos({10.0f, 10.0f}, ImGuiCond_Once);
    ImGui::SetNextWindowSize({300.0f, 340.0f}, ImGuiCond_Once);
    if (!ImGui::Begin("Lighting [F2]", &show_lighting_)) { ImGui::End(); return; }

    auto& services = ctx.services;
    auto& lighting = ctx.lighting;
    auto& dir_light = lighting.directional();
    auto& amb_light = lighting.ambient();
    auto& dir_light_pos = lighting.directional_source_position();
    auto& dir_light_distance = lighting.directional_source_distance();
    auto& spot_lights = lighting.spot_lights();
    auto& spot_flicker = lighting.spot_flicker();
    auto& post_profile = lighting.post_profile();
    auto& shadow_volumes = lighting.shadow_volume_settings();

    bool dirty = false;
    float dir[3]{dir_light.direction.x, dir_light.direction.y, dir_light.direction.z};
    if (ImGui::SliderFloat3("Direction", dir, -1.0f, 1.0f)) {
        dir_light.direction = {dir[0], dir[1], dir[2]};
        lighting.refresh_directional_source();
        dirty = true;
    }

    float pos[3]{dir_light_pos.x, dir_light_pos.y, dir_light_pos.z};
    if (ImGui::DragFloat3("Position", pos, 0.1f)) {
        dir_light_pos = {pos[0], pos[1], pos[2]};
        const Vec3 to_origin = Vec3{0.0f, 0.0f, 0.0f} - dir_light_pos;
        if (to_origin.length() > 1e-4f) {
            dir_light.direction = normalize(to_origin);
            dir_light_distance = dir_light_pos.length();
            dirty = true;
        }
    }
    ImGui::TextDisabled("(shines from Position toward origin)");

    dirty |= ImGui::SliderFloat("Intensity", &dir_light.intensity, 0.0f, 10.0f);
    float col[3]{dir_light.color.r, dir_light.color.g, dir_light.color.b};
    if (ImGui::ColorEdit3("Light Color", col)) {
        dir_light.color = {col[0], col[1], col[2], 1.0f};
        dirty = true;
    }
    if (dirty) { services.render().set_directional_light(dir_light); }

    ImGui::Separator();
    bool amb_dirty = false;
    amb_dirty |= ImGui::SliderFloat("Ambient Intensity", &amb_light.intensity, 0.0f, 2.0f);
    float acol[3]{amb_light.color.r, amb_light.color.g, amb_light.color.b};
    if (ImGui::ColorEdit3("Ambient Color", acol)) {
        amb_light.color = {acol[0], acol[1], acol[2], 1.0f};
        amb_dirty = true;
    }
    if (amb_dirty) { services.render().set_ambient_light(amb_light); }

    ImGui::Separator();
    ImGui::Text("Punctual Lights: %zu / %u", spot_lights.size(), kMaxSpotLights);
    ImGui::SameLine();
    if (ImGui::SmallButton("Add Spot") && spot_lights.size() < kMaxSpotLights) {
        SpotLight s;
        s.position = ctx.camera.target;
        s.intensity = 25.0f;
        spot_lights.push_back(s);
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Add Point") && spot_lights.size() < kMaxSpotLights) {
        SpotLight s;
        s.position = ctx.camera.target;
        s.intensity = 25.0f;
        s.inner_cone = k_pi;
        s.outer_cone = k_pi;
        spot_lights.push_back(s);
    }

    bool spot_dirty = false;
    int remove_idx = -1;
    for (std::size_t i = 0; i < spot_lights.size(); ++i) {
        SpotLight& s = spot_lights[i];
        const bool is_point = s.outer_cone >= k_pi - 0.01f;
        ImGui::PushID(static_cast<int>(i));
        char hdr[40];
        std::snprintf(hdr, sizeof(hdr), "%s %zu", is_point ? "Point" : "Spot", i);
        if (ImGui::TreeNode(hdr)) {
            spot_dirty |= ImGui::SliderFloat("Intensity", &s.intensity, 0.0f, 2000.0f,
                                             "%.0f", ImGuiSliderFlags_Logarithmic);
            float sp[3]{s.position.x, s.position.y, s.position.z};
            if (ImGui::DragFloat3("Position", sp, 0.1f)) {
                s.position = {sp[0], sp[1], sp[2]};
                spot_dirty = true;
            }
            float scol[3]{s.color.r, s.color.g, s.color.b};
            if (ImGui::ColorEdit3("Color", scol)) {
                s.color = {scol[0], scol[1], scol[2], 1.0f};
                spot_dirty = true;
            }
            if (is_point) {
                ImGui::TextDisabled("(omnidirectional point light)");
            } else {
                float sd[3]{s.direction.x, s.direction.y, s.direction.z};
                if (ImGui::SliderFloat3("Direction", sd, -1.0f, 1.0f)) {
                    s.direction = {sd[0], sd[1], sd[2]};
                    spot_dirty = true;
                }
                float inner_deg = s.inner_cone * k_rad_to_deg;
                float outer_deg = s.outer_cone * k_rad_to_deg;
                if (ImGui::SliderFloat("Inner Cone (deg)", &inner_deg, 0.0f, 89.0f)) {
                    s.inner_cone = inner_deg * k_deg_to_rad;
                    spot_dirty = true;
                }
                if (ImGui::SliderFloat("Outer Cone (deg)", &outer_deg, 0.0f, 90.0f)) {
                    s.outer_cone = outer_deg * k_deg_to_rad;
                    spot_dirty = true;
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
        spot_lights.erase(spot_lights.begin() + remove_idx);
        spot_dirty = true;
    }
    if (ImGui::SliderFloat("Torch flicker", &spot_flicker, 0.0f, 1.0f)) {
        services.render().set_spot_flicker(spot_flicker);
    }
    ImGui::TextDisabled("(punctual lights shade in Full PBR mode only)");
    if (spot_dirty) { services.render().set_spot_lights(spot_lights); }

    ImGui::Separator();
    float fov_deg = services.render().active_camera_fov() * k_rad_to_deg;
    if (ImGui::SliderFloat("Camera FOV", &fov_deg, 20.0f, 120.0f)) {
        services.render().set_active_camera_fov(fov_deg * k_deg_to_rad);
    }

    ImGui::Separator();
    ImGui::TextUnformatted("Shadows");
    bool shadow_dirty = false;
    shadow_dirty |= ImGui::Checkbox("Enable Shadows", &shadow_volumes.enabled);
    if (shadow_volumes.enabled) {
        const char* method_names[] = {"Stencil Volumes", "Planar Projected (fast)",
                                      "Shadow Map (walls too)"};
        int method_idx = static_cast<int>(shadow_volumes.method);
        if (ImGui::Combo("Method", &method_idx, method_names,
                         IM_ARRAYSIZE(method_names))) {
            shadow_volumes.method = static_cast<mgl3d::ShadowMethod>(method_idx);
            shadow_dirty = true;
        }
        const bool planar = shadow_volumes.method == mgl3d::ShadowMethod::PlanarProjected;
        const bool shadow_map = shadow_volumes.method == mgl3d::ShadowMethod::ShadowMap;
        if (planar) {
            ImGui::TextDisabled("(fast; shadows fall on the floor only)");
        } else if (shadow_map) {
            ImGui::TextDisabled("(casts on walls & floor; nearest light only)");
        }
        // Shadow-map darkness comes from the lit shader, not an overlay opacity.
        if (!shadow_map) {
            shadow_dirty |= ImGui::SliderFloat("Shadow Opacity", &shadow_volumes.opacity, 0.0f, 0.85f);
        }
        if (!planar && !shadow_map) {
            shadow_dirty |= ImGui::SliderFloat("Volume Length", &shadow_volumes.extrusion_distance, 5.0f, 150.0f);
        }
        int spot_shadow_count = static_cast<int>(shadow_volumes.max_shadowed_spot_lights);
        if (ImGui::SliderInt("Spot Shadow Lights", &spot_shadow_count, 0, static_cast<int>(kMaxSpotLights))) {
            shadow_volumes.max_shadowed_spot_lights =
                static_cast<std::uint32_t>(std::max(spot_shadow_count, 0));
            shadow_dirty = true;
        }
    }
    if (shadow_dirty) { services.render().set_shadow_volume_settings(shadow_volumes); }

    ImGui::Separator();
    bool pp_dirty = false;
    pp_dirty |= ImGui::Checkbox("Tonemap", &post_profile.tonemap);
    pp_dirty |= ImGui::SliderFloat("Exposure", &post_profile.exposure, 0.1f, 5.0f);
    pp_dirty |= ImGui::Checkbox("FXAA", &post_profile.fxaa);
    pp_dirty |= ImGui::Checkbox("Bloom", &post_profile.bloom.enabled);
    if (post_profile.bloom.enabled) {
        pp_dirty |= ImGui::SliderFloat("Bloom Threshold", &post_profile.bloom.threshold, 0.0f, 2.0f);
        pp_dirty |= ImGui::SliderFloat("Bloom Intensity", &post_profile.bloom.intensity, 0.0f, 2.0f);
    }
    if (pp_dirty) { services.render().set_post_profile(0, post_profile); }

    ImGui::Separator();
    ImGui::TextUnformatted("Fog");
    bool fog_dirty = false;
    fog_dirty |= ImGui::Checkbox("Enable Fog", &post_profile.fog.enabled);
    if (post_profile.fog.enabled) {
        float fog_col[3]{post_profile.fog.color.r, post_profile.fog.color.g, post_profile.fog.color.b};
        if (ImGui::ColorEdit3("Fog Color", fog_col)) {
            post_profile.fog.color = {fog_col[0], fog_col[1], fog_col[2], 1.0f};
            fog_dirty = true;
        }
        fog_dirty |= ImGui::SliderFloat("Fog Density", &post_profile.fog.density, 0.0f, 0.5f);
        fog_dirty |= ImGui::SliderFloat("Fog Start", &post_profile.fog.start, 0.0f, 50.0f);
        fog_dirty |= ImGui::SliderFloat("Fog End", &post_profile.fog.end, 1.0f, 500.0f);
    }
    if (fog_dirty) { services.render().set_post_profile(0, post_profile); }

    ImGui::End();
}

void ShowcaseGuiController::draw_animation_panel(DrawContext& ctx) {
    if (!show_animation_) { return; }
    if (!ctx.hero.animation_panel_available(ctx.services)) { return; }

    ImGui::SetNextWindowPos({10.0f, 240.0f}, ImGuiCond_Once);
    ImGui::SetNextWindowSize({300.0f, 200.0f}, ImGuiCond_Once);
    if (!ImGui::Begin("Animation [F3]", &show_animation_)) { ImGui::End(); return; }

    const HeroController::AnimationPanelState state =
        ctx.hero.animation_panel_state(ctx.services);

    const char* sync_modes[] = {"Path-driven", "Path run + root jump"};
    int sync_idx = static_cast<int>(ctx.hero.locomotion_sync_mode());
    if (ImGui::Combo("Motion Sync", &sync_idx, sync_modes, 2)) {
        ctx.hero.set_locomotion_sync_mode(
            static_cast<HeroLocomotionSyncMode>(sync_idx), ctx.services);
    }

    const HeroLocomotionTelemetry motion = ctx.hero.locomotion_telemetry();
    const char* motion_state = motion.jump_active ? "jump"
        : motion.drop_active ? "drop"
        : motion.grounded ? "ground" : "fall";
    ImGui::Text("Move %.2f u/s  State %s  Root %s",
        motion.actual_horizontal_speed,
        motion_state,
        motion.root_motion_requested ? "yes" : "no");

    if (ImGui::BeginCombo("Clip", std::to_string(state.active_clip_index).c_str())) {
        for (int i = 0; i < static_cast<int>(state.clip_count); ++i) {
            const bool selected = (i == state.active_clip_index);
            if (ImGui::Selectable(std::to_string(i).c_str(), selected)) {
                ctx.hero.select_animation_clip(i, ctx.services);
            }
            if (selected) { ImGui::SetItemDefaultFocus(); }
        }
        ImGui::EndCombo();
    }

    float t = state.phase_time;
    if (ImGui::SliderFloat("Time", &t, 0.0f, state.duration > 0.0f ? state.duration : 1.0f)) {
        ctx.hero.seek_animation(t, ctx.services);
    }
    ImGui::Text("Normalised: %.2f  Loop: %u", state.normalized_time, state.loop_count);

    if (ImGui::Button(state.playing ? "Pause" : "Play")) {
        ctx.hero.toggle_animation_playback(ctx.services);
    }
    ImGui::SameLine();
    if (ImGui::Button("Restart")) {
        ctx.hero.restart_animation(ctx.services);
    }

    float speed = state.speed;
    if (ImGui::SliderFloat("Speed", &speed, 0.1f, 4.0f)) {
        ctx.hero.set_animation_speed(speed, ctx.services);
    }

    const char* loop_names[] = {"Once", "Loop", "PingPong"};
    int loop_idx = static_cast<int>(state.loop_mode);
    if (ImGui::Combo("Loop Mode", &loop_idx, loop_names, 3)) {
        ctx.hero.set_animation_loop_mode(static_cast<LoopMode>(loop_idx), ctx.services);
    }

    if (state.clip_count > 1 && ImGui::Button("Cross-fade to next")) {
        ctx.hero.cross_fade_to_next_animation(ctx.services);
    }

    ImGui::End();
}

void ShowcaseGuiController::draw_particle_panel(DrawContext& ctx) {
    if (!show_particles_) { return; }

    ImGui::SetNextWindowPos({10.0f, 450.0f}, ImGuiCond_Once);
    ImGui::SetNextWindowSize({300.0f, 370.0f}, ImGuiCond_Once);
    if (!ImGui::Begin("Particles [F4]", &show_particles_)) { ImGui::End(); return; }

    auto& services = ctx.services;
    auto& particles = services.particles();
    auto& particle_fx = ctx.particles;

    // Master on/off for the fire+smoke source emitters (off by default).
    bool fire_on  = particle_fx.fire_enabled();
    bool smoke_on = particle_fx.smoke_enabled();
    bool any_on   = fire_on || smoke_on;
    if (ImGui::Checkbox("Enable Particles", &any_on)) {
        particle_fx.set_fire_enabled(any_on);
        particle_fx.set_smoke_enabled(any_on);
        fire_on = smoke_on = any_on;
    }

    ImGui::Separator();
    ImGui::TextUnformatted("Fire");
    if (ImGui::Checkbox("Emit##fire", &fire_on)) { particle_fx.set_fire_enabled(fire_on); }
    ImGui::BeginDisabled(!fire_on);
    ImGui::SliderFloat("Intensity##fire", &particle_fx.fire_intensity(), 0.0f, 3.0f);
    if (ImGui::IsItemDeactivatedAfterEdit()) { particle_fx.mark_fire_dirty(); }
    ImGui::EndDisabled();

    ImGui::Separator();
    ImGui::TextUnformatted("Smoke");
    if (ImGui::Checkbox("Emit##smoke", &smoke_on)) { particle_fx.set_smoke_enabled(smoke_on); }
    ImGui::BeginDisabled(!smoke_on);
    ImGui::SliderFloat("Density##smoke", &particle_fx.smoke_density(), 0.0f, 3.0f);
    if (ImGui::IsItemDeactivatedAfterEdit()) { particle_fx.mark_smoke_dirty(); }
    ImGui::EndDisabled();

    ImGui::Separator();
    ImGui::TextUnformatted("Sparks");
    if (ImGui::Button("Burst (F)")) {
        particle_fx.burst_sparks(48, services);
    }

    ImGui::Separator();
    ImGui::TextUnformatted("Quality");

    const char* tier_names[] = {"Full", "Reduced", "Disabled"};
    if (ImGui::Combo("Density Tier", &particle_fx.density_tier_index(), tier_names, 3)) {
        particle_fx.apply_density_index(services);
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

    ImGui::Separator();
    const ParticleDiagnostics diag = particles.diagnostics();
    ImGui::Text("Total live: %u  Active emitters: %u", diag.live_particles, diag.active_emitters);
    ImGui::Text("Sources: %zu  Fire: %u  Smoke: %u",
        particle_fx.source_positions().size(),
        particle_fx.fire_live_count(particles),
        particle_fx.smoke_live_count(particles));

    ImGui::End();
}

void ShowcaseGuiController::draw_diagnostic_panel(const DrawContext& ctx) {
    if (!show_diagnostic_) { return; }

    const float panel_w = 310.0f;
    const float disp_w = ImGui::GetIO().DisplaySize.x;
    ImGui::SetNextWindowPos({std::max(0.0f, disp_w - panel_w - 10.0f), 10.0f},
                            ImGuiCond_Always);
    ImGui::SetNextWindowSize({panel_w, 360.0f}, ImGuiCond_FirstUseEver);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
    if (!ImGui::Begin("Diagnostics [F1]", &show_diagnostic_, flags)) { ImGui::End(); return; }

    const float fps = ctx.fps.fps();
    const float ms = (fps > 0.0f) ? 1000.0f / fps : 0.0f;
    ImGui::Text("Framerate: %.1f FPS (%.2f ms/frame)", fps, ms);

    ImGui::Separator();

    const RenderCounters& rc = ctx.services.render().counters();
    ImGui::Text("Views: %u  Submitted: %u  Drawn: %u", rc.views, rc.submitted, rc.drawn);
    ImGui::Text("Draw calls: %u  Triangles: %u", rc.draw_calls, rc.triangles);
    ImGui::Text("Particle batches: %u  Instances: %u", rc.particle_batches, rc.particle_instances);
    ImGui::Text("Debug lines: %u  Spheres: %u", rc.debug_lines, rc.debug_spheres);
    ImGui::Text("Stencil shadows: %u-bit  lights: %u  casters: %u",
        rc.shadow_stencil_bits, rc.shadow_lights, rc.shadow_casters);
    ImGui::Text("Shadow batches: %u  volume verts: %u  planar verts: %u",
        rc.shadow_batches, rc.shadow_volume_vertices, rc.shadow_planar_vertices);
    ImGui::Text("Shadow overflows: %u", rc.shadow_volume_overflows);

    ImGui::Separator();
    ImGui::TextUnformatted("Debug Overlays");
    ImGui::Checkbox("Show hero path [F6]", &show_path_debug_);

    ImGui::Separator();

    const UiSystem& ui = ctx.services.ui();
    ImGui::Text("UiSystem subsystems: %u", ui.subsystem_count());
    ImGui::Text("Residency entries: %u", ui.residency_count());

    ImGui::Separator();

    const QualitySettings& qs = ctx.services.render().active_quality();
    const char* preset_str = "Unknown";
    switch (qs.preset) {
        case QualityPreset::PortableBaseline: preset_str = "PortableBaseline"; break;
        case QualityPreset::Low:              preset_str = "Low"; break;
        case QualityPreset::Standard:         preset_str = "Standard"; break;
        case QualityPreset::High:             preset_str = "High"; break;
    }
    ImGui::Text("Quality: %s  Scale: %.2f", preset_str, qs.render_scale);

    ImGui::Separator();

    if (ctx.scene_manifest.valid) {
        ImGui::TextColored({0.3f, 1.0f, 0.3f, 1.0f}, "Manifest: OK  entities: %zu  paths: %zu  assets: %zu",
            ctx.scene_manifest.entities.size(),
            ctx.scene_manifest.paths.size(),
            ctx.scene_manifest.assets.size());
    } else {
        ImGui::TextColored({1.0f, 0.3f, 0.3f, 1.0f}, "Manifest: %s",
            ctx.scene_manifest.error.c_str());
    }
    if (ctx.hero.model_has_skin()) {
        ImGui::Text("Primary entity: clips %u  socket: %s",
            static_cast<unsigned>(ctx.hero.clip_count()),
            ctx.hero.has_socket() ? "yes" : "no");
    }

    if (!ctx.scene_manifest.embedded_lights.empty()) {
        ImGui::Separator();
        ImGui::Text("Embedded lights: %zu", ctx.scene_manifest.embedded_lights.size());
        for (const auto& light : ctx.scene_manifest.embedded_lights) {
            const char* type = (light.type == ModelLight::Type::Directional) ? "Directional"
                             : (light.type == ModelLight::Type::Point)       ? "Point"
                                                                             : "Spot";
            if (light.engine_supported) {
                ImGui::TextColored({0.3f, 1.0f, 0.3f, 1.0f},
                    "  %s '%s': supported", type, light.name.c_str());
            } else {
                ImGui::TextColored({1.0f, 0.7f, 0.2f, 1.0f},
                    "  %s '%s': not shaded (directional-only renderer)",
                    type, light.name.c_str());
            }
        }
    }

    for (const auto& [name, ph] : ctx.scene_manifest.paths) {
        if (ctx.services.paths().path_valid(ph)) {
            ImGui::Text("%s: %.1f m", name.c_str(), ctx.services.paths().path_length(ph));
        }
    }

    ImGui::Separator();

    const Vec3 eye = ctx.camera.eye();
    ImGui::Text("Camera: (%.1f, %.1f, %.1f)", eye.x, eye.y, eye.z);
    ImGui::Text("Target: (%.1f, %.1f, %.1f)",
        ctx.camera.target.x, ctx.camera.target.y, ctx.camera.target.z);

    ImGui::End();
}

#endif
