#pragma once

#include <mgl3d/mgl3d.hpp>

#include "fps_counter.hpp"
#include "hero_controller.hpp"
#include "lighting_controller.hpp"
#include "orbit_camera.hpp"
#include "particle_fx_controller.hpp"
#include "scene_loader.hpp"

#include <optional>
#include <string>

class ShowcaseGuiController {
public:
    struct DrawContext {
        mgl3d::EngineServices& services;
        const SceneRegistry& scene_registry;
        int current_scene_idx{-1};
        const SceneManifest& scene_manifest;
        LightingController& lighting;
        HeroController& hero;
        ParticleFxController& particles;
        const FpsCounter& fps;
        const OrbitCamera& camera;
        int viewport_width{1};
        int viewport_height{1};
    };

    bool initialize(mgl3d::EngineServices& services);
    void shutdown() noexcept;
    void render(DrawContext& ctx) noexcept;
    void handle_shortcuts(const mgl3d::InputSnapshot& snap) noexcept;

    [[nodiscard]] bool wants_mouse_capture() const noexcept;
    [[nodiscard]] std::optional<std::string> consume_scene_switch_request();

    [[nodiscard]] bool diagnostics_visible() const noexcept { return show_diagnostic_; }
    [[nodiscard]] bool path_debug_visible() const noexcept { return show_path_debug_; }
    [[nodiscard]] bool bounds_visible() const noexcept { return show_bounds_; }
    [[nodiscard]] bool obstacle_vectors_visible() const noexcept { return show_obstacle_vectors_; }
    [[nodiscard]] int render_mode() const noexcept { return render_mode_; }

private:
    bool initialized_{false};

    bool show_diagnostic_{true};
    bool show_lighting_{true};
    bool show_animation_{true};
    bool show_particles_{true};
    bool show_render_modes_{true};
    bool show_scene_panel_{true};
    bool show_debug_panel_{true};
    bool show_path_debug_{false};
    bool show_bounds_{false};
    bool show_obstacle_vectors_{false};
    int render_mode_{3};

    std::optional<std::string> scene_switch_request_;

#if defined(MGL3D_SHOWCASE_IMGUI) && !defined(MGL3D_PLATFORM_WEB)
    void draw_axis_labels(const DrawContext& ctx);
    void draw_scene_panel(const DrawContext& ctx);
    void draw_debug_panel();
    void draw_render_mode_panel(const DrawContext& ctx);
    void draw_lighting_panel(DrawContext& ctx);
    void draw_animation_panel(DrawContext& ctx);
    void draw_particle_panel(DrawContext& ctx);
    void draw_diagnostic_panel(const DrawContext& ctx);
#endif
};
