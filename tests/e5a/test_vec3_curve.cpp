#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/curve.hpp>

using namespace mgl3d;

TEST_CASE("Linear Vec3 curve: interpolates x, y, z independently") {
    CurveSystem curves;
    Vec3CurveDesc desc;
    desc.interp = CurveInterp::Linear;
    desc.keyframes = {
        {0.0f, {0.0f, 0.0f, 0.0f}},
        {1.0f, {4.0f, 2.0f, 8.0f}}
    };
    Vec3CurveHandle h = curves.register_vec3_curve(std::move(desc));
    REQUIRE(h.is_valid());

    Vec3 v = curves.evaluate_vec3(h, 0.5f);
    CHECK(v.x == doctest::Approx(2.0f).epsilon(0.001f));
    CHECK(v.y == doctest::Approx(1.0f).epsilon(0.001f));
    CHECK(v.z == doctest::Approx(4.0f).epsilon(0.001f));
}

TEST_CASE("Vec3 curve returns start value at t=0") {
    CurveSystem curves;
    Vec3CurveDesc desc;
    desc.interp = CurveInterp::Linear;
    desc.keyframes = {
        {0.0f, {1.0f, 2.0f, 3.0f}},
        {1.0f, {5.0f, 6.0f, 7.0f}}
    };
    Vec3CurveHandle h = curves.register_vec3_curve(std::move(desc));
    Vec3 v = curves.evaluate_vec3(h, 0.0f);
    CHECK(v.x == doctest::Approx(1.0f).epsilon(0.001f));
    CHECK(v.y == doctest::Approx(2.0f).epsilon(0.001f));
    CHECK(v.z == doctest::Approx(3.0f).epsilon(0.001f));
}

TEST_CASE("Vec3 curve clamps at boundaries") {
    CurveSystem curves;
    Vec3CurveDesc desc;
    desc.interp = CurveInterp::Linear;
    desc.keyframes = {
        {0.5f, {1.0f, 0.0f, 0.0f}},
        {1.5f, {2.0f, 0.0f, 0.0f}}
    };
    Vec3CurveHandle h = curves.register_vec3_curve(std::move(desc));
    Vec3 before = curves.evaluate_vec3(h, 0.0f);
    Vec3 after  = curves.evaluate_vec3(h, 9.9f);
    CHECK(before.x == doctest::Approx(1.0f).epsilon(0.001f));
    CHECK(after.x  == doctest::Approx(2.0f).epsilon(0.001f));
}

TEST_CASE("vec3_curve_duration returns last keyframe time") {
    CurveSystem curves;
    Vec3CurveDesc desc;
    desc.interp = CurveInterp::Linear;
    desc.keyframes = {
        {0.0f, {0.0f, 0.0f, 0.0f}},
        {3.0f, {1.0f, 1.0f, 1.0f}}
    };
    Vec3CurveHandle h = curves.register_vec3_curve(std::move(desc));
    CHECK(curves.vec3_curve_duration(h) == doctest::Approx(3.0f).epsilon(0.001f));
}

TEST_CASE("Step Vec3 curve holds value until next key") {
    CurveSystem curves;
    Vec3CurveDesc desc;
    desc.interp = CurveInterp::Step;
    desc.keyframes = {
        {0.0f,  {0.0f,  0.0f, 0.0f}},
        {0.5f,  {10.0f, 0.0f, 0.0f}},
        {1.0f,  {20.0f, 0.0f, 0.0f}}
    };
    Vec3CurveHandle h = curves.register_vec3_curve(std::move(desc));
    Vec3 v0 = curves.evaluate_vec3(h, 0.25f);
    CHECK(v0.x == doctest::Approx(0.0f).epsilon(0.001f));
    Vec3 v1 = curves.evaluate_vec3(h, 0.75f);
    CHECK(v1.x == doctest::Approx(10.0f).epsilon(0.001f));
}

TEST_CASE("evaluate_vec3 on null handle returns zero") {
    CurveSystem curves;
    Vec3 v = curves.evaluate_vec3(Vec3CurveHandle::null(), 0.5f);
    CHECK(v.x == doctest::Approx(0.0f));
    CHECK(v.y == doctest::Approx(0.0f));
    CHECK(v.z == doctest::Approx(0.0f));
}
