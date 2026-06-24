#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/application.hpp>
#include <mgl3d/engine.hpp>

using namespace mgl3d;

// Verify that on_imgui() is a valid virtual override point.
class TestApp final : public Application {
public:
    Status on_initialize(EngineServices&) override { return Status::success(); }
    void   on_fixed_update(const FixedUpdateContext&) override {}
    void   on_frame(const FrameContext&) override {}
    void   on_shutdown() noexcept override {}
    void   on_imgui() noexcept override { imgui_called = true; }

    bool imgui_called{false};
};

TEST_CASE("on_imgui() is a valid override point on Application") {
    TestApp app;
    // Call directly — without a running engine
    app.on_imgui();
    CHECK(app.imgui_called);
}

TEST_CASE("Application base on_imgui() default does nothing") {
    // Verify the default virtual impl compiles and is callable.
    struct MinimalApp final : Application {
        Status on_initialize(EngineServices&) override { return Status::success(); }
        void   on_fixed_update(const FixedUpdateContext&) override {}
        void   on_frame(const FrameContext&) override {}
        void   on_shutdown() noexcept override {}
        // on_imgui NOT overridden — uses default no-op
    };
    MinimalApp app;
    app.on_imgui();  // must not crash
}

TEST_CASE("Engine state is Uninitialized before initialize()") {
    Engine engine;
    CHECK(engine.state() == EngineState::Uninitialized);
    // Subsystems are allocated at construction; render_system() is non-null.
    CHECK(engine.render_system() != nullptr);
}
