#pragma once

#include <cstdint>

#include <mgl3d/export.hpp>
#include <mgl3d/status.hpp>
#include <mgl3d/update_group.hpp>

namespace mgl3d {

class EngineServices;

// ============================================================
// FixedUpdateContext — passed to each fixed-tick callback
// ============================================================

struct FixedUpdateContext final {
    UpdateGroupId group_id{};     // which update group is ticking
    std::uint64_t tick_index{0};  // monotonic tick count for this group
    double delta_seconds{0.0};    // fixed-step duration for this group
};

// ============================================================
// FrameContext — passed to the frame-construction callback
// ============================================================

struct FrameContext final {
    std::uint64_t frame_index{0};
    double elapsed_seconds{0.0};
    double interpolation_alpha{0.0};  // [0, 1]: fractional fixed step for rendering
};

// ============================================================
// Application — host-application interface
// ============================================================

class MGL3D_API Application {
public:
    virtual ~Application() = default;

    virtual Status on_initialize(EngineServices& services) = 0;
    virtual void on_fixed_update(const FixedUpdateContext& context) = 0;
    virtual void on_frame(const FrameContext& context) = 0;
    virtual void on_shutdown() noexcept = 0;

    // Optional platform event callbacks — default implementations do nothing.
    virtual void on_resize(int /*width*/, int /*height*/) noexcept {}
    virtual void on_focus_gained() noexcept {}
    virtual void on_focus_lost() noexcept {}
    virtual void on_suspend() noexcept {}
    virtual void on_resume() noexcept {}

    // Called once per frame after the engine's own rendering, before buffer
    // swap.  The GL context is current.  Use this for immediate-mode GUI
    // (e.g., Dear ImGui) or any other end-of-frame overlay rendering.
    // Default implementation does nothing.
    virtual void on_imgui() noexcept {}
};

}  // namespace mgl3d
