#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/engine.hpp>
#include <mgl3d/application.hpp>

using namespace mgl3d;

// ============================================================
// Helper: minimal concrete Application
// ============================================================

struct NoopApp : Application {
    Status on_initialize(EngineServices&) override { return Status::success(); }
    void on_fixed_update(const FixedUpdateContext&) override {}
    void on_frame(const FrameContext&) override {}
    void on_shutdown() noexcept override {}
};

// ============================================================
// EngineConfig defaults
// ============================================================

TEST_CASE("EngineConfig default display dimensions are positive") {
    EngineConfig cfg{};
    CHECK(cfg.display_width  > 0);
    CHECK(cfg.display_height > 0);
}

TEST_CASE("EngineConfig default application_name is non-empty") {
    EngineConfig cfg{};
    CHECK(!cfg.application_name.empty());
}

TEST_CASE("EngineConfig default fixed_step_seconds is positive") {
    EngineConfig cfg{};
    CHECK(cfg.fixed_step_seconds > 0.0);
}

// ============================================================
// EngineState initial value
// ============================================================

TEST_CASE("Engine default state is Uninitialized") {
    Engine engine{};
    CHECK(engine.state() == EngineState::Uninitialized);
}

// ============================================================
// Config validation: zero display dimensions
// ============================================================

TEST_CASE("Engine initialize rejects zero display width") {
    Engine engine{};
    NoopApp app{};
    EngineConfig cfg{};
    cfg.display_width = 0;

    const Status s = engine.initialize(app, cfg);
    CHECK(!s);
}

TEST_CASE("Engine initialize rejects zero display height") {
    Engine engine{};
    NoopApp app{};
    EngineConfig cfg{};
    cfg.display_height = 0;

    const Status s = engine.initialize(app, cfg);
    CHECK(!s);
}

// ============================================================
// State after invalid initialization
// ============================================================

TEST_CASE("Engine state is not Running after invalid config") {
    Engine engine{};
    NoopApp app{};
    EngineConfig cfg{};
    cfg.display_width = 0;

    (void)engine.initialize(app, cfg);
    // Config validation rejects before touching state — engine stays Uninitialized
    CHECK(engine.state() == EngineState::Uninitialized);
    CHECK(engine.state() != EngineState::Running);
}

// ============================================================
// Two Engine instances are independent
// ============================================================

TEST_CASE("Two Engine instances are independent") {
    Engine a{};
    Engine b{};
    CHECK(a.state() == EngineState::Uninitialized);
    CHECK(b.state() == EngineState::Uninitialized);
}

// ============================================================
// EngineState enum values are distinct
// ============================================================

TEST_CASE("EngineState enum values are distinct") {
    CHECK(EngineState::Uninitialized != EngineState::Running);
    CHECK(EngineState::Running       != EngineState::Suspended);
    CHECK(EngineState::Suspended     != EngineState::ShuttingDown);
    CHECK(EngineState::ShuttingDown  != EngineState::Terminated);
    CHECK(EngineState::Terminated    != EngineState::Failed);
}

// ============================================================
// Application: optional callbacks default to no-op
// ============================================================

TEST_CASE("Application optional callbacks are no-op by default") {
    NoopApp app{};
    CHECK_NOTHROW(app.on_focus_gained());
    CHECK_NOTHROW(app.on_focus_lost());
    CHECK_NOTHROW(app.on_suspend());
    CHECK_NOTHROW(app.on_resume());
    CHECK_NOTHROW(app.on_resize(1920, 1080));
}

// ============================================================
// FixedUpdateContext fields
// ============================================================

TEST_CASE("FixedUpdateContext default values") {
    FixedUpdateContext ctx{};
    CHECK(!ctx.group_id.is_valid());
    CHECK(ctx.tick_index == 0);
    CHECK(ctx.delta_seconds == 0.0);
}

TEST_CASE("FrameContext default values") {
    FrameContext ctx{};
    CHECK(ctx.frame_index == 0);
    CHECK(ctx.elapsed_seconds == 0.0);
    CHECK(ctx.interpolation_alpha == 0.0);
}

// ============================================================
// UpdateGroupId null is not valid
// ============================================================

TEST_CASE("UpdateGroupId null is not valid") {
    UpdateGroupId null_id = UpdateGroupId::null();
    CHECK(!null_id.is_valid());
}
