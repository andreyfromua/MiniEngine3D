#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/curve.hpp>
#include <mgl3d/scene.hpp>

using namespace mgl3d;

// Helper: make a simple Vec3 curve from (0,0,0) to (target, 0, 0) over 1 second
static Vec3CurveHandle make_x_curve(CurveSystem& curves, float target, float duration = 1.0f) {
    Vec3CurveDesc desc;
    desc.interp = CurveInterp::Linear;
    desc.keyframes = {
        {0.0f,     {0.0f,   0.0f, 0.0f}},
        {duration, {target, 0.0f, 0.0f}}
    };
    return curves.register_vec3_curve(std::move(desc));
}

// Helper: make a scalar curve 0→1 over 1 second
static ScalarCurveHandle make_scalar_curve(CurveSystem& curves, float duration = 1.0f) {
    ScalarCurveDesc desc;
    desc.interp = CurveInterp::Linear;
    desc.keyframes = {{0.0f, 0.0f}, {duration, 1.0f}};
    return curves.register_scalar_curve(std::move(desc));
}

TEST_CASE("create_tween returns valid handle") {
    SceneSystem scene;
    CurveSystem curves;

    EntityHandle e = scene.create_entity();
    Vec3CurveHandle vc = make_x_curve(curves, 10.0f);

    TweenDesc desc;
    desc.target     = TweenTarget::EntityTranslation;
    desc.entity     = e;
    desc.vec3_curve = vc;
    TweenHandle t = curves.create_tween(desc, scene);
    CHECK(t.is_valid());
    CHECK(curves.tween_valid(t));
}

TEST_CASE("create_tween with invalid entity returns null handle") {
    SceneSystem scene;
    CurveSystem curves;

    TweenDesc desc;
    desc.target     = TweenTarget::EntityTranslation;
    desc.entity     = EntityHandle::null();
    desc.vec3_curve = make_x_curve(curves, 1.0f);
    TweenHandle t = curves.create_tween(desc, scene);
    CHECK(!t.is_valid());
}

TEST_CASE("tween starts stopped") {
    SceneSystem scene;
    CurveSystem curves;

    EntityHandle e = scene.create_entity();
    TweenDesc desc;
    desc.target     = TweenTarget::EntityTranslation;
    desc.entity     = e;
    desc.vec3_curve = make_x_curve(curves, 10.0f);
    TweenHandle t = curves.create_tween(desc, scene);
    CHECK(!curves.tween_playing(t));
    CHECK(curves.tween_time(t) == doctest::Approx(0.0f));
}

TEST_CASE("play_tween starts playback") {
    SceneSystem scene;
    CurveSystem curves;

    EntityHandle e = scene.create_entity();
    TweenDesc desc;
    desc.target     = TweenTarget::EntityTranslation;
    desc.entity     = e;
    desc.vec3_curve = make_x_curve(curves, 10.0f);
    TweenHandle t = curves.create_tween(desc, scene);
    curves.play_tween(t);
    CHECK(curves.tween_playing(t));
}

TEST_CASE("update_fixed advances tween and writes to entity translation") {
    SceneSystem scene;
    CurveSystem curves;

    EntityHandle e = scene.create_entity();
    Vec3CurveHandle vc = make_x_curve(curves, 10.0f, 1.0f);

    TweenDesc desc;
    desc.target      = TweenTarget::EntityTranslation;
    desc.entity      = e;
    desc.vec3_curve  = vc;
    desc.time_domain = TweenTimeDomain::Fixed;
    TweenHandle t = curves.create_tween(desc, scene);
    curves.play_tween(t);

    curves.update_fixed(0.5f, scene);
    scene.propagate_transforms();

    LocalTransform lt = scene.local_transform(e);
    CHECK(lt.translation.x == doctest::Approx(5.0f).epsilon(0.1f));
}

TEST_CASE("stop_tween pauses playback") {
    SceneSystem scene;
    CurveSystem curves;

    EntityHandle e = scene.create_entity();
    TweenDesc desc;
    desc.target     = TweenTarget::EntityTranslation;
    desc.entity     = e;
    desc.vec3_curve = make_x_curve(curves, 10.0f);
    TweenHandle t = curves.create_tween(desc, scene);
    curves.play_tween(t);
    curves.stop_tween(t);
    CHECK(!curves.tween_playing(t));
}

TEST_CASE("seek_tween sets tween time") {
    SceneSystem scene;
    CurveSystem curves;

    EntityHandle e = scene.create_entity();
    TweenDesc desc;
    desc.target     = TweenTarget::EntityTranslation;
    desc.entity     = e;
    desc.vec3_curve = make_x_curve(curves, 10.0f);
    TweenHandle t = curves.create_tween(desc, scene);
    curves.seek_tween(t, 0.75f);
    CHECK(curves.tween_time(t) == doctest::Approx(0.75f).epsilon(0.001f));
}

TEST_CASE("Loop mode wraps time around on completion") {
    SceneSystem scene;
    CurveSystem curves;

    EntityHandle e = scene.create_entity();
    Vec3CurveHandle vc = make_x_curve(curves, 10.0f, 1.0f);

    TweenDesc desc;
    desc.target      = TweenTarget::EntityTranslation;
    desc.entity      = e;
    desc.vec3_curve  = vc;
    desc.loop_mode   = TweenLoopMode::Loop;
    desc.time_domain = TweenTimeDomain::Fixed;
    TweenHandle t = curves.create_tween(desc, scene);
    curves.play_tween(t);

    // Advance past the end (1.3s total)
    curves.update_fixed(1.3f, scene);
    // Time should have wrapped — tween is still playing
    CHECK(curves.tween_playing(t));
    float time = curves.tween_time(t);
    CHECK(time < 1.0f);  // wrapped back inside duration
}

TEST_CASE("Once mode stops after one cycle") {
    SceneSystem scene;
    CurveSystem curves;

    EntityHandle e = scene.create_entity();
    Vec3CurveHandle vc = make_x_curve(curves, 10.0f, 1.0f);

    TweenDesc desc;
    desc.target      = TweenTarget::EntityTranslation;
    desc.entity      = e;
    desc.vec3_curve  = vc;
    desc.loop_mode   = TweenLoopMode::Once;
    desc.time_domain = TweenTimeDomain::Fixed;
    TweenHandle t = curves.create_tween(desc, scene);
    curves.play_tween(t);

    curves.update_fixed(2.0f, scene);
    CHECK(!curves.tween_playing(t));
}

TEST_CASE("EntityVisibility tween sets entity visibility") {
    SceneSystem scene;
    CurveSystem curves;

    EntityHandle e = scene.create_entity();
    ScalarCurveHandle sc = make_scalar_curve(curves, 1.0f);

    TweenDesc desc;
    desc.target       = TweenTarget::EntityVisibility;
    desc.entity       = e;
    desc.scalar_curve = sc;
    desc.time_domain  = TweenTimeDomain::Fixed;
    TweenHandle t = curves.create_tween(desc, scene);
    curves.play_tween(t);

    // At t=0.0 value=0 → invisible
    curves.update_fixed(0.0f, scene);
    // exact behaviour at boundary is implementation-defined, just don't crash

    // At t=0.8 value=0.8 >= 0.5 → visible
    curves.seek_tween(t, 0.8f);
    curves.update_fixed(0.0f, scene);
    CHECK(scene.visible(e));
}

TEST_CASE("destroy_tween invalidates handle") {
    SceneSystem scene;
    CurveSystem curves;

    EntityHandle e = scene.create_entity();
    TweenDesc desc;
    desc.target     = TweenTarget::EntityTranslation;
    desc.entity     = e;
    desc.vec3_curve = make_x_curve(curves, 10.0f);
    TweenHandle t = curves.create_tween(desc, scene);
    curves.destroy_tween(t);
    CHECK(!curves.tween_valid(t));
}
