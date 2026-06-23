#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/render.hpp>
#include <mgl3d/ui.hpp>

using namespace mgl3d;

TEST_CASE("debug submission counters start at zero") {
    RenderSystem renderer;
    const RenderCounters& c = renderer.counters();
    CHECK(c.debug_lines   == 0u);
    CHECK(c.debug_aabbs   == 0u);
    CHECK(c.debug_spheres == 0u);
}

TEST_CASE("submit_debug_line increments debug_lines counter") {
    RenderSystem renderer;
    renderer.submit_debug_line({0,0,0}, {1,1,1}, Color::white());
    CHECK(renderer.counters().debug_lines == 1u);
}

TEST_CASE("submit_debug_aabb increments debug_aabbs counter") {
    RenderSystem renderer;
    renderer.submit_debug_aabb({-1,-1,-1}, {1,1,1}, Color::white());
    CHECK(renderer.counters().debug_aabbs == 1u);
}

TEST_CASE("submit_debug_sphere increments debug_spheres counter") {
    RenderSystem renderer;
    renderer.submit_debug_sphere({0,0,0}, 1.0f, Color::white());
    CHECK(renderer.counters().debug_spheres == 1u);
}

TEST_CASE("clear_debug_submissions resets all debug counters") {
    RenderSystem renderer;
    renderer.submit_debug_line({0,0,0}, {1,0,0}, Color::white());
    renderer.submit_debug_aabb({-1,-1,-1}, {1,1,1}, Color::white());
    renderer.submit_debug_sphere({0,0,0}, 0.5f, Color::white());
    renderer.clear_debug_submissions();
    const RenderCounters& c = renderer.counters();
    CHECK(c.debug_lines   == 0u);
    CHECK(c.debug_aabbs   == 0u);
    CHECK(c.debug_spheres == 0u);
}

TEST_CASE("multiple debug submissions accumulate correctly") {
    RenderSystem renderer;
    for (int i = 0; i < 5; ++i) {
        renderer.submit_debug_line({0,0,0}, {1,0,0}, Color::white());
    }
    for (int i = 0; i < 3; ++i) {
        renderer.submit_debug_aabb({-1,-1,-1}, {1,1,1}, Color::white());
    }
    CHECK(renderer.counters().debug_lines == 5u);
    CHECK(renderer.counters().debug_aabbs == 3u);
    CHECK(renderer.counters().debug_spheres == 0u);
}

TEST_CASE("debug submissions survive reset_counters only when not cleared via clear_debug_submissions") {
    RenderSystem renderer;
    renderer.submit_debug_line({0,0,0}, {1,0,0}, Color::white());
    renderer.reset_counters();
    // reset_counters resets ALL counters including debug_lines
    CHECK(renderer.counters().debug_lines == 0u);
}

TEST_CASE("UiSystem debug draw bridged to RenderSystem increments counter") {
    RenderSystem renderer;
    UiSystem     ui;

    ui.debug_draw_line({0,0,0}, {1,0,0}, Color::white());
    ui.debug_draw_line({0,0,0}, {0,1,0}, Color::white());
    ui.debug_draw_sphere({0,0,0}, 1.0f, Color::white());

    // Bridge UiSystem debug draw to RenderSystem (engine's run_frame pattern)
    for (std::uint32_t i = 0; i < ui.debug_line_count(); ++i) {
        const DebugLine& l = ui.debug_lines()[i];
        renderer.submit_debug_line(l.a, l.b, l.color);
    }
    for (std::uint32_t i = 0; i < ui.debug_sphere_count(); ++i) {
        const DebugSphere& s = ui.debug_spheres()[i];
        renderer.submit_debug_sphere(s.center, s.radius, s.color);
    }

    CHECK(renderer.counters().debug_lines   == 2u);
    CHECK(renderer.counters().debug_spheres == 1u);
    CHECK(renderer.counters().debug_aabbs   == 0u);
}
