#pragma once

#include <cstdint>

#include <mgl3d/export.hpp>
#include <mgl3d/handle.hpp>

namespace mgl3d {

// ============================================================
// UpdateGroupId — typed handle for an update group
// ============================================================

struct UpdateGroupTag {};
using UpdateGroupId = Handle<UpdateGroupTag>;

// ============================================================
// UpdateGroupState — the three tick-advance modes
//
// Running    — the group accumulates wall time and advances
//              fixed ticks on each frame up to the catch-up limit.
// Paused     — the group does not accumulate time; its
//              accumulator is preserved exactly for a seamless
//              resume without retroactive catch-up ticks.
// SingleStep — the group advances exactly one fixed tick on
//              the next frame, then transitions automatically
//              to Paused.
// ============================================================

enum class UpdateGroupState : std::uint8_t {
    Running,
    Paused,
    SingleStep,
};

// ============================================================
// UpdateGroupConfig — immutable configuration supplied at creation
// ============================================================

struct UpdateGroupConfig {
    // Human-readable name for diagnostics (optional).
    const char* name{nullptr};

    // Override the engine's global fixed-step seconds for this
    // group; set to 0 (the default) to inherit the engine value.
    double fixed_step_seconds{0.0};

    UpdateGroupState initial_state{UpdateGroupState::Running};
};

// ============================================================
// UpdateGroupInfo — per-tick diagnostic snapshot
// ============================================================

struct UpdateGroupInfo {
    UpdateGroupId id{};
    UpdateGroupState state{UpdateGroupState::Running};
    const char* name{nullptr};
    std::uint64_t tick_index{0};
    double accumulator_seconds{0.0};
    double effective_fixed_step_seconds{0.0};
};

}  // namespace mgl3d
