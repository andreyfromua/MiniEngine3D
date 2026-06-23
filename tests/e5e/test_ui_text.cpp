#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/ui.hpp>
#include <vector>

using namespace mgl3d;

// Minimal 1x1 RGBA8 placeholder for font atlas image data
static const std::uint8_t k_pixel[4] = {255, 255, 255, 255};

TEST_CASE("register_font returns valid handle") {
    UiSystem ui;
    UiFontDesc d;
    d.image_data    = k_pixel;
    d.image_width   = 128;
    d.image_height  = 128;
    d.glyph_count   = 96;
    d.glyph_width   = 8.0f;
    d.glyph_height  = 16.0f;
    d.glyphs_per_row = 16;
    UiFontHandle h = ui.register_font(d);
    CHECK(ui.font_valid(h));
}

TEST_CASE("release_font invalidates handle") {
    UiSystem ui;
    UiFontDesc d;
    d.image_data = k_pixel;
    d.image_width = 64;
    d.image_height = 64;
    UiFontHandle h = ui.register_font(d);
    ui.release_font(h);
    CHECK_FALSE(ui.font_valid(h));
}

TEST_CASE("font_valid on null handle returns false") {
    UiSystem ui;
    CHECK_FALSE(ui.font_valid(UiFontHandle{}));
}

TEST_CASE("set_element_text with font handle does not crash") {
    UiSystem ui;
    UiFontDesc fd;
    fd.image_data   = k_pixel;
    fd.image_width  = 128;
    fd.image_height = 64;
    UiFontHandle font = ui.register_font(fd);

    UiElementHandle elem = ui.create_element();
    UiTextDesc td;
    td.text  = "Hello, World!";
    td.font  = font;
    td.align = UiTextAlign::Center;
    td.size  = 1.5f;
    td.color = Color::white();
    ui.set_element_text(elem, td);
    CHECK(ui.element_valid(elem));
}

TEST_CASE("set_element_text with null text does not crash") {
    UiSystem ui;
    UiElementHandle elem = ui.create_element();
    UiTextDesc td;
    td.text = nullptr;
    ui.set_element_text(elem, td);
    CHECK(ui.element_valid(elem));
}

TEST_CASE("multiple fonts are independent") {
    UiSystem ui;
    UiFontDesc d;
    d.image_data = k_pixel;
    d.image_width = 64;
    d.image_height = 64;
    UiFontHandle h1 = ui.register_font(d);
    UiFontHandle h2 = ui.register_font(d);
    CHECK(ui.font_valid(h1));
    CHECK(ui.font_valid(h2));
    ui.release_font(h1);
    CHECK_FALSE(ui.font_valid(h1));
    CHECK(ui.font_valid(h2));
}
