#pragma once

#include <mgl3d/engine.hpp>
#include <mgl3d/log.hpp>
#include <mgl3d/status.hpp>

namespace mgl3d::detail {

class ClearFrameRenderer final {
public:
    ClearFrameRenderer() = default;
    ~ClearFrameRenderer();

    ClearFrameRenderer(const ClearFrameRenderer&) = delete;
    ClearFrameRenderer& operator=(const ClearFrameRenderer&) = delete;

    [[nodiscard]] Status initialize(
        const ClearColor& clear_color,
        int viewport_width,
        int viewport_height,
        Logger& logger
    );
    void render(double elapsed_seconds) noexcept;
    void shutdown() noexcept;
    [[nodiscard]] unsigned int live_resource_count() const noexcept;

private:
    unsigned int program_{0};
    unsigned int vertex_array_{0};
    unsigned int vertex_buffer_{0};
    int color_uniform_{-1};
    int viewport_width_{1};
    int viewport_height_{1};
    ClearColor clear_color_{};
};

}  // namespace mgl3d::detail
