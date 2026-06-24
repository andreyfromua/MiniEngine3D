#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/application.hpp>

using namespace mgl3d;

// Verify on_imgui() can be invoked through the base-class pointer (vtable dispatch).

TEST_CASE("on_imgui() dispatches correctly through Application pointer") {
    struct CountingApp final : Application {
        Status on_initialize(EngineServices&) override { return Status::success(); }
        void   on_fixed_update(const FixedUpdateContext&) override {}
        void   on_frame(const FrameContext&) override {}
        void   on_shutdown() noexcept override {}
        void   on_imgui() noexcept override { ++count; }
        int count{0};
    };

    CountingApp app;
    Application* base = &app;
    base->on_imgui();
    base->on_imgui();
    CHECK(app.count == 2);
}

TEST_CASE("on_imgui() is noexcept") {
    static_assert(noexcept(std::declval<Application>().on_imgui()),
        "on_imgui() must be declared noexcept");
}
