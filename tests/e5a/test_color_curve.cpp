#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/curve.hpp>

using namespace mgl3d;

TEST_CASE("Linear Color curve: interpolates RGBA channels") {
    CurveSystem curves;
    ColorCurveDesc desc;
    desc.interp = CurveInterp::Linear;
    desc.keyframes = {
        {0.0f, Color::black()},
        {1.0f, Color::white()}
    };
    ColorCurveHandle h = curves.register_color_curve(std::move(desc));
    REQUIRE(h.is_valid());

    Color c = curves.evaluate_color(h, 0.5f);
    CHECK(c.r == doctest::Approx(0.5f).epsilon(0.001f));
    CHECK(c.g == doctest::Approx(0.5f).epsilon(0.001f));
    CHECK(c.b == doctest::Approx(0.5f).epsilon(0.001f));
    CHECK(c.a == doctest::Approx(1.0f).epsilon(0.001f));
}

TEST_CASE("Color curve returns start color at t=0") {
    CurveSystem curves;
    ColorCurveDesc desc;
    desc.interp = CurveInterp::Linear;
    desc.keyframes = {
        {0.0f, Color::red()},
        {1.0f, Color::blue()}
    };
    ColorCurveHandle h = curves.register_color_curve(std::move(desc));
    Color c = curves.evaluate_color(h, 0.0f);
    CHECK(c.r == doctest::Approx(1.0f).epsilon(0.001f));
    CHECK(c.g == doctest::Approx(0.0f).epsilon(0.001f));
    CHECK(c.b == doctest::Approx(0.0f).epsilon(0.001f));
}

TEST_CASE("Color curve returns end color at t=duration") {
    CurveSystem curves;
    ColorCurveDesc desc;
    desc.interp = CurveInterp::Linear;
    desc.keyframes = {
        {0.0f, Color::red()},
        {2.0f, Color::blue()}
    };
    ColorCurveHandle h = curves.register_color_curve(std::move(desc));
    Color c = curves.evaluate_color(h, 2.0f);
    CHECK(c.r == doctest::Approx(0.0f).epsilon(0.001f));
    CHECK(c.b == doctest::Approx(1.0f).epsilon(0.001f));
}

TEST_CASE("color_curve_duration returns last keyframe time") {
    CurveSystem curves;
    ColorCurveDesc desc;
    desc.interp = CurveInterp::Linear;
    desc.keyframes = {
        {0.0f, Color::black()},
        {4.0f, Color::white()}
    };
    ColorCurveHandle h = curves.register_color_curve(std::move(desc));
    CHECK(curves.color_curve_duration(h) == doctest::Approx(4.0f).epsilon(0.001f));
}

TEST_CASE("Step Color curve holds color until next keyframe") {
    CurveSystem curves;
    ColorCurveDesc desc;
    desc.interp = CurveInterp::Step;
    desc.keyframes = {
        {0.0f, Color::red()},
        {1.0f, Color::green()}
    };
    ColorCurveHandle h = curves.register_color_curve(std::move(desc));
    Color c = curves.evaluate_color(h, 0.5f);
    CHECK(c.r == doctest::Approx(1.0f).epsilon(0.001f));
    CHECK(c.g == doctest::Approx(0.0f).epsilon(0.001f));
}

TEST_CASE("Color curve clamps below first keyframe time") {
    CurveSystem curves;
    ColorCurveDesc desc;
    desc.interp = CurveInterp::Linear;
    desc.keyframes = {
        {1.0f, Color::red()},
        {2.0f, Color::blue()}
    };
    ColorCurveHandle h = curves.register_color_curve(std::move(desc));
    Color c = curves.evaluate_color(h, 0.0f);  // before first key
    CHECK(c.r == doctest::Approx(1.0f).epsilon(0.001f));
}

TEST_CASE("evaluate_color on null handle returns a safe default without crashing") {
    CurveSystem curves;
    // Must not crash; the actual default value is implementation-defined (black or transparent).
    Color c = curves.evaluate_color(ColorCurveHandle::null(), 0.5f);
    CHECK(c.r >= 0.0f);
    CHECK(c.g >= 0.0f);
    CHECK(c.b >= 0.0f);
    CHECK(c.a >= 0.0f);
}
