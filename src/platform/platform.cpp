#include "platform/platform.hpp"

#include <string>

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

struct Platform::Impl final {
    Logger* logger{nullptr};
#if defined(MGL3D_PLATFORM_WEB)
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context{0};
    bool close_requested{false};
#else
    GLFWwindow* window{nullptr};
    bool glfw_initialized{false};
#endif
};

Platform::Platform() : impl_(std::make_unique<Impl>()) {}

Platform::~Platform() {
    shutdown();
}

Status Platform::initialize(const EngineConfig& config, Logger& logger) {
    impl_->logger = &logger;

#if defined(MGL3D_PLATFORM_WEB)
    EmscriptenWebGLContextAttributes attributes;
    emscripten_webgl_init_context_attributes(&attributes);
    attributes.alpha = EM_TRUE;
    attributes.depth = EM_TRUE;
    attributes.stencil = EM_FALSE;
    attributes.antialias = EM_TRUE;
    attributes.premultipliedAlpha = EM_TRUE;
    attributes.preserveDrawingBuffer = EM_FALSE;
    attributes.enableExtensionsByDefault = EM_TRUE;
    attributes.majorVersion = 2;
    attributes.minorVersion = 0;

    emscripten_set_canvas_element_size("#canvas", config.display_width, config.display_height);
    impl_->context = emscripten_webgl_create_context("#canvas", &attributes);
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
#else
    glfwSetErrorCallback([](const int code, const char* description) {
        const std::string message = "GLFW error " + std::to_string(code) + ": "
            + (description != nullptr ? description : "unknown error");
        default_logger().write({LogLevel::error, "platform", message});
    });

    if (glfwInit() != GLFW_TRUE) {
        return Status::failure(
            StatusCode::platform_initialization_failed,
            "GLFW initialization failed"
        );
    }
    impl_->glfw_initialized = true;

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#if defined(__APPLE__)
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
    glfwWindowHint(GLFW_VISIBLE, config.window_visible ? GLFW_TRUE : GLFW_FALSE);

    impl_->window = glfwCreateWindow(
        config.display_width,
        config.display_height,
        config.application_name.c_str(),
        nullptr,
        nullptr
    );
    if (impl_->window == nullptr) {
        shutdown();
        return Status::failure(
            StatusCode::platform_initialization_failed,
            "GLFW window/OpenGL 3.3 Core context creation failed"
        );
    }

    glfwMakeContextCurrent(impl_->window);
    glfwSwapInterval(config.vertical_sync ? 1 : 0);

#if !defined(MGL3D_APPLE_SYSTEM_OPENGL)
    const int glad_version = gladLoadGL(reinterpret_cast<GLADloadfunc>(glfwGetProcAddress));
    if (glad_version == 0) {
        shutdown();
        return Status::failure(
            StatusCode::graphics_initialization_failed,
            "GLAD failed to load OpenGL 3.3 Core functions"
        );
    }
    logger.write({LogLevel::info, "platform", "GLFW OpenGL context created and GLAD initialized"});
#else
    logger.write({LogLevel::warning, "platform", "GLFW context created with the Apple system OpenGL fallback; GLAD gate remains pending"});
#endif
#endif

    return Status::success();
}

void Platform::poll_events() noexcept {
#if !defined(MGL3D_PLATFORM_WEB)
    glfwPollEvents();
#endif
}

void Platform::present() noexcept {
#if !defined(MGL3D_PLATFORM_WEB)
    if (impl_->window != nullptr) {
        glfwSwapBuffers(impl_->window);
    }
#endif
}

void Platform::request_close() noexcept {
#if defined(MGL3D_PLATFORM_WEB)
    impl_->close_requested = true;
#else
    if (impl_->window != nullptr) {
        glfwSetWindowShouldClose(impl_->window, GLFW_TRUE);
    }
#endif
}

bool Platform::should_close() const noexcept {
#if defined(MGL3D_PLATFORM_WEB)
    return impl_->close_requested;
#else
    return impl_->window == nullptr || glfwWindowShouldClose(impl_->window) == GLFW_TRUE;
#endif
}

double Platform::monotonic_seconds() const noexcept {
#if defined(MGL3D_PLATFORM_WEB)
    return emscripten_get_now() / 1000.0;
#else
    return glfwGetTime();
#endif
}

void Platform::notify_ready() noexcept {
    if (impl_->logger != nullptr) {
        impl_->logger->write({LogLevel::info, "lifecycle", "MGL3D_READY"});
    }
#if defined(MGL3D_PLATFORM_WEB)
    EM_ASM({
        if (document.body) {
            document.body.dataset.mgl3dReady = 'true';
        }
        window.dispatchEvent(new CustomEvent('mgl3d-ready'));
    });
#endif
}

void Platform::notify_complete() noexcept {
    if (impl_->logger != nullptr) {
        impl_->logger->write({LogLevel::info, "lifecycle", "MGL3D_COMPLETE"});
    }
#if defined(MGL3D_PLATFORM_WEB)
    EM_ASM({
        if (document.body) {
            document.body.dataset.mgl3dComplete = 'true';
        }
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
    if (impl_->window != nullptr) {
        glfwDestroyWindow(impl_->window);
        impl_->window = nullptr;
    }
    if (impl_->glfw_initialized) {
        glfwTerminate();
        impl_->glfw_initialized = false;
    }
#endif
    impl_->logger = nullptr;
}

}  // namespace mgl3d::detail
