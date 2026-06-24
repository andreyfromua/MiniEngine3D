#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

// Verify that all E6-touched public headers compile cleanly together.
#include <mgl3d/application.hpp>
#include <mgl3d/engine.hpp>
#include <mgl3d/render.hpp>
#include <mgl3d/particle.hpp>
#include <mgl3d/animation.hpp>
#include <mgl3d/asset.hpp>
#include <mgl3d/ui.hpp>
#include <mgl3d/math.hpp>

using namespace mgl3d;

TEST_CASE("E6 public headers compile and core types are accessible") {
    // Application hook compiles
    struct App : Application {
        Status on_initialize(EngineServices&) override { return Status::success(); }
        void   on_fixed_update(const FixedUpdateContext&) override {}
        void   on_frame(const FrameContext&) override {}
        void   on_shutdown() noexcept override {}
        void   on_imgui() noexcept override {}
    };
    App app;
    (void)app;

    // Math helpers used by orbit camera
    const Mat4 view = look_at({0, 2, 5}, {0, 0, 0}, Vec3::up());
    const Mat4 proj = make_perspective(radians(60.0f), 16.0f / 9.0f, 0.01f, 1000.0f);
    CHECK_FALSE(view == Mat4::identity());
    CHECK_FALSE(proj == Mat4::identity());

    // PostProcessingProfile accessible
    PostProcessingProfile pp;
    pp.fxaa = true;
    pp.bloom.enabled = true;
    CHECK(pp.fxaa);
    CHECK(pp.bloom.enabled);

    // Particle reinterpret-cast layout assertion
    static_assert(sizeof(ParticleRenderEntry) == sizeof(ParticleInstance));
}
