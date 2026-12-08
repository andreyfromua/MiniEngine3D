#include <mgl3d/engine.hpp>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include <mgl3d/version.hpp>

#include "core/log_internal.hpp"
#include "platform/file_service.hpp"
#include "platform/platform.hpp"
#include "platform/storage.hpp"
#include "render/clear_frame_renderer.hpp"
#include "render/gl_device.hpp"

#if defined(MGL3D_PLATFORM_WEB)
#include <emscripten.h>
#endif

namespace mgl3d {

// ============================================================
// Internal update-group slot
// ============================================================

struct UpdateGroupSlot {
    UpdateGroupId id{};
    const char* name{nullptr};
    UpdateGroupState state{UpdateGroupState::Running};
    bool single_step_pending{false};
    double accumulator_seconds{0.0};
    std::uint64_t tick_index{0};
    double fixed_step_seconds{0.0};  // 0 = inherit engine global
};

// ============================================================
// Engine::Impl
// ============================================================

struct Engine::Impl final {
    detail::Platform platform{};
    detail::ClearFrameRenderer renderer{};
    RenderSystem render_system{};
    InputSystem input_system{};
    FileService file_service{};
    StorageService storage_service{};
    AssetSystem    asset_system{};
    AnimatorSystem   anim_system{};
    SceneSystem      scene_system{};
    CurveSystem      curve_system{};
    PathSystem       path_system{};
    CollisionSystem2D collision_system_2d{};
    ParticleSystem    particle_system{};
    AudioSystem       audio_system{};
    UiSystem          ui_system{};

    EngineConfig config{};
    Logger* logger{nullptr};
    Application* application{nullptr};
    EngineServices* services{nullptr};
    EngineState state{EngineState::Uninitialized};
    bool application_started{false};
    bool exit_requested{false};
    bool overlay_phase{false};  // inside Application::on_imgui: the frame is drawn, not yet presented

    // Timing
    double start_seconds{0.0};
    double previous_seconds{0.0};
    std::uint64_t frame_index{0};
    double dropped_time_seconds{0.0};
    std::uint64_t dropped_time_count{0};

    // Update groups
    HandlePool<UpdateGroupTag> group_pool{};
    std::vector<UpdateGroupSlot> groups{};
    UpdateGroupId default_group_id{};

    void log(LogLevel level, std::string_view category, std::string_view message) const {
        if (logger) { logger->write({level, category, message}); }
    }

    UpdateGroupSlot* find_group(UpdateGroupId id) noexcept {
        for (auto& g : groups) {
            if (g.id == id) { return &g; }
        }
        return nullptr;
    }
    const UpdateGroupSlot* find_group(UpdateGroupId id) const noexcept {
        for (const auto& g : groups) {
            if (g.id == id) { return &g; }
        }
        return nullptr;
    }

    double group_step(const UpdateGroupSlot& g) const noexcept {
        return g.fixed_step_seconds > 0.0 ? g.fixed_step_seconds : config.fixed_step_seconds;
    }

    void cleanup(bool notify_complete) noexcept {
        if (state == EngineState::Terminated || state == EngineState::Uninitialized) { return; }
        state = EngineState::ShuttingDown;

        if (application_started && application) {
            application->on_shutdown();
            application_started = false;
        }

        render_system.shutdown_gl();
        renderer.shutdown();
        if (renderer.live_resource_count() == 0) {
            log(LogLevel::info, "resource", "E1_RESOURCE_CLEAN: no live renderer GL objects");
        } else {
            log(LogLevel::fatal, "resource", "E1_RESOURCE_LEAK: renderer GL objects remain live");
        }

        ui_system.shutdown();
        audio_system.shutdown();
        particle_system.shutdown();
        collision_system_2d.shutdown();
        path_system.shutdown();
        curve_system.shutdown();
        scene_system.shutdown();
        asset_system.shutdown();
        anim_system.shutdown();
        storage_service.drain_completions();
        file_service.drain_completions();

        if (notify_complete) { platform.notify_complete(); }
        platform.shutdown();

        group_pool.clear();
        groups.clear();

        application = nullptr;
        services = nullptr;
        exit_requested = true;
        state = EngineState::Terminated;
    }

    void fail_cleanup() noexcept {
        if (application_started && application) {
            application->on_shutdown();
            application_started = false;
        }
        renderer.shutdown();
        if (renderer.live_resource_count() != 0) {
            log(LogLevel::fatal, "resource", "E1_RESOURCE_LEAK after failed initialization");
        }
        platform.shutdown();
        group_pool.clear();
        groups.clear();
        application = nullptr;
        services = nullptr;
        exit_requested = true;
        state = EngineState::Failed;
    }

    void run_frame() {
        if (state != EngineState::Running) { return; }

        // 1. Poll platform events (keyboard, mouse, gamepad, resize, focus, close)
        platform.poll_events();
        platform.poll_gamepads(input_system);

        if (platform.should_close()) { exit_requested = true; }

        // Keep the renderer viewport in sync with the framebuffer (handles both
        // HiDPI initial sizing and runtime window resizes).
        renderer.resize(platform.width(), platform.height());

        // 2. Accumulate wall time; clamp to catch-up budget per group
        const double now = platform.monotonic_seconds();
        const double wall_delta = std::max(0.0, now - previous_seconds);
        previous_seconds = now;

        // 3. Fixed ticks across all update groups
        std::uint32_t total_steps = 0;
        const std::uint32_t max_steps = config.maximum_catch_up_steps;

        for (auto& group : groups) {
            if (!group_pool.is_valid(group.id)) { continue; }

            const double step = group_step(group);

            if (group.state == UpdateGroupState::Running) {
                group.accumulator_seconds += wall_delta;
                const double budget = step * static_cast<double>(max_steps);
                if (group.accumulator_seconds > budget) {
                    const double dropped = group.accumulator_seconds - budget;
                    group.accumulator_seconds = budget;
                    dropped_time_seconds += dropped;
                    ++dropped_time_count;
                    log(LogLevel::warning, "time",
                        "Fixed-step accumulator exceeded catch-up budget; time dropped");
                }
                while (group.accumulator_seconds >= step
                       && total_steps < max_steps
                       && !exit_requested)
                {
                    input_system.produce_snapshot(group.tick_index);
                    application->on_fixed_update(
                        {group.id, group.tick_index, step}
                    );
                    anim_system.update(static_cast<float>(step));
                    ++group.tick_index;
                    ++total_steps;
                    group.accumulator_seconds -= step;
                }
            } else if (group.state == UpdateGroupState::SingleStep) {
                // Advance exactly one tick then revert to Paused
                input_system.produce_snapshot(group.tick_index);
                application->on_fixed_update({group.id, group.tick_index, step});
                anim_system.update(static_cast<float>(step));
                ++group.tick_index;
                ++total_steps;
                group.state = UpdateGroupState::Paused;
            }
            // Paused: do nothing; accumulator preserved for seamless resume
        }

        // 4. Drain asset/file/storage completions at the safe boundary
        file_service.drain_completions();
        storage_service.drain_completions();
        asset_system.update(render_system);
        const float dt = static_cast<float>(config.fixed_step_seconds);
        curve_system.update_fixed(dt, scene_system);
        particle_system.update_fixed(dt);
        audio_system.update(dt);
        ui_system.clear_debug_draw();
        scene_system.propagate_transforms();

        // 5. Build the interpolated render scene
        // Interpolation alpha is computed per-group; for the default group:
        double interpolation = 0.0;
        if (const auto* dg = find_group(default_group_id)) {
            const double step = group_step(*dg);
            interpolation = step > 0.0 ? dg->accumulator_seconds / step : 0.0;
        }
        const double elapsed = now - start_seconds;
        anim_system.update_presentation(static_cast<float>(interpolation));
        application->on_frame({frame_index, elapsed, interpolation});

        // 6. Render, overlay (ImGui), and present
        renderer.render(elapsed, render_system.last_view_proj(), false);
        render_system.draw_pending(render_system.last_view_proj());
        overlay_phase = true;  // capture_frame is valid here
        application->on_imgui();
        overlay_phase = false;
        platform.present();
        ++frame_index;

        if (config.maximum_frames > 0 && frame_index >= config.maximum_frames) {
            exit_requested = true;
        }
        if (exit_requested) { cleanup(true); }
    }
};

// ============================================================
// EngineServices implementation
// ============================================================

void EngineServices::request_exit() noexcept {
    if (engine_) { engine_->request_exit(); }
}

UpdateGroupId EngineServices::create_update_group(UpdateGroupConfig group_config) {
    if (!engine_ || !engine_->impl_) { return {}; }
    auto& impl = *engine_->impl_;

    UpdateGroupSlot slot;
    slot.id = impl.group_pool.acquire();
    slot.name = group_config.name;
    slot.state = group_config.initial_state;
    slot.fixed_step_seconds = group_config.fixed_step_seconds;
    impl.groups.push_back(slot);
    return slot.id;
}

UpdateGroupId EngineServices::default_group_id() const noexcept {
    return engine_ && engine_->impl_ ? engine_->impl_->default_group_id : UpdateGroupId{};
}

void EngineServices::set_group_state(UpdateGroupId id, UpdateGroupState state) noexcept {
    if (!engine_ || !engine_->impl_) { return; }
    auto* slot = engine_->impl_->find_group(id);
    if (slot) { slot->state = state; }
}

UpdateGroupState EngineServices::group_state(UpdateGroupId id) const noexcept {
    if (!engine_ || !engine_->impl_) { return UpdateGroupState::Paused; }
    const auto* slot = engine_->impl_->find_group(id);
    return slot ? slot->state : UpdateGroupState::Paused;
}

UpdateGroupInfo EngineServices::group_info(UpdateGroupId id) const noexcept {
    UpdateGroupInfo info;
    info.id = id;
    if (!engine_ || !engine_->impl_) { return info; }
    const auto* slot = engine_->impl_->find_group(id);
    if (!slot) { return info; }
    info.state = slot->state;
    info.name = slot->name;
    info.tick_index = slot->tick_index;
    info.accumulator_seconds = slot->accumulator_seconds;
    info.effective_fixed_step_seconds = engine_->impl_->group_step(*slot);
    return info;
}

RenderSystem& EngineServices::render() noexcept {
    return engine_->impl_->render_system;
}

InputSystem& EngineServices::input() noexcept {
    return engine_->impl_->input_system;
}
FileService& EngineServices::files() noexcept {
    return engine_->impl_->file_service;
}
StorageService& EngineServices::storage() noexcept {
    return engine_->impl_->storage_service;
}
AssetSystem& EngineServices::assets() noexcept {
    return engine_->impl_->asset_system;
}
AnimatorSystem& EngineServices::animators() noexcept {
    return engine_->impl_->anim_system;
}
SceneSystem& EngineServices::scene() noexcept {
    return engine_->impl_->scene_system;
}
CurveSystem& EngineServices::curves() noexcept {
    return engine_->impl_->curve_system;
}
PathSystem& EngineServices::paths() noexcept {
    return engine_->impl_->path_system;
}
CollisionSystem2D& EngineServices::collision2d() noexcept {
    return engine_->impl_->collision_system_2d;
}
ParticleSystem& EngineServices::particles() noexcept {
    return engine_->impl_->particle_system;
}
AudioSystem& EngineServices::audio() noexcept {
    return engine_->impl_->audio_system;
}
UiSystem& EngineServices::ui() noexcept {
    return engine_->impl_->ui_system;
}

void* EngineServices::native_window_handle() const noexcept {
    if (!engine_ || !engine_->impl_) { return nullptr; }
    return engine_->impl_->platform.native_window_handle();
}

Status EngineServices::capture_frame(std::vector<std::uint8_t>& out_rgba, int& out_width, int& out_height) {
    out_width = 0;
    out_height = 0;
    if (!engine_ || !engine_->impl_ || !engine_->impl_->overlay_phase) {
        return Status::failure(StatusCode::invalid_state,
                               "capture_frame: call from Application::on_imgui, after the frame is drawn");
    }
    auto& impl = *engine_->impl_;
    const int width = impl.platform.width();
    const int height = impl.platform.height();
    const Status status = impl.render_system.read_back_buffer(width, height, out_rgba);
    if (status) {
        out_width = width;
        out_height = height;
    }
    return status;
}

// ============================================================
// Engine
// ============================================================

Engine::Engine() : services_(this), impl_(std::make_unique<Impl>()) {}

Engine::~Engine() {
    if (impl_ && impl_->state != EngineState::Terminated) {
        impl_->cleanup(false);
    }
}

Status Engine::initialize(Application& application, EngineConfig config) {
    if (impl_->state != EngineState::Uninitialized) {
        return Status::failure(StatusCode::invalid_state, "Engine can only be initialized once");
    }
    if (config.application_name.empty()
        || config.display_width <= 0
        || config.display_height <= 0
        || config.fixed_step_seconds <= 0.0
        || config.maximum_catch_up_steps == 0)
    {
        return Status::failure(StatusCode::invalid_argument,
            "Engine configuration contains an invalid value");
    }

    impl_->state = EngineState::Initializing;
    impl_->config = std::move(config);
    impl_->logger = impl_->config.logger ? impl_->config.logger : &detail::default_logger();
    impl_->application = &application;
    impl_->services = &services_;

    const std::string startup_msg = "Initializing MGL3D " + std::string(version_string);
    impl_->log(LogLevel::info, "lifecycle", startup_msg);

    // Create the default update group
    {
        UpdateGroupSlot dg;
        dg.id = impl_->group_pool.acquire();
        dg.name = "default";
        dg.state = UpdateGroupState::Running;
        impl_->groups.push_back(dg);
        impl_->default_group_id = dg.id;
    }

    // Initialize storage service base path
    const std::string user_data_dir = detail::platform_user_data_dir(impl_->config.application_name);
    impl_->storage_service.set_base_path(user_data_dir);
    impl_->storage_service.set_logger(impl_->logger);

    // Initialize platform (creates window, GL context, registers input callbacks)
    Status status = impl_->platform.initialize(
        impl_->config, *impl_->logger, impl_->input_system, application
    );
    if (!status) {
        impl_->log(LogLevel::error, "lifecycle", status.message());
        impl_->fail_cleanup();
        return status;
    }

    // Initialize renderer with the true framebuffer pixel dimensions (not the
    // logical window size, which differs on HiDPI / Retina displays).
    status = impl_->renderer.initialize(
        impl_->config.clear_color,
        impl_->platform.width(),
        impl_->platform.height(),
        *impl_->logger
    );
    if (!status) {
        impl_->log(LogLevel::error, "lifecycle", status.message());
        impl_->fail_cleanup();
        return status;
    }

    // The GL context is now current; let RenderSystem upload GPU resources for
    // any meshes created from this point on.
    impl_->render_system.notify_gl_context_ready();

    // Detect the immutable capability report and verify the RAII wrappers
    // release cleanly, then apply the initial quality preset (§§8.3, 18.1).
    {
        CapabilityReport report;
        detail::detect_capabilities(report);
        impl_->render_system.set_capability_report(report);
        const std::string caps_msg =
            "E2_CAPABILITIES: API " + report.api_name + "; max_texture "
            + std::to_string(report.max_texture_size) + "; program budget "
            + std::to_string(report.max_linked_programs);
        impl_->log(LogLevel::info, "renderer", caps_msg);

        if (detail::gl_resource_self_check()) {
            impl_->log(LogLevel::info, "resource",
                "E2_RESOURCE_CLEAN: GL RAII wrappers released all objects");
        } else {
            impl_->log(LogLevel::error, "resource",
                "E2_RESOURCE_LEAK: GL RAII wrapper self-check failed");
        }

        (void)impl_->render_system.request_quality(QualityPreset::Standard);
        impl_->render_system.commit_quality();
    }

    // Initialize asset system fallback resources
    status = impl_->asset_system.initialize(impl_->render_system);
    if (!status) {
        impl_->log(LogLevel::error, "lifecycle", status.message());
        impl_->fail_cleanup();
        return status;
    }

    // Initialize application
    impl_->application_started = true;
    status = application.on_initialize(services_);
    if (!status) {
        const std::string msg = "Application initialization failed: " + status.message();
        impl_->log(LogLevel::error, "application", msg);
        impl_->fail_cleanup();
        return Status::failure(StatusCode::application_initialization_failed, msg);
    }

    impl_->start_seconds = impl_->platform.monotonic_seconds();
    impl_->previous_seconds = impl_->start_seconds;
    impl_->state = EngineState::Ready;
    impl_->platform.notify_ready();
    return Status::success();
}

int Engine::run() {
    if (impl_->state != EngineState::Ready) {
        impl_->log(LogLevel::error, "lifecycle", "run() requires a Ready engine");
        return 1;
    }

    impl_->state = EngineState::Running;

#if defined(MGL3D_PLATFORM_WEB)
    emscripten_set_main_loop_arg(
        [](void* ctx) {
            auto* impl = static_cast<Impl*>(ctx);
            impl->run_frame();
            if (impl->state != EngineState::Running) {
                emscripten_cancel_main_loop();
            }
        },
        impl_.get(), 0, false
    );
    return 0;
#else
    while (impl_->state == EngineState::Running) {
        impl_->run_frame();
    }
    return impl_->state == EngineState::Terminated ? 0 : 1;
#endif
}

void Engine::request_exit() noexcept {
    if (!impl_) { return; }
    impl_->exit_requested = true;
    impl_->platform.request_close();
}

EngineState Engine::state() const noexcept {
    return impl_ ? impl_->state : EngineState::Failed;
}

InputSystem* Engine::input_system() noexcept {
    return impl_ ? &impl_->input_system : nullptr;
}
FileService* Engine::file_service() noexcept {
    return impl_ ? &impl_->file_service : nullptr;
}
StorageService* Engine::storage_service() noexcept {
    return impl_ ? &impl_->storage_service : nullptr;
}
AssetSystem* Engine::asset_system() noexcept {
    return impl_ ? &impl_->asset_system : nullptr;
}
AnimatorSystem* Engine::animator_system() noexcept {
    return impl_ ? &impl_->anim_system : nullptr;
}
SceneSystem* Engine::scene_system() noexcept {
    return impl_ ? &impl_->scene_system : nullptr;
}
CurveSystem* Engine::curve_system() noexcept {
    return impl_ ? &impl_->curve_system : nullptr;
}
PathSystem* Engine::path_system() noexcept {
    return impl_ ? &impl_->path_system : nullptr;
}
CollisionSystem2D* Engine::collision_system_2d() noexcept {
    return impl_ ? &impl_->collision_system_2d : nullptr;
}
RenderSystem* Engine::render_system() noexcept {
    return impl_ ? &impl_->render_system : nullptr;
}
AudioSystem* Engine::audio_system() noexcept {
    return impl_ ? &impl_->audio_system : nullptr;
}
ParticleSystem* Engine::particle_system() noexcept {
    return impl_ ? &impl_->particle_system : nullptr;
}
UiSystem* Engine::ui_system() noexcept {
    return impl_ ? &impl_->ui_system : nullptr;
}

}  // namespace mgl3d
