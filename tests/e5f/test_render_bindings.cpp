#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/ui.hpp>
#include <mgl3d/render.hpp>
#include <mgl3d/curve.hpp>
#include <mgl3d/scene.hpp>

using namespace mgl3d;

static TweenHandle make_clock_tween(CurveSystem& curves, const SceneSystem& scene) {
    TweenDesc td;
    td.target      = TweenTarget::None;
    td.time_domain = TweenTimeDomain::Fixed;
    td.loop_mode   = TweenLoopMode::Once;
    td.speed       = 1.0f;
    return curves.create_tween(td, scene);
}

static ScalarCurveHandle make_scalar_ramp(CurveSystem& curves, float from, float to) {
    ScalarCurveDesc d;
    d.interp = CurveInterp::Linear;
    d.keyframes = {ScalarKeyframe{0.0f, from}, ScalarKeyframe{1.0f, to}};
    return curves.register_scalar_curve(std::move(d));
}

static ColorCurveHandle make_color_ramp(CurveSystem& curves, Color a, Color b) {
    ColorCurveDesc d;
    d.interp = CurveInterp::Linear;
    d.keyframes = {ColorKeyframe{0.0f, a}, ColorKeyframe{1.0f, b}};
    return curves.register_color_curve(std::move(d));
}

TEST_CASE("bind_tween_to_light_intensity drives directional light intensity") {
    CurveSystem  curves;
    SceneSystem  scene;
    UiSystem     ui;
    RenderSystem renderer;

    DirectionalLight initial;
    initial.intensity = 0.5f;
    renderer.set_directional_light(initial);

    auto tween       = make_clock_tween(curves, scene);
    auto curve       = make_scalar_ramp(curves, 0.5f, 2.0f);

    ui.bind_tween_to_light_intensity(tween, curve);
    curves.play_tween(tween);
    curves.update_fixed(0.5f, scene);   // t = 0.5 → intensity should be ~1.25

    ui.update_render_bindings(curves, renderer);

    CHECK(renderer.directional_light().intensity > 0.5f);
    CHECK(renderer.directional_light().intensity < 2.0f);
}

TEST_CASE("bind_tween_to_light_intensity at t=0 yields start value") {
    CurveSystem  curves;
    SceneSystem  scene;
    UiSystem     ui;
    RenderSystem renderer;

    auto tween = make_clock_tween(curves, scene);
    auto curve = make_scalar_ramp(curves, 1.5f, 3.0f);

    ui.bind_tween_to_light_intensity(tween, curve);
    curves.play_tween(tween);
    // Do NOT advance time — tween stays at t=0
    ui.update_render_bindings(curves, renderer);

    CHECK(renderer.directional_light().intensity == doctest::Approx(1.5f));
}

TEST_CASE("bind_tween_to_light_color drives directional light color") {
    CurveSystem  curves;
    SceneSystem  scene;
    UiSystem     ui;
    RenderSystem renderer;

    Color warm{1.0f, 0.8f, 0.5f, 1.0f};
    Color cool{0.5f, 0.7f, 1.0f, 1.0f};
    auto tween = make_clock_tween(curves, scene);
    auto curve = make_color_ramp(curves, warm, cool);

    ui.bind_tween_to_light_color(tween, curve);
    curves.play_tween(tween);
    curves.update_fixed(1.0f, scene);  // t=1 → cool

    ui.update_render_bindings(curves, renderer);
    Color got = renderer.directional_light().color;
    CHECK(got.b > got.r);  // blue dominant after full interpolation
}

TEST_CASE("bind_tween_to_active_camera_fov drives camera fov") {
    CurveSystem  curves;
    SceneSystem  scene;
    UiSystem     ui;
    RenderSystem renderer;

    auto tween = make_clock_tween(curves, scene);
    auto curve = make_scalar_ramp(curves, 1.0472f, 0.5236f);  // 60→30 deg

    ui.bind_tween_to_active_camera_fov(tween, curve);
    curves.play_tween(tween);
    curves.update_fixed(1.0f, scene);  // t=1 → 0.5236

    ui.update_render_bindings(curves, renderer);
    CHECK(renderer.active_camera_fov() == doctest::Approx(0.5236f).epsilon(0.01f));
}

TEST_CASE("unbind_render_tween stops the binding from applying") {
    CurveSystem  curves;
    SceneSystem  scene;
    UiSystem     ui;
    RenderSystem renderer;

    // Set a known baseline
    DirectionalLight base;
    base.intensity = 2.0f;
    renderer.set_directional_light(base);

    auto tween = make_clock_tween(curves, scene);
    auto curve = make_scalar_ramp(curves, 5.0f, 10.0f);

    ui.bind_tween_to_light_intensity(tween, curve);
    ui.unbind_render_tween(tween);

    curves.play_tween(tween);
    curves.update_fixed(0.5f, scene);
    ui.update_render_bindings(curves, renderer);

    // After unbind, intensity must stay at baseline
    CHECK(renderer.directional_light().intensity == doctest::Approx(2.0f));
}

TEST_CASE("update_render_bindings with invalid tween does not crash") {
    CurveSystem  curves;
    SceneSystem  scene;
    UiSystem     ui;
    RenderSystem renderer;

    TweenHandle bad{};  // null handle
    auto curve = make_scalar_ramp(curves, 1.0f, 2.0f);

    ui.bind_tween_to_light_intensity(bad, curve);
    ui.update_render_bindings(curves, renderer);  // must not crash
}

TEST_CASE("bind_tween_to_material_param drives a scalar parameter") {
    CurveSystem  curves;
    SceneSystem  scene;
    UiSystem     ui;
    RenderSystem renderer;

    // Register a package with a scalar parameter named "u_roughness_factor"
    ShaderPackageDecl pkg_decl;
    pkg_decl.name            = "test.mat";
    pkg_decl.vertex_source   = "void main() {}";
    pkg_decl.fragment_source = "void main() {}";
    pkg_decl.vertex_contract = {{VertexSemantic::Position, 0}};
    pkg_decl.parameters = {{"u_roughness_factor", ShaderParamType::Scalar, 1, false,
                             ShaderParamValue::make_scalar(0.5f)}};
    ShaderPackageHandle pkg{};
    Status ps = renderer.register_shader_package(pkg_decl, pkg);
    REQUIRE(ps.is_ok());

    MaterialDesc md;
    md.package = pkg;
    MaterialHandle mat{};
    REQUIRE(renderer.create_material(md, mat).is_ok());

    MaterialInstanceDesc id;
    id.base = mat;
    MaterialInstanceHandle inst{};
    REQUIRE(renderer.create_material_instance(id, inst).is_ok());

    auto tween = make_clock_tween(curves, scene);
    auto curve = make_scalar_ramp(curves, 0.5f, 0.1f);  // roughness fades to 0.1

    ui.bind_tween_to_material_param(tween, curve, inst, "u_roughness_factor");
    curves.play_tween(tween);
    curves.update_fixed(1.0f, scene);  // t=1 → roughness = 0.1
    ui.update_render_bindings(curves, renderer);

    ShaderParamValue got;
    CHECK(renderer.instance_parameter(inst, "u_roughness_factor", got));
    CHECK(got.scalar == doctest::Approx(0.1f).epsilon(0.01f));
}
