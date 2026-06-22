#pragma once

#include <memory>

#include <mgl3d/engine.hpp>
#include <mgl3d/log.hpp>
#include <mgl3d/status.hpp>

namespace mgl3d::detail {

class Platform final {
public:
    Platform();
    ~Platform();

    Platform(const Platform&) = delete;
    Platform& operator=(const Platform&) = delete;

    [[nodiscard]] Status initialize(const EngineConfig& config, Logger& logger);
    void poll_events() noexcept;
    void present() noexcept;
    void request_close() noexcept;
    [[nodiscard]] bool should_close() const noexcept;
    [[nodiscard]] double monotonic_seconds() const noexcept;
    void notify_ready() noexcept;
    void notify_complete() noexcept;
    void shutdown() noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace mgl3d::detail

