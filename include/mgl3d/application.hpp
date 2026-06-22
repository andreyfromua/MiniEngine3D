#pragma once

#include <cstdint>

#include <mgl3d/export.hpp>
#include <mgl3d/status.hpp>

namespace mgl3d {

class Engine;

class MGL3D_API EngineServices final {
public:
    EngineServices(const EngineServices&) = delete;
    EngineServices& operator=(const EngineServices&) = delete;

    void request_exit() noexcept;

private:
    friend class Engine;

    explicit EngineServices(Engine* engine) noexcept : engine_(engine) {}

    Engine* engine_{nullptr};
};

struct FixedUpdateContext final {
    std::uint64_t tick_index{0};
    double delta_seconds{0.0};
};

struct FrameContext final {
    std::uint64_t frame_index{0};
    double elapsed_seconds{0.0};
    double interpolation_alpha{0.0};
};

class Application {
public:
    virtual ~Application() = default;

    virtual Status on_initialize(EngineServices& services) = 0;
    virtual void on_fixed_update(const FixedUpdateContext& context) = 0;
    virtual void on_frame(const FrameContext& context) = 0;
    virtual void on_shutdown() noexcept = 0;
};

}  // namespace mgl3d
