#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/ui.hpp>

using namespace mgl3d;

TEST_CASE("create_element returns valid handle") {
    UiSystem ui;
    UiElementHandle h = ui.create_element();
    CHECK(ui.element_valid(h));
}

TEST_CASE("destroy_element invalidates handle") {
    UiSystem ui;
    UiElementHandle h = ui.create_element();
    ui.destroy_element(h);
    CHECK_FALSE(ui.element_valid(h));
}

TEST_CASE("element default values") {
    UiSystem ui;
    UiElementHandle h = ui.create_element();
    CHECK(ui.element_opacity(h) == doctest::Approx(1.0f));
    CHECK(ui.element_visible(h));
    CHECK(ui.element_layer(h) == 0);
}

TEST_CASE("set_element_rect round-trips") {
    UiSystem ui;
    UiElementHandle h = ui.create_element();
    UiRect r{10.0f, 20.0f, 300.0f, 150.0f};
    ui.set_element_rect(h, r);
    UiRect got = ui.element_rect(h);
    CHECK(got.x      == doctest::Approx(10.0f));
    CHECK(got.y      == doctest::Approx(20.0f));
    CHECK(got.width  == doctest::Approx(300.0f));
    CHECK(got.height == doctest::Approx(150.0f));
}

TEST_CASE("set_element_color round-trips") {
    UiSystem ui;
    UiElementHandle h = ui.create_element();
    Color c{0.5f, 0.25f, 0.75f, 1.0f};
    ui.set_element_color(h, c);
    Color got = ui.element_color(h);
    CHECK(got.r == doctest::Approx(0.5f));
    CHECK(got.g == doctest::Approx(0.25f));
    CHECK(got.b == doctest::Approx(0.75f));
}

TEST_CASE("set_element_opacity clamped to [0,1]") {
    UiSystem ui;
    UiElementHandle h = ui.create_element();
    ui.set_element_opacity(h, 2.0f);
    CHECK(ui.element_opacity(h) == doctest::Approx(1.0f));
    ui.set_element_opacity(h, -0.5f);
    CHECK(ui.element_opacity(h) == doctest::Approx(0.0f));
}

TEST_CASE("set_element_visible toggles") {
    UiSystem ui;
    UiElementHandle h = ui.create_element();
    ui.set_element_visible(h, false);
    CHECK_FALSE(ui.element_visible(h));
    ui.set_element_visible(h, true);
    CHECK(ui.element_visible(h));
}

TEST_CASE("set_element_layer round-trips") {
    UiSystem ui;
    UiElementHandle h = ui.create_element();
    ui.set_element_layer(h, 5);
    CHECK(ui.element_layer(h) == 5);
}

TEST_CASE("visible_element_count reflects visibility") {
    UiSystem ui;
    UiElementHandle h1 = ui.create_element();
    UiElementHandle h2 = ui.create_element();
    CHECK(ui.visible_element_count() == 2u);
    ui.set_element_visible(h2, false);
    CHECK(ui.visible_element_count() == 1u);
    (void)h1;
}

TEST_CASE("visible_element_count decrements on destroy") {
    UiSystem ui;
    UiElementHandle h = ui.create_element();
    CHECK(ui.visible_element_count() == 1u);
    ui.destroy_element(h);
    CHECK(ui.visible_element_count() == 0u);
}

TEST_CASE("set_element_clip and clear_element_clip") {
    UiSystem ui;
    UiElementHandle h = ui.create_element();
    UiRect clip{0.0f, 0.0f, 100.0f, 50.0f};
    ui.set_element_clip(h, clip);   // should not crash
    ui.clear_element_clip(h);       // should not crash
    CHECK(ui.element_valid(h));
}

TEST_CASE("set_element_parent does not crash") {
    UiSystem ui;
    UiElementHandle parent = ui.create_element();
    UiElementHandle child  = ui.create_element();
    ui.set_element_parent(child, parent);
    CHECK(ui.element_valid(child));
}

TEST_CASE("set_element_nine_slice does not crash") {
    UiSystem ui;
    UiElementHandle h = ui.create_element();
    UiNineSliceDesc ns;
    ns.border_left = ns.border_top = ns.border_right = ns.border_bottom = 8.0f;
    ui.set_element_nine_slice(h, ns);
    CHECK(ui.element_valid(h));
}

TEST_CASE("dpi_scale defaults to 1 and round-trips") {
    UiSystem ui;
    CHECK(ui.dpi_scale() == doctest::Approx(1.0f));
    ui.set_dpi_scale(2.0f);
    CHECK(ui.dpi_scale() == doctest::Approx(2.0f));
}

TEST_CASE("dpi_scale clamped to positive") {
    UiSystem ui;
    ui.set_dpi_scale(-1.0f);
    CHECK(ui.dpi_scale() > 0.0f);
}

TEST_CASE("element_valid on null handle returns false") {
    UiSystem ui;
    CHECK_FALSE(ui.element_valid(UiElementHandle{}));
}

TEST_CASE("multiple elements independent") {
    UiSystem ui;
    UiElementHandle h1 = ui.create_element();
    UiElementHandle h2 = ui.create_element();
    ui.set_element_opacity(h1, 0.3f);
    ui.set_element_opacity(h2, 0.7f);
    CHECK(ui.element_opacity(h1) == doctest::Approx(0.3f));
    CHECK(ui.element_opacity(h2) == doctest::Approx(0.7f));
}
