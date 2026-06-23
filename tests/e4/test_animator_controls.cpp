#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/animation.hpp>
#include <mgl3d/asset.hpp>

using namespace mgl3d;

static ModelSkin make_skin() {
    ModelSkin s;
    s.id.local_id = 1;
    s.id.type     = SubresourceType::Skin;
    ModelJoint j;
    j.id.local_id        = 2;
    j.parent_joint_index = -1;
    j.inverse_bind       = Mat4::identity();
    s.joints.push_back(j);
    return s;
}

static AnimClipHandle make_loop_clip(AnimatorSystem& sys, SkeletonHandle skel) {
    AnimSampler s;
    s.interpolation = AnimInterpolation::Linear;
    s.times  = {0.0f, 1.0f};
    s.values = {0,0,0,  1,0,0};
    AnimChannel ch;
    ch.joint_index = 0; ch.target = AnimChannelTarget::Translation; ch.sampler_index = 0;
    ModelAnimClip clip;
    clip.id.local_id = 10; clip.id.type = SubresourceType::AnimationClip;
    clip.duration = 1.0f; clip.skin_index = 0;
    clip.samplers.push_back(s);
    clip.channels.push_back(ch);
    return sys.register_anim_clip(clip, skel);
}

// ============================================================
// Initial state
// ============================================================

TEST_CASE("New animator starts in Idle state") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimatorHandle h    = sys.create_animator(skel);
    CHECK(sys.state(h) == AnimatorState::Idle);
}

// ============================================================
// play / stop / pause / resume
// ============================================================

TEST_CASE("play transitions to Playing") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_loop_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.play(h, {clip, LoopMode::Loop});
    CHECK(sys.state(h) == AnimatorState::Playing);
}

TEST_CASE("stop transitions to Idle") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_loop_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.play(h, {clip, LoopMode::Loop});
    sys.stop(h);
    CHECK(sys.state(h) == AnimatorState::Idle);
}

TEST_CASE("pause transitions to Paused") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_loop_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.play(h, {clip, LoopMode::Loop});
    sys.pause(h);
    CHECK(sys.state(h) == AnimatorState::Paused);
}

TEST_CASE("resume from Paused returns to Playing") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_loop_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.play(h, {clip, LoopMode::Loop});
    sys.pause(h);
    sys.resume(h);
    CHECK(sys.state(h) == AnimatorState::Playing);
}

TEST_CASE("pause while Idle has no effect") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimatorHandle h    = sys.create_animator(skel);

    sys.pause(h);  // no-op
    CHECK(sys.state(h) == AnimatorState::Idle);
}

TEST_CASE("Paused animator does not advance time") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_loop_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.play(h, {clip, LoopMode::Loop});
    sys.update(0.3f);
    sys.pause(h);
    const float t0 = sys.phase(h).time;
    sys.update(0.5f);
    CHECK(sys.phase(h).time == doctest::Approx(t0).epsilon(1e-4f));
}

// ============================================================
// seek and seek_normalized
// ============================================================

TEST_CASE("seek sets playback time") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_loop_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.play(h, {clip, LoopMode::Loop});
    sys.seek(h, 0.75f);
    CHECK(sys.phase(h).time == doctest::Approx(0.75f).epsilon(1e-4f));
}

TEST_CASE("seek_normalized sets playback time as fraction of duration") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_loop_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.play(h, {clip, LoopMode::Loop});
    sys.seek_normalized(h, 0.5f);  // 0.5 × 1.0 = 0.5 sec
    CHECK(sys.phase(h).time == doctest::Approx(0.5f).epsilon(1e-4f));
}

// ============================================================
// set_speed
// ============================================================

TEST_CASE("set_speed affects how fast time advances") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_loop_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.play(h, {clip, LoopMode::Loop, 2.0f});   // 2× speed
    sys.update(0.3f);
    // At 2× speed, 0.3 wall seconds → 0.6 clip seconds (mod 1.0)
    CHECK(sys.phase(h).time == doctest::Approx(0.6f).epsilon(0.01f));
}

// ============================================================
// restart
// ============================================================

TEST_CASE("restart resets time to 0 and increments to Playing if Idle") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_loop_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.play(h, {clip, LoopMode::Loop});
    sys.update(0.5f);
    sys.restart(h);
    CHECK(sys.phase(h).time == doctest::Approx(0.0f).epsilon(1e-4f));
    CHECK(sys.phase(h).loop_count == 0u);
}

// ============================================================
// current_clip
// ============================================================

TEST_CASE("current_clip returns the active clip handle") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_loop_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.play(h, {clip, LoopMode::Loop});
    CHECK(sys.current_clip(h) == clip);
}

// ============================================================
// Phase normalized
// ============================================================

TEST_CASE("phase normalized is in [0,1] during playback") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_loop_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.play(h, {clip, LoopMode::Loop});
    sys.update(0.4f);
    AnimatorPhase p = sys.phase(h);
    CHECK(p.normalized >= 0.0f);
    CHECK(p.normalized <= 1.0f);
}
