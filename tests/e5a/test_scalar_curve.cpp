#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/curve.hpp>

using namespace mgl3d;

TEST_CASE("Linear scalar curve: interpolates between two keyframes") {
    CurveSystem curves;
    ScalarCurveDesc desc;
    desc.interp = CurveInterp::Linear;
    desc.keyframes = {{0.0f, 0.0f}, {1.0f, 10.0f}};
    ScalarCurveHandle h = curves.register_scalar_curve(std::move(desc));
    REQUIRE(h.is_valid());
    CHECK(curves.evaluate_scalar(h, 0.0f)  == doctest::Approx(0.0f).epsilon(0.001f));
    CHECK(curves.evaluate_scalar(h, 0.5f)  == doctest::Approx(5.0f).epsilon(0.001f));
    CHECK(curves.evaluate_scalar(h, 1.0f)  == doctest::Approx(10.0f).epsilon(0.001f));
}

TEST_CASE("Step scalar curve: holds keyframe value until next time") {
    CurveSystem curves;
    ScalarCurveDesc desc;
    desc.interp = CurveInterp::Step;
    desc.keyframes = {{0.0f, 1.0f}, {0.5f, 5.0f}, {1.0f, 9.0f}};
    ScalarCurveHandle h = curves.register_scalar_curve(std::move(desc));
    CHECK(curves.evaluate_scalar(h, 0.0f)  == doctest::Approx(1.0f).epsilon(0.001f));
    CHECK(curves.evaluate_scalar(h, 0.25f) == doctest::Approx(1.0f).epsilon(0.001f));
    CHECK(curves.evaluate_scalar(h, 0.75f) == doctest::Approx(5.0f).epsilon(0.001f));
}

TEST_CASE("Smooth scalar curve: passes through endpoints") {
    CurveSystem curves;
    ScalarCurveDesc desc;
    desc.interp = CurveInterp::Smooth;
    desc.keyframes = {{0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 10.0f, 0.0f, 0.0f}};
    ScalarCurveHandle h = curves.register_scalar_curve(std::move(desc));
    CHECK(curves.evaluate_scalar(h, 0.0f) == doctest::Approx(0.0f).epsilon(0.001f));
    CHECK(curves.evaluate_scalar(h, 1.0f) == doctest::Approx(10.0f).epsilon(0.001f));
}

TEST_CASE("Smooth scalar midpoint is near linear midpoint for zero tangents") {
    CurveSystem curves;
    ScalarCurveDesc desc;
    desc.interp = CurveInterp::Smooth;
    desc.keyframes = {{0.0f, 0.0f, 0.0f, 0.0f}, {1.0f, 10.0f, 0.0f, 0.0f}};
    ScalarCurveHandle h = curves.register_scalar_curve(std::move(desc));
    // Cubic Hermite with zero tangents is between 0 and 10 at t=0.5
    float mid = curves.evaluate_scalar(h, 0.5f);
    CHECK(mid > 0.0f);
    CHECK(mid < 10.0f);
}

TEST_CASE("scalar_curve_duration returns last key time") {
    CurveSystem curves;
    ScalarCurveDesc desc;
    desc.interp = CurveInterp::Linear;
    desc.keyframes = {{0.0f, 0.0f}, {2.5f, 1.0f}};
    ScalarCurveHandle h = curves.register_scalar_curve(std::move(desc));
    CHECK(curves.scalar_curve_duration(h) == doctest::Approx(2.5f).epsilon(0.001f));
}

TEST_CASE("Evaluation clamps at start and end") {
    CurveSystem curves;
    ScalarCurveDesc desc;
    desc.interp = CurveInterp::Linear;
    desc.keyframes = {{1.0f, 3.0f}, {2.0f, 7.0f}};
    ScalarCurveHandle h = curves.register_scalar_curve(std::move(desc));
    CHECK(curves.evaluate_scalar(h, 0.0f)  == doctest::Approx(3.0f).epsilon(0.001f));  // clamp at start
    CHECK(curves.evaluate_scalar(h, 99.0f) == doctest::Approx(7.0f).epsilon(0.001f)); // clamp at end
}

TEST_CASE("evaluate_scalar on null handle returns 0") {
    CurveSystem curves;
    CHECK(curves.evaluate_scalar(ScalarCurveHandle::null(), 0.5f) == doctest::Approx(0.0f));
}

TEST_CASE("Multi-segment linear curve interpolates each segment correctly") {
    CurveSystem curves;
    ScalarCurveDesc desc;
    desc.interp = CurveInterp::Linear;
    desc.keyframes = {{0.0f, 0.0f}, {1.0f, 2.0f}, {2.0f, 0.0f}};
    ScalarCurveHandle h = curves.register_scalar_curve(std::move(desc));
    CHECK(curves.evaluate_scalar(h, 0.5f)  == doctest::Approx(1.0f).epsilon(0.001f));
    CHECK(curves.evaluate_scalar(h, 1.5f)  == doctest::Approx(1.0f).epsilon(0.001f));
}
