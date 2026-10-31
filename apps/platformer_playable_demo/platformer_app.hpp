#pragma once

// ============================================================
// PlatformerApp — composition root (Facade / GRASP Controller)
// ============================================================
// A thin composition over reused engine_showcase gameplay modules, fixed to a
// single infinite-corridor scene. It owns the systems it aggregates (GRASP
// Creator), orchestrates the demo's boot→run use case (Controller), and depends
// on the UI only through IDemoFrontend (Strategy). engine_showcase is reused,
// never modified.

#include <mgl3d/mgl3d.hpp>

#include "crate_obstacle_system.hpp"
#include "demo_frontend.hpp"
#include "fps_counter.hpp"
#include "hero_controller.hpp"
#include "lighting_controller.hpp"
#include "orbit_camera.hpp"
#include "particle_fx_controller.hpp"
#include "scene_loader.hpp"
#include "shuriken_projectile_system.hpp"

#include <memory>
#include <string>
#include <vector>

class PlatformerApp final : public mgl3d::Application {
public:
    explicit PlatformerApp(std::string scene_path);

    mgl3d::Status on_initialize(mgl3d::EngineServices& services) override;
    void on_fixed_update(const mgl3d::FixedUpdateContext& ctx) override;
    void on_frame(const mgl3d::FrameContext& ctx) override;
    void on_imgui() noexcept override;
    void on_resize(int width, int height) noexcept override;
    void on_shutdown() noexcept override;

private:
    mgl3d::Status load_scene(mgl3d::EngineServices& services, const std::string& path);
    void setup_infinite_corridor(mgl3d::EngineServices& services);
    void update_infinite_corridor();

    mgl3d::EngineServices* services_{nullptr};
    std::string scene_path_;

    // A one-entry registry keeps the reused frontend/DrawContext contract happy
    // without a multi-scene switcher.
    SceneRegistry single_scene_registry_;

    int viewport_w_{1280};
    int viewport_h_{720};

    OrbitCamera camera_;
    Vec2  prev_mouse_{};
    bool  left_dragging_{false};
    bool  right_dragging_{false};

    SceneLoader   loader_;
    SceneManifest scene_manifest_;

    std::vector<int> tile_segment_indices_;
    float tile_length_{0.0f};
    float tile_center_x_{0.0f};
    float tile_off0_{0.0f};
    float tile_off1_{0.0f};
    bool  tile_placed_{false};

    CrateObstacleSystem      crate_obstacles_;
    HeroController           hero_controller_;
    ParticleFxController     particle_fx_;
    ShurikenProjectileSystem shuriken_projectiles_;
    LightingController       lighting_;
    FpsCounter               fps_counter_;

    std::vector<RenderSubmission> submissions_;

    std::unique_ptr<IDemoFrontend> frontend_;
};
