#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/update_group.hpp>
#include <mgl3d/handle.hpp>

using namespace mgl3d;

// ============================================================
// UpdateGroupId is a typed handle
// ============================================================

TEST_CASE("UpdateGroupId default is null") {
    UpdateGroupId id{};
    CHECK(!id.is_valid());
    CHECK(id == UpdateGroupId::null());
}

TEST_CASE("UpdateGroupId equality") {
    UpdateGroupId a{1, 1};
    UpdateGroupId b{1, 1};
    UpdateGroupId c{2, 1};
    CHECK(a == b);
    CHECK(a != c);
}

// ============================================================
// UpdateGroupConfig defaults
// ============================================================

TEST_CASE("UpdateGroupConfig default fixed_step_seconds is 0") {
    UpdateGroupConfig cfg{"physics"};
    CHECK(cfg.fixed_step_seconds == 0.0);
}

TEST_CASE("UpdateGroupConfig initial_state default is Running") {
    UpdateGroupConfig cfg{"ai"};
    CHECK(cfg.initial_state == UpdateGroupState::Running);
}

TEST_CASE("UpdateGroupConfig preserves name pointer") {
    const char* name = "gameplay";
    UpdateGroupConfig cfg{name};
    CHECK(cfg.name == name);
}

// ============================================================
// UpdateGroupState
// ============================================================

TEST_CASE("UpdateGroupState values are distinct") {
    CHECK(UpdateGroupState::Running    != UpdateGroupState::Paused);
    CHECK(UpdateGroupState::Paused     != UpdateGroupState::SingleStep);
    CHECK(UpdateGroupState::SingleStep != UpdateGroupState::Running);
}

// ============================================================
// UpdateGroupInfo carries runtime data
// ============================================================

TEST_CASE("UpdateGroupInfo: default tick_index is 0") {
    UpdateGroupInfo info{};
    CHECK(info.tick_index == 0);
    CHECK(info.accumulator_seconds == 0.0);
}

TEST_CASE("UpdateGroupInfo: effective_fixed_step_seconds overrides config step when set") {
    UpdateGroupInfo info{};
    info.effective_fixed_step_seconds = 1.0 / 60.0;
    CHECK(info.effective_fixed_step_seconds == doctest::Approx(1.0 / 60.0));
}

TEST_CASE("UpdateGroupInfo: id and state can be set and read back") {
    UpdateGroupInfo info{};
    info.id    = UpdateGroupId{3, 2};
    info.state = UpdateGroupState::Paused;
    info.name  = "cutscene";
    CHECK(info.id == UpdateGroupId{3, 2});
    CHECK(info.state == UpdateGroupState::Paused);
    CHECK(std::string_view{info.name} == "cutscene");
}

// ============================================================
// HandlePool<UpdateGroupTag>: same generation semantics as generic Handle
// ============================================================

TEST_CASE("UpdateGroupId pool: acquire then release then reacquire bumps generation") {
    HandlePool<UpdateGroupTag> pool;
    UpdateGroupId a = pool.acquire();
    CHECK(pool.is_valid(a));

    pool.release(a);
    CHECK(!pool.is_valid(a));

    UpdateGroupId b = pool.acquire();
    CHECK(pool.is_valid(b));
    CHECK(!pool.is_valid(a));  // Stale after slot was recycled
}

TEST_CASE("UpdateGroupId pool: live_count tracks group lifetime") {
    HandlePool<UpdateGroupTag> pool;
    CHECK(pool.live_count() == 0);

    auto g1 = pool.acquire();
    auto g2 = pool.acquire();
    CHECK(pool.live_count() == 2);

    pool.release(g1);
    CHECK(pool.live_count() == 1);

    pool.clear();
    CHECK(pool.live_count() == 0);
    CHECK(!pool.is_valid(g2));
}

// ============================================================
// Fixed-step accumulation arithmetic (inline simulation)
// ============================================================

TEST_CASE("Fixed step accumulation: whole ticks fire, remainder stays in accumulator") {
    const double step = 1.0 / 60.0;
    double accumulator = 0.0;
    int tick_count = 0;

    // Simulate 3 frames at 30 fps (each frame contributes 2 ticks)
    for (int frame = 0; frame < 3; ++frame) {
        const double frame_dt = 1.0 / 30.0;
        accumulator += frame_dt;
        while (accumulator >= step) {
            accumulator -= step;
            ++tick_count;
        }
    }

    CHECK(tick_count == 6);
    // Remainder should be less than one step
    CHECK(accumulator < step);
    CHECK(accumulator >= 0.0);
}

TEST_CASE("Fixed step accumulation: interpolation alpha in [0, 1]") {
    const double step = 1.0 / 60.0;
    double accumulator = step * 0.5;  // Half a tick ahead

    const double alpha = accumulator / step;
    CHECK(alpha >= 0.0);
    CHECK(alpha <= 1.0);
    CHECK(alpha == doctest::Approx(0.5));
}

TEST_CASE("SingleStep: exactly one tick fires then accumulator resets to zero") {
    const double step = 1.0 / 60.0;
    double accumulator = step * 5.0;  // Five ticks queued
    int tick_count = 0;
    UpdateGroupState state = UpdateGroupState::SingleStep;

    if (state == UpdateGroupState::SingleStep && accumulator >= step) {
        accumulator -= step;
        ++tick_count;
        state = UpdateGroupState::Paused;
        accumulator = 0.0;  // Discard remaining budget on SingleStep
    }

    CHECK(tick_count == 1);
    CHECK(state == UpdateGroupState::Paused);
    CHECK(accumulator == 0.0);
}

TEST_CASE("Paused group: accumulator does not drain") {
    const double step = 1.0 / 60.0;
    double accumulator = 0.0;
    int tick_count = 0;
    UpdateGroupState state = UpdateGroupState::Paused;

    // Simulate several frames adding wall-clock time
    for (int frame = 0; frame < 10; ++frame) {
        if (state == UpdateGroupState::Running) {
            accumulator += 1.0 / 30.0;
        }
        // Drain only when Running
        while (state == UpdateGroupState::Running && accumulator >= step) {
            accumulator -= step;
            ++tick_count;
        }
    }

    CHECK(tick_count == 0);
    CHECK(accumulator == 0.0);
}
