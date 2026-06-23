#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/ui.hpp>

using namespace mgl3d;

TEST_CASE("debug_line_count starts at 0") {
    UiSystem ui;
    CHECK(ui.debug_line_count() == 0u);
}

TEST_CASE("debug_draw_line increments count") {
    UiSystem ui;
    ui.debug_draw_line({0,0,0}, {1,1,1});
    CHECK(ui.debug_line_count() == 1u);
    ui.debug_draw_line({1,0,0}, {2,0,0}, Color::white());
    CHECK(ui.debug_line_count() == 2u);
}

TEST_CASE("debug_lines pointer valid after draw") {
    UiSystem ui;
    ui.debug_draw_line({1,2,3}, {4,5,6}, Color::white());
    const DebugLine* lines = ui.debug_lines();
    CHECK(lines != nullptr);
    CHECK(lines[0].a.x == doctest::Approx(1.0f));
    CHECK(lines[0].b.z == doctest::Approx(6.0f));
}

TEST_CASE("clear_debug_draw resets all counts") {
    UiSystem ui;
    ui.debug_draw_line({0,0,0}, {1,0,0});
    ui.debug_draw_aabb({0,0,0}, {1,1,1});
    ui.debug_draw_sphere({0,0,0}, 1.0f);
    ui.clear_debug_draw();
    CHECK(ui.debug_line_count()   == 0u);
    CHECK(ui.debug_aabb_count()   == 0u);
    CHECK(ui.debug_sphere_count() == 0u);
}

TEST_CASE("debug_draw_aabb increments count") {
    UiSystem ui;
    ui.debug_draw_aabb({-1,-1,-1}, {1,1,1});
    CHECK(ui.debug_aabb_count() == 1u);
}

TEST_CASE("debug_aabbs pointer valid after draw") {
    UiSystem ui;
    Vec3 mn{-1,-2,-3};
    Vec3 mx{4,5,6};
    ui.debug_draw_aabb(mn, mx, Color::white());
    const DebugAabb* aabbs = ui.debug_aabbs();
    CHECK(aabbs != nullptr);
    CHECK(aabbs[0].min_pt.x == doctest::Approx(-1.0f));
    CHECK(aabbs[0].max_pt.y == doctest::Approx(5.0f));
}

TEST_CASE("debug_draw_sphere increments count") {
    UiSystem ui;
    ui.debug_draw_sphere({0,0,0}, 5.0f);
    CHECK(ui.debug_sphere_count() == 1u);
}

TEST_CASE("debug_spheres pointer valid after draw") {
    UiSystem ui;
    ui.debug_draw_sphere({1,2,3}, 7.5f);
    const DebugSphere* spheres = ui.debug_spheres();
    CHECK(spheres != nullptr);
    CHECK(spheres[0].center.y == doctest::Approx(2.0f));
    CHECK(spheres[0].radius   == doctest::Approx(7.5f));
}

TEST_CASE("debug draw pointer non-null when count is zero") {
    UiSystem ui;
    CHECK(ui.debug_lines()   != nullptr);
    CHECK(ui.debug_aabbs()   != nullptr);
    CHECK(ui.debug_spheres() != nullptr);
}

TEST_CASE("debug draw fills cap without crashing (1024 lines)") {
    UiSystem ui;
    for (int i = 0; i < 1100; ++i) {
        ui.debug_draw_line({0,0,0}, {1,0,0});
    }
    CHECK(ui.debug_line_count() <= 1024u);
}
