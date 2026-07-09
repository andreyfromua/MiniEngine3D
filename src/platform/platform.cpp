#include "platform/platform.hpp"

#include <algorithm>
#include <string>

#include <mgl3d/application.hpp>
#include <mgl3d/input.hpp>
#include "core/log_internal.hpp"

#if defined(MGL3D_PLATFORM_WEB)
#include <emscripten.h>
#include <emscripten/html5.h>
#else
#if defined(MGL3D_APPLE_SYSTEM_OPENGL)
#include <OpenGL/gl3.h>
#else
#include <glad/gl.h>
#endif
#include <GLFW/glfw3.h>
#endif

namespace mgl3d::detail {

// ============================================================
// Platform::Impl
// ============================================================

struct Platform::Impl final {
    Logger* logger{nullptr};
    InputSystem* input{nullptr};
    Application* application{nullptr};
    int width{1280};
    int height{720};

#if defined(MGL3D_PLATFORM_WEB)
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context{0};
    bool close_requested{false};
#else
    GLFWwindow* window{nullptr};
    bool glfw_initialized{false};
#endif
};

// ============================================================
// GLFW global state (one active Platform at a time)
// ============================================================

#if !defined(MGL3D_PLATFORM_WEB)

// One active Platform at a time; set during initialize(), cleared during shutdown().
static Platform* s_platform{nullptr};

static void glfw_key_callback(GLFWwindow*, int key, int, int action, int) noexcept {
    if (s_platform) { s_platform->ev_key(key, action); }
}
static void glfw_mouse_button_callback(GLFWwindow*, int button, int action, int) noexcept {
    if (s_platform) { s_platform->ev_mouse_button(button, action); }
}
static void glfw_cursor_pos_callback(GLFWwindow*, double x, double y) noexcept {
    if (s_platform) { s_platform->ev_cursor_pos(x, y); }
}
static void glfw_scroll_callback(GLFWwindow*, double dx, double dy) noexcept {
    if (s_platform) { s_platform->ev_scroll(dx, dy); }
}
static void glfw_char_callback(GLFWwindow*, unsigned int codepoint) {
    if (s_platform) { s_platform->ev_char(codepoint); }
}
static void glfw_focus_callback(GLFWwindow*, int focused) noexcept {
    if (s_platform) { s_platform->ev_focus(focused); }
}
static void glfw_framebuffer_size_callback(GLFWwindow*, int w, int h) noexcept {
    if (s_platform) { s_platform->ev_framebuffer_size(w, h); }
}
static void glfw_error_callback(int code, const char* description) {
    const std::string msg = "GLFW error " + std::to_string(code) + ": "
        + (description ? description : "unknown");
    default_logger().write({LogLevel::error, "platform", msg});
}

// ---- Platform event forwarders (Platform is a friend of InputSystem) ----

void Platform::ev_key(int key, int action) noexcept {
    if (impl_->input && action != GLFW_REPEAT) {
        impl_->input->on_key(key, action == GLFW_PRESS);
    }
}
void Platform::ev_mouse_button(int button, int action) noexcept {
    if (impl_->input) { impl_->input->on_mouse_button(button, action == GLFW_PRESS); }
}
void Platform::ev_cursor_pos(double x, double y) noexcept {
    if (impl_->input) {
        impl_->input->on_mouse_move(static_cast<float>(x), static_cast<float>(y));
    }
}
void Platform::ev_scroll(double dx, double dy) noexcept {
    if (impl_->input) {
        impl_->input->on_scroll(static_cast<float>(dx), static_cast<float>(dy));
    }
}
void Platform::ev_char(unsigned int codepoint) {
    if (impl_->input) { impl_->input->on_char(codepoint); }
}
void Platform::ev_focus(int focused) noexcept {
    if (!focused && impl_->input) { impl_->input->clear_held_state(); }
    if (impl_->application) {
        if (focused) { impl_->application->on_focus_gained(); }
        else { impl_->application->on_focus_lost(); }
    }
}
void Platform::ev_framebuffer_size(int w, int h) noexcept {
    impl_->width = w;
    impl_->height = h;
    if (impl_->application) { impl_->application->on_resize(w, h); }
}

#endif  // !MGL3D_PLATFORM_WEB

// ============================================================
// Platform lifecycle
// ============================================================

Platform::Platform() : impl_(std::make_unique<Impl>()) {}

Platform::~Platform() {
    shutdown();
}

Status Platform::initialize(
    const EngineConfig& config,
    Logger& logger,
    InputSystem& input,
    Application& application
) {
    impl_->logger = &logger;
    impl_->input = &input;
    impl_->application = &application;
    impl_->width = config.display_width;
    impl_->height = config.display_height;

#if defined(MGL3D_PLATFORM_WEB)
    EmscriptenWebGLContextAttributes attr;
    emscripten_webgl_init_context_attributes(&attr);
    attr.alpha = EM_TRUE;
    attr.depth = EM_TRUE;
    attr.stencil = EM_TRUE;
    attr.antialias = EM_TRUE;
    attr.premultipliedAlpha = EM_TRUE;
    attr.preserveDrawingBuffer = EM_FALSE;
    attr.enableExtensionsByDefault = EM_TRUE;
    attr.majorVersion = 2;
    attr.minorVersion = 0;

    emscripten_set_canvas_element_size("#canvas", config.display_width, config.display_height);
    impl_->context = emscripten_webgl_create_context("#canvas", &attr);
    if (impl_->context <= 0) {
        return Status::failure(
            StatusCode::platform_initialization_failed,
            "Unable to create the WebGL2 context"
        );
    }
    if (emscripten_webgl_make_context_current(impl_->context) != EMSCRIPTEN_RESULT_SUCCESS) {
        emscripten_webgl_destroy_context(impl_->context);
        impl_->context = 0;
        return Status::failure(
            StatusCode::platform_initialization_failed,
            "Unable to make the WebGL2 context current"
        );
    }
    logger.write({LogLevel::info, "platform", "WebGL2 canvas context created"});

#else  // native

    s_platform = this;

    glfwSetErrorCallback(glfw_error_callback);

    if (glfwInit() != GLFW_TRUE) {
        s_platform = nullptr;
        return Status::failure(
            StatusCode::platform_initialization_failed,
            "GLFW initialization failed"
        );
    }
    impl_->glfw_initialized = true;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_STENCIL_BITS, 8);
#if defined(__APPLE__)
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
    glfwWindowHint(GLFW_VISIBLE, config.window_visible ? GLFW_TRUE : GLFW_FALSE);

    impl_->window = glfwCreateWindow(
        config.display_width, config.display_height,
        config.application_name.c_str(), nullptr, nullptr
    );
    if (!impl_->window) {
        shutdown();
        return Status::failure(
            StatusCode::platform_initialization_failed,
            "GLFW window/OpenGL 3.3 Core context creation failed"
        );
    }

    glfwMakeContextCurrent(impl_->window);
    glfwSwapInterval(config.vertical_sync ? 1 : 0);

    // On HiDPI / Retina displays the framebuffer size differs from the window
    // (logical) size.  Query it now so width()/height() always return the true
    // pixel dimensions that glViewport must use.
    glfwGetFramebufferSize(impl_->window, &impl_->width, &impl_->height);

    glfwSetKeyCallback(impl_->window, glfw_key_callback);
    glfwSetMouseButtonCallback(impl_->window, glfw_mouse_button_callback);
    glfwSetCursorPosCallback(impl_->window, glfw_cursor_pos_callback);
    glfwSetScrollCallback(impl_->window, glfw_scroll_callback);
    glfwSetCharCallback(impl_->window, glfw_char_callback);
    glfwSetWindowFocusCallback(impl_->window, glfw_focus_callback);
    glfwSetFramebufferSizeCallback(impl_->window, glfw_framebuffer_size_callback);

#if !defined(MGL3D_APPLE_SYSTEM_OPENGL)
    if (gladLoadGL(reinterpret_cast<GLADloadfunc>(glfwGetProcAddress)) == 0) {
        shutdown();
        return Status::failure(
            StatusCode::graphics_initialization_failed,
            "GLAD failed to load OpenGL 3.3 Core functions"
        );
    }
    logger.write({LogLevel::info, "platform", "GLFW OpenGL context created and GLAD initialized"});
#else
    logger.write({LogLevel::warning, "platform",
        "GLFW context created with the Apple system OpenGL fallback; GLAD gate remains pending"});
#endif
#endif  // native

    return Status::success();
}

// ============================================================
// Per-frame operations
// ============================================================

void Platform::poll_events() noexcept {
#if !defined(MGL3D_PLATFORM_WEB)
    glfwPollEvents();
#endif
}

void Platform::poll_gamepads(InputSystem& input) noexcept {
#if !defined(MGL3D_PLATFORM_WEB)
    static constexpr int k_max_gamepad = 4;
    static constexpr int k_max_buttons = 15;
    static constexpr int k_max_axes = 6;

    for (int jid = GLFW_JOYSTICK_1; jid < GLFW_JOYSTICK_1 + k_max_gamepad; ++jid) {
        const int gi = jid - GLFW_JOYSTICK_1;
        const bool connected = glfwJoystickPresent(jid) == GLFW_TRUE;

        if (!connected) {
            bool no_buttons[k_max_buttons]{};
            float no_axes[k_max_axes]{};
            input.update_gamepad(gi, false, no_buttons, k_max_buttons, no_axes, k_max_axes);
            continue;
        }

        bool btn_states[k_max_buttons]{};
        int btn_count = 0;
        const unsigned char* raw_btns = glfwGetJoystickButtons(jid, &btn_count);
        for (int b = 0; b < std::min(btn_count, k_max_buttons); ++b) {
            btn_states[b] = (raw_btns[b] == GLFW_PRESS);
        }

        float axis_values[k_max_axes]{};
        int axis_count = 0;
        const float* raw_axes = glfwGetJoystickAxes(jid, &axis_count);
        for (int a = 0; a < std::min(axis_count, k_max_axes); ++a) {
            axis_values[a] = raw_axes[a];
        }

        input.update_gamepad(gi, true, btn_states, std::min(btn_count, k_max_buttons),
                             axis_values, std::min(axis_count, k_max_axes));
    }
#else
    (void)input;
#endif
}

void Platform::present() noexcept {
#if !defined(MGL3D_PLATFORM_WEB)
    if (impl_->window) { glfwSwapBuffers(impl_->window); }
#endif
}

void Platform::request_close() noexcept {
#if defined(MGL3D_PLATFORM_WEB)
    impl_->close_requested = true;
#else
    if (impl_->window) { glfwSetWindowShouldClose(impl_->window, GLFW_TRUE); }
#endif
}

bool Platform::should_close() const noexcept {
#if defined(MGL3D_PLATFORM_WEB)
    return impl_->close_requested;
#else
    return !impl_->window || glfwWindowShouldClose(impl_->window) == GLFW_TRUE;
#endif
}

double Platform::monotonic_seconds() const noexcept {
#if defined(MGL3D_PLATFORM_WEB)
    return emscripten_get_now() / 1000.0;
#else
    return glfwGetTime();
#endif
}

int Platform::width() const noexcept { return impl_->width; }
int Platform::height() const noexcept { return impl_->height; }

void* Platform::native_window_handle() const noexcept {
#if defined(MGL3D_PLATFORM_WEB)
    return nullptr;
#else
    return impl_->window;
#endif
}

void Platform::notify_ready() noexcept {
    if (impl_->logger) { impl_->logger->write({LogLevel::info, "lifecycle", "MGL3D_READY"}); }
#if defined(MGL3D_PLATFORM_WEB)
    EM_ASM({
        if (document.body) { document.body.dataset.mgl3dReady = 'true'; }
        window.dispatchEvent(new CustomEvent('mgl3d-ready'));
    });
#endif
}

void Platform::notify_complete() noexcept {
    if (impl_->logger) { impl_->logger->write({LogLevel::info, "lifecycle", "MGL3D_COMPLETE"}); }
#if defined(MGL3D_PLATFORM_WEB)
    EM_ASM({
        if (document.body) { document.body.dataset.mgl3dComplete = 'true'; }
        window.dispatchEvent(new CustomEvent('mgl3d-complete'));
    });
#endif
}

void Platform::shutdown() noexcept {
#if defined(MGL3D_PLATFORM_WEB)
    if (impl_->context > 0) {
        emscripten_webgl_make_context_current(0);
        emscripten_webgl_destroy_context(impl_->context);
        impl_->context = 0;
    }
    impl_->close_requested = true;
#else
    s_platform = nullptr;
    if (impl_->window) { glfwDestroyWindow(impl_->window); impl_->window = nullptr; }
    if (impl_->glfw_initialized) { glfwTerminate(); impl_->glfw_initialized = false; }
#endif
    impl_->logger = nullptr;
    impl_->input = nullptr;
    impl_->application = nullptr;
}

}  // namespace mgl3d::detail
