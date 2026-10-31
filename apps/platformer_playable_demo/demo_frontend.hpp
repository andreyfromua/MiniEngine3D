#pragma once

// ============================================================
// Demo frontend — presentation/UI Strategy seam
// ============================================================
// The composition root (`PlatformerApp`) talks to the UI/diagnostics layer only
// through `IDemoFrontend`, so it never branches on native-vs-web inline. A
// factory selects the concrete strategy per platform (GRASP: Pure Fabrication +
// Indirection / Protected Variations; GoF: Strategy + Adapter + Factory):
//   * ImGuiDemoFrontend — native, adapts the reused ShowcaseGuiController.
//   * NullDemoFrontend  — web / headless: no panels, sensible fixed defaults.

#include <mgl3d/mgl3d.hpp>

#include "fps_counter.hpp"
#include "hero_controller.hpp"
#include "lighting_controller.hpp"
#include "orbit_camera.hpp"
#include "particle_fx_controller.hpp"
#include "scene_loader.hpp"

#include <memory>

// Everything the frontend needs to draw a frame's panels. Mirrors the reused
// ShowcaseGuiController::DrawContext so the native adapter can forward directly.
struct DemoFrontendContext {
    mgl3d::EngineServices& services;
    const SceneRegistry&   scene_registry;
    int                    current_scene_idx;
    const SceneManifest&   scene_manifest;
    LightingController&    lighting;
    HeroController&        hero;
    ParticleFxController&  particles;
    const FpsCounter&      fps;
    const OrbitCamera&     camera;
    int                    viewport_width;
    int                    viewport_height;
};

class IDemoFrontend {
public:
    virtual ~IDemoFrontend() = default;

    virtual bool initialize(mgl3d::EngineServices& services) = 0;
    virtual void handle_shortcuts(const mgl3d::InputSnapshot& snap) = 0;
    virtual void draw(DemoFrontendContext& ctx) = 0;   // called from on_imgui
    virtual void shutdown() = 0;

    // The composition root asks the frontend for platform-varying presentation
    // state instead of owning UI details itself.
    [[nodiscard]] virtual bool captures_pointer() const = 0;
    [[nodiscard]] virtual int  render_mode() const = 0;      // 0=wire 1=solid 2=tex 3=PBR
    [[nodiscard]] virtual bool debug_overlays_enabled() const = 0;
};

// Factory Method: build the frontend appropriate to the build/platform.
[[nodiscard]] std::unique_ptr<IDemoFrontend> make_demo_frontend();
