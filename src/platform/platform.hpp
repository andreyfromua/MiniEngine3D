#pragma once

#include <memory>

#include <mgl3d/engine.hpp>
#include <mgl3d/input.hpp>
#include <mgl3d/log.hpp>
#include <mgl3d/status.hpp>

namespace mgl3d::detail {

class Platform final {
public:
    Platform();
    ~Platform();

    Platform(const Platform&) = delete;
    Platform& operator=(const Platform&) = delete;

    [[nodiscard]] Status initialize(
        const EngineConfig& config,
        Logger& logger,
        InputSystem& input,
        Application& application
    );

    void poll_events() noexcept;
    void present() noexcept;
    void request_close() noexcept;
    void poll_gamepads(InputSystem& input) noexcept;

    [[nodiscard]] bool should_close() const noexcept;
    [[nodiscard]] double monotonic_seconds() const noexcept;

    void notify_ready() noexcept;
    void notify_complete() noexcept;
    void shutdown() noexcept;

    // Current window dimensions in logical pixels.
    [[nodiscard]] int width() const noexcept;
    [[nodiscard]] int height() const noexcept;

    // GLFWwindow* on native; nullptr on web.
    [[nodiscard]] void* native_window_handle() const noexcept;

    // Event forwarders called by static GLFW callbacks (Platform is a friend of InputSystem).
    void ev_key(int key, int action) noexcept;
    void ev_mouse_button(int button, int action) noexcept;
    void ev_cursor_pos(double x, double y) noexcept;
    void ev_scroll(double dx, double dy) noexcept;
    void ev_char(unsigned int codepoint);
    void ev_focus(int focused) noexcept;
    void ev_framebuffer_size(int w, int h) noexcept;

#if defined(MGL3D_PLATFORM_WEB)
    // Register Emscripten HTML5 keyboard/mouse/wheel callbacks (web has no GLFW).
    void install_web_input() noexcept;
#endif

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace mgl3d::detail
