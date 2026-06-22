#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include <mgl3d/application.hpp>
#include <mgl3d/export.hpp>
#include <mgl3d/log.hpp>
#include <mgl3d/status.hpp>

namespace mgl3d {

struct ClearColor final {
    float red{0.035F};
    float green{0.055F};
    float blue{0.09F};
    float alpha{1.0F};
};

struct EngineConfig final {
    std::string application_name{"MGL3D Application"};
    int display_width{1280};
    int display_height{720};
    double fixed_step_seconds{1.0 / 60.0};
    std::uint32_t maximum_catch_up_steps{5};
    std::uint64_t maximum_frames{0};
    bool window_visible{true};
    bool vertical_sync{true};
    ClearColor clear_color{};
    Logger* logger{nullptr};
};

enum class EngineState {
    uninitialized,
    initializing,
    ready,
    running,
    shutting_down,
    terminated,
    failed,
};

class MGL3D_API Engine final {
public:
    Engine();
    ~Engine();

    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    Engine(Engine&&) = delete;
    Engine& operator=(Engine&&) = delete;

    [[nodiscard]] Status initialize(Application& application, EngineConfig config);
    [[nodiscard]] int run();
    void request_exit() noexcept;

    [[nodiscard]] EngineState state() const noexcept;

private:
    struct Impl;
    EngineServices services_;
    std::unique_ptr<Impl> impl_;
};

}  // namespace mgl3d
