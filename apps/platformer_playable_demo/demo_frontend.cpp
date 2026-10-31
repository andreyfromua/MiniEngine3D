#include "demo_frontend.hpp"

#include "showcase_gui_controller.hpp"

#include <memory>

using namespace mgl3d;

namespace {

// ImGui-backed frontend (native). Adapter over the reused ShowcaseGuiController,
// which already compiles to a no-op when built without the ImGui/native backend.
class ImGuiDemoFrontend final : public IDemoFrontend {
public:
    bool initialize(EngineServices& services) override {
        return gui_.initialize(services);
    }

    void handle_shortcuts(const InputSnapshot& snap) override {
        gui_.handle_shortcuts(snap);
    }

    void draw(DemoFrontendContext& ctx) override {
        ShowcaseGuiController::DrawContext gui_ctx{
            ctx.services,
            ctx.scene_registry,
            ctx.current_scene_idx,
            ctx.scene_manifest,
            ctx.lighting,
            ctx.hero,
            ctx.particles,
            ctx.fps,
            ctx.camera,
            ctx.viewport_width,
            ctx.viewport_height,
        };
        gui_.render(gui_ctx);
    }

    void shutdown() override { gui_.shutdown(); }

    [[nodiscard]] bool captures_pointer() const override {
        return gui_.wants_mouse_capture();
    }
    [[nodiscard]] int render_mode() const override { return gui_.render_mode(); }
    [[nodiscard]] bool debug_overlays_enabled() const override {
        return gui_.path_debug_visible() || gui_.bounds_visible()
            || gui_.obstacle_vectors_visible() || gui_.diagnostics_visible();
    }

private:
    ShowcaseGuiController gui_;
};

// No-UI frontend (web / headless). Fixed, sensible presentation defaults.
class NullDemoFrontend final : public IDemoFrontend {
public:
    bool initialize(EngineServices&) override { return true; }
    void handle_shortcuts(const InputSnapshot&) override {}
    void draw(DemoFrontendContext&) override {}
    void shutdown() override {}

    [[nodiscard]] bool captures_pointer() const override { return false; }
    [[nodiscard]] int render_mode() const override { return 3; }  // full PBR
    [[nodiscard]] bool debug_overlays_enabled() const override { return false; }
};

}  // namespace

std::unique_ptr<IDemoFrontend> make_demo_frontend() {
    // On web there is no GLFW window for the ImGui backend, so the demo runs the
    // null frontend; native builds get the full ImGui panels.
#if defined(MGL3D_DEMO_IMGUI) && !defined(MGL3D_PLATFORM_WEB)
    return std::make_unique<ImGuiDemoFrontend>();
#else
    return std::make_unique<NullDemoFrontend>();
#endif
}
