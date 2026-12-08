// Frame capture (EngineServices::capture_frame): opens a hidden window, lets
// the engine clear it to a known colour, and reads the frame back. Also checks
// that capturing outside on_imgui is refused. Needs a display (label graphics).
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
        return mgl3d::Status::success();
    }
    void on_fixed_update(const mgl3d::FixedUpdateContext&) override {}

    void on_frame(const mgl3d::FrameContext&) override {
        std::vector<std::uint8_t> rgba;
        int w = 0;
        int h = 0;
        const mgl3d::Status s = services_->capture_frame(rgba, w, h);
        check(!s && s.code() == mgl3d::StatusCode::invalid_state, "capture outside on_imgui is refused");
        check(w == 0 && h == 0, "refused capture reports no size");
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
        // The engine cleared the frame to the configured colour (0.2, 0.4, 0.8).
        const std::size_t centre = (static_cast<std::size_t>(h / 2) * static_cast<std::size_t>(w) + static_cast<std::size_t>(w / 2)) * 4u;
        const int r = rgba[centre];
        const int g = rgba[centre + 1];
        const int b = rgba[centre + 2];
        std::printf("captured %dx%d, centre pixel %d %d %d\n", w, h, r, g, b);
        check(std::abs(r - 51) <= 3 && std::abs(g - 102) <= 3 && std::abs(b - 204) <= 3, "centre pixel is the clear colour");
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
