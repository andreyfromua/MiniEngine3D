#include <mgl3d/engine.hpp>

#include <algorithm>
#include <string>
#include <utility>

#include <mgl3d/version.hpp>

#include "core/log_internal.hpp"
#include "platform/platform.hpp"
#include "render/clear_frame_renderer.hpp"

#if defined(MGL3D_PLATFORM_WEB)
#include <emscripten.h>
#endif

namespace mgl3d {

struct Engine::Impl final {
    detail::Platform platform{};
    detail::ClearFrameRenderer renderer{};
    EngineConfig config{};
    Logger* logger{nullptr};
    Application* application{nullptr};
    EngineServices* services{nullptr};
    EngineState state{EngineState::uninitialized};
    bool application_started{false};
    bool exit_requested{false};
    double start_seconds{0.0};
    double previous_seconds{0.0};
    double accumulator_seconds{0.0};
    std::uint64_t tick_index{0};
    std::uint64_t frame_index{0};

    void log(const LogLevel level, const std::string_view category, const std::string_view message) const {
        if (logger != nullptr) {
            logger->write({level, category, message});
        }
    }

    void cleanup(const bool notify_complete) noexcept {
        if (state == EngineState::terminated || state == EngineState::uninitialized) {
            return;
        }

        state = EngineState::shutting_down;
        if (application_started && application != nullptr) {
            application->on_shutdown();
            application_started = false;
        }
        renderer.shutdown();
        if (renderer.live_resource_count() == 0) {
            log(LogLevel::info, "resource", "E0_RESOURCE_CLEAN: no live smoke renderer GL objects");
        } else {
            log(LogLevel::fatal, "resource", "E0_RESOURCE_LEAK: smoke renderer GL objects remain live");
        }
        if (notify_complete) {
            platform.notify_complete();
        }
        platform.shutdown();
        application = nullptr;
        services = nullptr;
        exit_requested = true;
        state = EngineState::terminated;
    }

    void fail_cleanup() noexcept {
        if (application_started && application != nullptr) {
            application->on_shutdown();
            application_started = false;
        }
        renderer.shutdown();
        if (renderer.live_resource_count() != 0) {
            log(LogLevel::fatal, "resource", "E0_RESOURCE_LEAK after failed initialization");
        }
        platform.shutdown();
        application = nullptr;
        services = nullptr;
        exit_requested = true;
        state = EngineState::failed;
    }

    void run_frame() {
        if (state != EngineState::running) {
            return;
        }

        platform.poll_events();
        if (platform.should_close()) {
            exit_requested = true;
        }

        const double now = platform.monotonic_seconds();
        const double wall_delta = std::max(0.0, now - previous_seconds);
        previous_seconds = now;
        const double catch_up_budget = config.fixed_step_seconds
            * static_cast<double>(config.maximum_catch_up_steps);
        accumulator_seconds += std::min(wall_delta, catch_up_budget);

        std::uint32_t steps = 0;
        while (
            accumulator_seconds >= config.fixed_step_seconds
            && steps < config.maximum_catch_up_steps
            && !exit_requested
        ) {
            application->on_fixed_update({tick_index, config.fixed_step_seconds});
            ++tick_index;
            ++steps;
            accumulator_seconds -= config.fixed_step_seconds;
        }

        if (accumulator_seconds > catch_up_budget) {
            accumulator_seconds = 0.0;
            log(LogLevel::warning, "time", "Fixed-step accumulator exceeded the catch-up budget and was dropped");
        }

        const double interpolation = accumulator_seconds / config.fixed_step_seconds;
        const double elapsed = now - start_seconds;
        application->on_frame({frame_index, elapsed, interpolation});
        renderer.render(elapsed);
        platform.present();
        ++frame_index;

        if (config.maximum_frames > 0 && frame_index >= config.maximum_frames) {
            exit_requested = true;
        }
        if (exit_requested) {
            cleanup(true);
        }
    }
};

void EngineServices::request_exit() noexcept {
    if (engine_ != nullptr) {
        engine_->request_exit();
    }
}

Engine::Engine() : services_(this), impl_(std::make_unique<Impl>()) {}

Engine::~Engine() {
    if (impl_ != nullptr && impl_->state != EngineState::terminated) {
        impl_->cleanup(false);
    }
}

Status Engine::initialize(Application& application, EngineConfig config) {
    if (impl_->state != EngineState::uninitialized) {
        return Status::failure(StatusCode::invalid_state, "Engine can only be initialized once");
    }
    if (
        config.application_name.empty()
        || config.display_width <= 0
        || config.display_height <= 0
        || config.fixed_step_seconds <= 0.0
        || config.maximum_catch_up_steps == 0
    ) {
        return Status::failure(StatusCode::invalid_argument, "Engine configuration contains an invalid value");
    }

    impl_->state = EngineState::initializing;
    impl_->config = std::move(config);
    impl_->logger = impl_->config.logger != nullptr ? impl_->config.logger : &detail::default_logger();
    impl_->application = &application;
    impl_->services = &services_;

    const std::string startup_message = "Initializing MGL3D " + std::string(version_string);
    impl_->log(LogLevel::info, "lifecycle", startup_message);

    Status status = impl_->platform.initialize(impl_->config, *impl_->logger);
    if (!status) {
        impl_->log(LogLevel::error, "lifecycle", status.message());
        impl_->fail_cleanup();
        return status;
    }

    status = impl_->renderer.initialize(
        impl_->config.clear_color,
        impl_->config.display_width,
        impl_->config.display_height,
        *impl_->logger
    );
    if (!status) {
        impl_->log(LogLevel::error, "lifecycle", status.message());
        impl_->fail_cleanup();
        return status;
    }

    impl_->application_started = true;
    status = application.on_initialize(services_);
    if (!status) {
        const std::string message = "Application initialization failed: " + status.message();
        impl_->log(LogLevel::error, "application", message);
        impl_->fail_cleanup();
        return Status::failure(StatusCode::application_initialization_failed, message);
    }

    impl_->start_seconds = impl_->platform.monotonic_seconds();
    impl_->previous_seconds = impl_->start_seconds;
    impl_->state = EngineState::ready;
    impl_->platform.notify_ready();
    return Status::success();
}

int Engine::run() {
    if (impl_->state != EngineState::ready) {
        impl_->log(LogLevel::error, "lifecycle", "run() requires a Ready engine");
        return 1;
    }

    impl_->state = EngineState::running;
#if defined(MGL3D_PLATFORM_WEB)
    emscripten_set_main_loop_arg(
        [](void* context) {
            auto* impl = static_cast<Impl*>(context);
            impl->run_frame();
            if (impl->state != EngineState::running) {
                emscripten_cancel_main_loop();
            }
        },
        impl_.get(),
        0,
        false
    );
    return 0;
#else
    while (impl_->state == EngineState::running) {
        impl_->run_frame();
    }
    return impl_->state == EngineState::terminated ? 0 : 1;
#endif
}

void Engine::request_exit() noexcept {
    if (impl_ == nullptr) {
        return;
    }
    impl_->exit_requested = true;
    impl_->platform.request_close();
}

EngineState Engine::state() const noexcept {
    return impl_ != nullptr ? impl_->state : EngineState::failed;
}

}  // namespace mgl3d
