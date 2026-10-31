#include "platform/platform.hpp"

#include <algorithm>
#include <string>

#include <mgl3d/application.hpp>
#include <mgl3d/input.hpp>
#include "core/log_internal.hpp"

#if defined(MGL3D_PLATFORM_WEB)
#include <emscripten.h>
#include <emscripten/html5.h>
#include <GLES3/gl3.h>   // glGetString for post-creation context diagnostics
#include <unordered_map>
#include "platform/web_env.hpp"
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

#if defined(MGL3D_PLATFORM_WEB)
// ---- Web (Emscripten HTML5) input forwarding --------------------------------
// The engine has no GLFW window on web, so browser DOM events are translated to
// the same engine KeyCode/MouseButton values (which mirror GLFW codes) and fed
// through the identical InputSystem path. Action encodes press=1, release=0.

static Platform* s_platform{nullptr};

void Platform::ev_key(int key, int action) noexcept {
    if (impl_->input && action != 2 /*repeat*/) {
        impl_->input->on_key(key, action == 1);
    }
}
void Platform::ev_mouse_button(int button, int action) noexcept {
    if (impl_->input) { impl_->input->on_mouse_button(button, action == 1); }
}
void Platform::ev_cursor_pos(double x, double y) noexcept {
    if (impl_->input) { impl_->input->on_mouse_move(static_cast<float>(x), static_cast<float>(y)); }
}
void Platform::ev_scroll(double dx, double dy) noexcept {
    if (impl_->input) { impl_->input->on_scroll(static_cast<float>(dx), static_cast<float>(dy)); }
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

// DOM keyCode -> engine KeyCode (== GLFW). Letters/digits/space already match;
// arrows, escape, modifiers, and function keys need remapping.
static int web_dom_to_engine_key(int dom) noexcept {
    switch (dom) {
        case 37: return 263;  // ArrowLeft
        case 38: return 265;  // ArrowUp
        case 39: return 262;  // ArrowRight
        case 40: return 264;  // ArrowDown
        case 27: return 256;  // Escape
        case 16: return 340;  // Shift
        case 17: return 341;  // Control
        case 18: return 342;  // Alt
        default: break;
    }
    if (dom >= 65 && dom <= 90) { return dom; }             // A-Z
    if (dom >= 48 && dom <= 57) { return dom; }             // 0-9
    if (dom == 32) { return 32; }                           // Space
    if (dom >= 112 && dom <= 123) { return 290 + (dom - 112); }  // F1-F12
    return -1;
}

static EM_BOOL web_key_cb(int type, const EmscriptenKeyboardEvent* e, void*) {
    if (!s_platform) { return EM_FALSE; }
    const int k = web_dom_to_engine_key(static_cast<int>(e->keyCode));
    if (k < 0) { return EM_FALSE; }
    s_platform->ev_key(k, type == EMSCRIPTEN_EVENT_KEYDOWN ? 1 : 0);
    return EM_TRUE;  // consume (prevents page scroll on arrows/space)
}
static EM_BOOL web_mouse_cb(int type, const EmscriptenMouseEvent* e, void*) {
    if (!s_platform) { return EM_FALSE; }
    if (type == EMSCRIPTEN_EVENT_MOUSEMOVE) {
        s_platform->ev_cursor_pos(e->targetX, e->targetY);
    } else {
        // DOM button 0=left,1=middle,2=right -> engine Left=0,Right=1,Middle=2.
        const int btn = e->button == 1 ? 2 : (e->button == 2 ? 1 : 0);
        s_platform->ev_mouse_button(btn, type == EMSCRIPTEN_EVENT_MOUSEDOWN ? 1 : 0);
    }
    return EM_TRUE;
}
static EM_BOOL web_wheel_cb(int, const EmscriptenWheelEvent* e, void*) {
    if (!s_platform) { return EM_FALSE; }
    // Normalize to GLFW-style notch magnitude; up (deltaY<0) = zoom in (+1).
    const double dy = e->deltaY > 0.0 ? -1.0 : (e->deltaY < 0.0 ? 1.0 : 0.0);
    s_platform->ev_scroll(0.0, dy);
    return EM_TRUE;
}
static EM_BOOL web_focus_cb(int type, const EmscriptenFocusEvent*, void*) {
    if (s_platform) { s_platform->ev_focus(type == EMSCRIPTEN_EVENT_FOCUS ? 1 : 0); }
    return EM_TRUE;
}

// ---- Mobile detection (single source of truth) ----------------------------
// Phones/tablets have limited GPU memory and fill rate, so several web-only
// downgrades key off this (texture downsampling in the GLB loader, the DPR cap
// below). Desktop browsers are left at full quality. UA + coarse-pointer/touch
// heuristic; iPads reporting a desktop UA have the headroom, so counting them as
// desktop is fine. Double-quoted JS strings only: single quotes would be lexed as
// C++ character constants inside EM_JS.
EM_JS(int, mgl3d_web_is_mobile_probe, (), {
    try {
        var ua = (navigator && navigator.userAgent) ? navigator.userAgent : "";
        var uaMobile = /Mobi|Android|iPhone|iPad|iPod|IEMobile|Opera Mini|BlackBerry/i.test(ua);
        var coarse = (typeof matchMedia === "function") && matchMedia("(pointer: coarse)").matches;
        var touch  = ((navigator && navigator.maxTouchPoints) || 0) > 0;
        return (uaMobile || (coarse && touch)) ? 1 : 0;
    } catch (e) { return 0; }
});

bool web_is_mobile() noexcept {
    static const bool mobile = mgl3d_web_is_mobile_probe() != 0;
    return mobile;
}

// ---- HiDPI canvas sizing --------------------------------------------------
// Match the canvas drawing buffer to its CSS size × devicePixelRatio so the
// scene renders at the display's true resolution with the correct aspect,
// instead of a fixed 1280×720 stretched by CSS. On mobile the DPR is capped so
// very high-density phone screens do not overwhelm the fill-rate-heavy PBR pass
// or exhaust GPU memory; desktop browsers render at their full DPR.
void web_sync_canvas_size(Platform* self) {
    double css_w = 0.0, css_h = 0.0;
    emscripten_get_element_css_size("#canvas", &css_w, &css_h);
    if (css_w < 1.0) { css_w = 1280.0; }
    if (css_h < 1.0) { css_h = 720.0; }
    double dpr = emscripten_get_device_pixel_ratio();
    if (dpr < 1.0) { dpr = 1.0; }
    // Cap DPR on MOBILE only: the backbuffer is dpr^2 pixels, so a 3x phone at full
    // DPR is a large fill-rate and memory cost (and a context-loss risk). 1.5x keeps
    // it crisp while cutting the backbuffer ~75% versus 3x. Desktop browsers have
    // the headroom and render at their full DPR (Retina stays sharp).
    if (web_is_mobile() && dpr > 1.5) { dpr = 1.5; }
    const int bw = static_cast<int>(css_w * dpr + 0.5);
    const int bh = static_cast<int>(css_h * dpr + 0.5);
    emscripten_set_canvas_element_size("#canvas", bw, bh);
    self->ev_framebuffer_size(bw, bh);
}

static EM_BOOL web_resize_cb(int, const EmscriptenUiEvent*, void*) {
    if (s_platform) { web_sync_canvas_size(s_platform); }
    return EM_TRUE;
}

// ---- Touch input (mobile) -------------------------------------------------
// The bottom band of the screen is a virtual gamepad; touches there map to the
// same engine keys as the on-screen buttons drawn by the shell. Multi-touch is
// supported (e.g. hold Right + Jump) via a per-touch-id key map.
static std::unordered_map<long, int> s_touch_keys;

static int web_touch_zone_key(double nx, double ny) noexcept {
    if (ny < 0.60) { return -1; }         // top area reserved for viewing
    if (nx < 0.16) { return 263; }        // ◀ Left
    if (nx < 0.32) { return 262; }        // ▶ Right
    if (nx > 0.84) { return 265; }        // ▲ Up (jump)
    if (nx > 0.68) { return 32;  }        // ✦ Space (throw)
    return -1;
}

static EM_BOOL web_touch_cb(int type, const EmscriptenTouchEvent* e, void*) {
    if (!s_platform || !e) { return EM_FALSE; }
    double css_w = 0.0, css_h = 0.0;
    emscripten_get_element_css_size("#canvas", &css_w, &css_h);
    if (css_w < 1.0) { css_w = 1.0; }
    if (css_h < 1.0) { css_h = 1.0; }

    for (int i = 0; i < e->numTouches; ++i) {
        const EmscriptenTouchPoint& t = e->touches[i];
        if (!t.isChanged) { continue; }
        const auto it = s_touch_keys.find(t.identifier);

        if (type == EMSCRIPTEN_EVENT_TOUCHEND || type == EMSCRIPTEN_EVENT_TOUCHCANCEL) {
            if (it != s_touch_keys.end()) {
                s_platform->ev_key(it->second, 0);
                s_touch_keys.erase(it);
            }
            continue;
        }

        // TOUCHSTART or TOUCHMOVE: (re)evaluate the button under this finger. A held
        // finger jitters and fires TOUCHMOVE constantly, so we must NOT release on
        // move — only when the finger actually slides onto a *different* zone (or off
        // the pad). Releasing on every move is what made the controls feel dead.
        const int key = web_touch_zone_key(
            static_cast<double>(t.targetX) / css_w,
            static_cast<double>(t.targetY) / css_h);
        const int prev = (it != s_touch_keys.end()) ? it->second : -1;
        if (key == prev) { continue; }                    // same button (or still off-pad): hold
        if (prev >= 0) { s_platform->ev_key(prev, 0); }   // slid off the previous button
        if (key >= 0) {
            s_platform->ev_key(key, 1);
            s_touch_keys[t.identifier] = key;
        } else if (it != s_touch_keys.end()) {
            s_touch_keys.erase(it);                        // slid into the view area
        }
    }
    return EM_TRUE;
}

void Platform::install_web_input() noexcept {
    s_platform = this;
    // Keyboard on the window so it works without an explicit canvas click.
    emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, web_key_cb);
    emscripten_set_keyup_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, web_key_cb);
    // Pointer on the canvas so coordinates are canvas-relative.
    emscripten_set_mousedown_callback("#canvas", nullptr, EM_TRUE, web_mouse_cb);
    emscripten_set_mouseup_callback("#canvas", nullptr, EM_TRUE, web_mouse_cb);
    emscripten_set_mousemove_callback("#canvas", nullptr, EM_TRUE, web_mouse_cb);
    emscripten_set_wheel_callback("#canvas", nullptr, EM_TRUE, web_wheel_cb);
    emscripten_set_blur_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, web_focus_cb);
    emscripten_set_focus_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, web_focus_cb);
    // Touch (mobile virtual gamepad).
    emscripten_set_touchstart_callback("#canvas", nullptr, EM_TRUE, web_touch_cb);
    emscripten_set_touchend_callback("#canvas", nullptr, EM_TRUE, web_touch_cb);
    emscripten_set_touchmove_callback("#canvas", nullptr, EM_TRUE, web_touch_cb);
    emscripten_set_touchcancel_callback("#canvas", nullptr, EM_TRUE, web_touch_cb);
    // HiDPI: size the canvas now and on every window resize / orientation change.
    emscripten_set_resize_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, EM_TRUE, web_resize_cb);
    web_sync_canvas_size(this);
}
#endif  // MGL3D_PLATFORM_WEB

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
    // No MSAA on web: a multisampled backbuffer at the HiDPI canvas size is a
    // leading cause of WebGL2 context loss on memory-limited mobile GPUs (the
    // context then hands back null shaders and shaderSource throws). Edges are
    // slightly softer without it, but the demo stays alive on phones.
    attr.antialias = EM_FALSE;
    attr.premultipliedAlpha = EM_TRUE;
    attr.preserveDrawingBuffer = EM_FALSE;
    attr.enableExtensionsByDefault = EM_TRUE;
    // Fail fast (return null) rather than silently handing back a lost context if
    // the browser can't honour the request — we check for that below.
    attr.failIfMajorPerformanceCaveat = EM_FALSE;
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
    // A handle can come back "valid" yet already lost on some drivers. Probe it
    // with a real GL query before anyone compiles a shader, so a dead-on-arrival
    // context is reported here (with the device string) instead of surfacing later
    // as an opaque "shaderSource must be an instance of WebGLShader" TypeError.
    if (emscripten_is_webgl_context_lost(impl_->context)) {
        emscripten_webgl_destroy_context(impl_->context);
        impl_->context = 0;
        return Status::failure(
            StatusCode::platform_initialization_failed,
            "WebGL2 context was lost immediately after creation"
        );
    }
    {
        const char* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        const char* version  = reinterpret_cast<const char*>(glGetString(GL_VERSION));
        logger.write({LogLevel::info, "platform",
            std::string("WebGL2 context created — renderer: ")
                + (renderer ? renderer : "?") + ", version: " + (version ? version : "?")});
    }
    install_web_input();  // impl_->input already set above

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
