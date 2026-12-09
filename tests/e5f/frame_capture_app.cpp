// Frame capture (EngineServices::capture_frame): opens a hidden window, lets
// the engine clear it to a known colour, draws a red debug line across the top
// half, and reads the frame back: the line must be in the top half of the image
// (rows are top first). Also checks that capturing outside on_imgui is refused.
// Needs a display (label graphics).
#include <mgl3d/mgl3d.hpp>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", what);
        ++failures;
    }
}

class CaptureApp final : public mgl3d::Application {
public:
    mgl3d::Status on_initialize(mgl3d::EngineServices& services) override {
        services_ = &services;
        if (const mgl3d::Status s = services.render().register_built_in_shaders(); !s) {
            return s;
        }
        return services.render().compile_programs();  // debug lines need mgl3d.debug_draw
    }
    void on_fixed_update(const mgl3d::FixedUpdateContext&) override {}

    void on_frame(const mgl3d::FrameContext&) override {
        std::vector<std::uint8_t> rgba;
        int w = 0;
        int h = 0;
        const mgl3d::Status s = services_->capture_frame(rgba, w, h);
        check(!s && s.code() == mgl3d::StatusCode::invalid_state, "capture outside on_imgui is refused");
        check(w == 0 && h == 0, "refused capture reports no size");

        // Identity camera: NDC y = +0.5 is a quarter of the way down the image.
        mgl3d::RenderSystem& renderer = services_->render();
        renderer.clear_debug_submissions();
        renderer.submit_debug_line({-1.0f, 0.5f, 0.0f}, {1.0f, 0.5f, 0.0f}, mgl3d::Color{1.0f, 0.0f, 0.0f, 1.0f});
        mgl3d::RenderViewDesc view;
        std::vector<mgl3d::RenderSubmission> none;
        (void)renderer.build_view(view, none);
    }

    void on_imgui() noexcept override {
        if (++frames_ < 2) {
            return;  // let the first frame settle
        }
        std::vector<std::uint8_t> rgba;
        int w = 0;
        int h = 0;
        const mgl3d::Status s = services_->capture_frame(rgba, w, h);
        check(static_cast<bool>(s), "capture in on_imgui succeeds");
        check(w > 0 && h > 0, "capture reports the framebuffer size");
        check(rgba.size() == static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4u, "RGBA8 buffer size");
        if (rgba.empty()) {
            return;
        }
        // The engine cleared the frame to the configured colour (0.2, 0.4, 0.8)
        // and drew its floor grid and axes with the identity camera, which puts
        // lines on the centre row and column; the red line is a quarter down.
        const auto at = [&](int x, int y) {
            return (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4u;
        };
        const auto is_clear = [&](std::size_t i) {
            return std::abs(rgba[i] - 51) <= 3 && std::abs(rgba[i + 1] - 102) <= 3 && std::abs(rgba[i + 2] - 204) <= 3;
        };
        const auto is_red = [&](std::size_t i) { return rgba[i] > 150 && rgba[i + 1] < 80 && rgba[i + 2] < 80; };
        const auto red_near_row = [&](int x, int y) {
            for (int dy = -1; dy <= 1; ++dy) {
                if (is_red(at(x, y + dy))) {
                    return true;
                }
            }
            return false;
        };
        std::size_t clear = 0;
        for (std::size_t i = 0; i < rgba.size(); i += 4) {
            clear += is_clear(i) ? 1u : 0u;
        }
        const double clear_share = static_cast<double>(clear) / static_cast<double>(rgba.size() / 4u);
        std::printf("captured %dx%d, %.1f%% clear colour\n", w, h, clear_share * 100.0);
        check(is_clear(at(w / 4, 3 * h / 8)) && is_clear(at(3 * w / 4, 3 * h / 4)), "off-line pixels are the clear colour");
        check(clear_share > 0.9, "most of the frame is the clear colour");
        check(red_near_row(w / 4, h / 4) && red_near_row(3 * w / 4, h / 4), "the line is a quarter of the way down");
        check(!red_near_row(w / 4, 3 * h / 4), "nothing red at the mirrored row (rows are top first)");
        captured_ = true;
    }

    void on_shutdown() noexcept override { services_ = nullptr; }

    bool captured_{false};

private:
    mgl3d::EngineServices* services_{nullptr};
    int frames_{0};
};

}  // namespace

int main() {
    mgl3d::EngineConfig config;
    config.application_name = "frame capture test";
    config.display_width = 320;
    config.display_height = 200;
    config.window_visible = false;
    config.vertical_sync = false;
    config.maximum_frames = 4;
    config.audio_enabled = false;
    config.clear_color = {0.2f, 0.4f, 0.8f, 1.0f};

    CaptureApp app;
    mgl3d::Engine engine;
    const mgl3d::Status status = engine.initialize(app, config);
    if (!status) {
        std::fprintf(stderr, "engine initialization failed: %s\n", status.message().c_str());
        return 2;
    }
    const int code = engine.run();
    check(code == 0, "engine ran");
    check(app.captured_, "a frame was captured");
    if (failures == 0) {
        std::puts("frame capture: all checks passed");
    }
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
