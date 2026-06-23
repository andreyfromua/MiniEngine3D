#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/ui.hpp>
#include <mgl3d/curve.hpp>
#include <mgl3d/scene.hpp>

using namespace mgl3d;

static ScalarCurveHandle make_opacity_curve(CurveSystem& curves) {
    ScalarCurveDesc d;
    d.interp = CurveInterp::Linear;
    d.keyframes = {
        ScalarKeyframe{0.0f, 1.0f},
        ScalarKeyframe{1.0f, 0.0f},
    };
    return curves.register_scalar_curve(std::move(d));
}

static TweenHandle make_ui_tween(CurveSystem& curves, const SceneSystem& scene) {
    TweenDesc td;
    td.target      = TweenTarget::None;   // clock-only — no entity
    td.time_domain = TweenTimeDomain::Fixed;
    td.loop_mode   = TweenLoopMode::Once;
    td.speed       = 1.0f;
    return curves.create_tween(td, scene);
}

TEST_CASE("TweenTarget::None creates valid tween") {
    CurveSystem curves;
    SceneSystem scene;
    TweenHandle h = make_ui_tween(curves, scene);
    CHECK(curves.tween_valid(h));
}

TEST_CASE("TweenTarget::None advances time when playing") {
    CurveSystem curves;
    SceneSystem scene;
    TweenHandle h = make_ui_tween(curves, scene);
    curves.play_tween(h);
    curves.update_fixed(0.5f, scene);
    CHECK(curves.tween_time(h) == doctest::Approx(0.5f));
}

TEST_CASE("bind_tween_scalar drives element opacity") {
    CurveSystem curves;
    SceneSystem scene;
    UiSystem    ui;

    ScalarCurveHandle opacity_curve = make_opacity_curve(curves);
    TweenHandle tween = make_ui_tween(curves, scene);
    UiElementHandle elem = ui.create_element();

    ui.bind_tween_scalar(tween, opacity_curve, elem, UiTweenProperty::Opacity);

    curves.play_tween(tween);
    // At t=0 the opacity curve yields 1.0
    ui.update_tween_bindings(curves);
    CHECK(ui.element_opacity(elem) == doctest::Approx(1.0f));
}

TEST_CASE("bind_tween_scalar opacity progresses toward 0 over time") {
    CurveSystem curves;
    SceneSystem scene;
    UiSystem    ui;

    ScalarCurveHandle opacity_curve = make_opacity_curve(curves);
    TweenHandle tween = make_ui_tween(curves, scene);
    UiElementHandle elem = ui.create_element();

    ui.bind_tween_scalar(tween, opacity_curve, elem, UiTweenProperty::Opacity);
    curves.play_tween(tween);

    // Advance to t=0.5: opacity should be ~0.5 (linear)
    curves.update_fixed(0.5f, scene);
    ui.update_tween_bindings(curves);
    CHECK(ui.element_opacity(elem) < 1.0f);
    CHECK(ui.element_opacity(elem) > 0.0f);
}

TEST_CASE("bind_tween_scalar drives PosX") {
    CurveSystem curves;
    SceneSystem scene;
    UiSystem    ui;

    ScalarCurveDesc d;
    d.interp    = CurveInterp::Linear;
    d.keyframes = { ScalarKeyframe{0.0f, 0.0f}, ScalarKeyframe{1.0f, 200.0f} };
    ScalarCurveHandle posx_curve = curves.register_scalar_curve(std::move(d));

    TweenHandle tween  = make_ui_tween(curves, scene);
    UiElementHandle elem = ui.create_element();

    ui.bind_tween_scalar(tween, posx_curve, elem, UiTweenProperty::PosX);
    curves.play_tween(tween);
    curves.update_fixed(0.5f, scene);
    ui.update_tween_bindings(curves);

    CHECK(ui.element_rect(elem).x == doctest::Approx(100.0f));
}

TEST_CASE("bind_tween_color drives element color") {
    CurveSystem curves;
    SceneSystem scene;
    UiSystem    ui;

    ColorCurveDesc d;
    d.interp    = CurveInterp::Linear;
    d.keyframes = {
        ColorKeyframe{0.0f, Color{0,0,0,1}},
        ColorKeyframe{1.0f, Color{1,1,1,1}},
    };
    ColorCurveHandle color_curve = curves.register_color_curve(std::move(d));

    TweenHandle tween  = make_ui_tween(curves, scene);
    UiElementHandle elem = ui.create_element();
    ui.set_element_color(elem, Color{0,0,0,1});

    ui.bind_tween_color(tween, color_curve, elem);
    curves.play_tween(tween);
    curves.update_fixed(1.0f, scene);
    ui.update_tween_bindings(curves);

    Color c = ui.element_color(elem);
    CHECK(c.r == doctest::Approx(1.0f).epsilon(0.01f));
}

TEST_CASE("unbind_tween removes binding") {
    CurveSystem curves;
    SceneSystem scene;
    UiSystem    ui;

    ScalarCurveHandle opacity_curve = make_opacity_curve(curves);
    TweenHandle tween = make_ui_tween(curves, scene);
    UiElementHandle elem = ui.create_element();

    ui.bind_tween_scalar(tween, opacity_curve, elem, UiTweenProperty::Opacity);
    ui.unbind_tween(tween);

    // Set opacity to a known value
    ui.set_element_opacity(elem, 0.5f);
    curves.play_tween(tween);
    curves.update_fixed(0.9f, scene);
    // After unbind, update_tween_bindings should NOT change the opacity
    ui.update_tween_bindings(curves);
    CHECK(ui.element_opacity(elem) == doctest::Approx(0.5f));
}

TEST_CASE("update_tween_bindings on destroyed element does not crash") {
    CurveSystem curves;
    SceneSystem scene;
    UiSystem    ui;

    ScalarCurveHandle opacity_curve = make_opacity_curve(curves);
    TweenHandle tween = make_ui_tween(curves, scene);
    UiElementHandle elem = ui.create_element();

    ui.bind_tween_scalar(tween, opacity_curve, elem, UiTweenProperty::Opacity);
    ui.destroy_element(elem);  // binding references a dead element

    curves.play_tween(tween);
    curves.update_fixed(0.5f, scene);
    ui.update_tween_bindings(curves);  // must not crash
}
