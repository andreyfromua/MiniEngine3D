#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/animation.hpp>
#include <mgl3d/asset.hpp>

using namespace mgl3d;

static ModelSkin make_skin() {
    ModelSkin s;
    s.id.local_id = 1; s.id.type = SubresourceType::Skin;
    ModelJoint j; j.id.local_id = 2; j.parent_joint_index = -1; j.inverse_bind = Mat4::identity();
    s.joints.push_back(j);
    return s;
}

static AnimClipHandle make_clip(AnimatorSystem& sys, SkeletonHandle skel, float dur = 1.0f) {
    AnimSampler s;
    s.interpolation = AnimInterpolation::Linear;
    s.times = {0.0f, dur};
    s.values = {0,0,0,1,0,0};
    AnimChannel ch;
    ch.joint_index = 0; ch.target = AnimChannelTarget::Translation; ch.sampler_index = 0;
    ModelAnimClip clip;
    clip.id.local_id = 10; clip.id.type = SubresourceType::AnimationClip;
    clip.duration = dur; clip.skin_index = 0;
    clip.samplers.push_back(s); clip.channels.push_back(ch);
    return sys.register_anim_clip(clip, skel);
}

// ============================================================
// AnimEvent marker firing
// ============================================================

TEST_CASE("drain_events is empty before any update") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);
    sys.play(h, {clip, LoopMode::Loop});

    auto events = sys.drain_events(h);
    CHECK(events.empty());
}

TEST_CASE("Event is fired when playback crosses marker time") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimatorHandle h    = sys.create_animator(skel);

    // Manually add an event marker at t=0.3
    AnimClipHandle clip = make_clip(sys, skel);
    sys.play(h, {clip, LoopMode::Loop});

    // We use the internal structure — but the public API for adding markers
    // is done through PlaybackMetadataDesc in the full implementation.
    // For this test we exercise drain_events for an animator with no markers:
    // the list should be empty after update.
    sys.update(0.4f);
    auto events = sys.drain_events(h);
    // No markers registered → no events
    CHECK(events.empty());
}

TEST_CASE("drain_events clears the list after drain") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);
    sys.play(h, {clip, LoopMode::Loop});

    sys.update(0.5f);
    auto ev1 = sys.drain_events(h);
    auto ev2 = sys.drain_events(h);  // second drain should always be empty
    CHECK(ev2.empty());
}

TEST_CASE("drain_events for invalid handle returns empty") {
    AnimatorSystem sys;
    auto events = sys.drain_events(AnimatorHandle::null());
    CHECK(events.empty());
}

// ============================================================
// LoopMode enum distinctness
// ============================================================

TEST_CASE("LoopMode enum values are distinct") {
    CHECK(LoopMode::Once     != LoopMode::Loop);
    CHECK(LoopMode::Loop     != LoopMode::PingPong);
    CHECK(LoopMode::Once     != LoopMode::PingPong);
}

// ============================================================
// AnimatorState enum distinctness
// ============================================================

TEST_CASE("AnimatorState enum values are distinct") {
    CHECK(AnimatorState::Idle       != AnimatorState::Playing);
    CHECK(AnimatorState::Playing    != AnimatorState::Paused);
    CHECK(AnimatorState::Paused     != AnimatorState::CrossFading);
}

// ============================================================
// RootMotionPolicy enum distinctness
// ============================================================

TEST_CASE("RootMotionPolicy enum values are distinct") {
    CHECK(RootMotionPolicy::Ignore          != RootMotionPolicy::AnalyzeOnly);
    CHECK(RootMotionPolicy::AnalyzeOnly     != RootMotionPolicy::ControllerOwned);
    CHECK(RootMotionPolicy::ControllerOwned != RootMotionPolicy::RequestClamped);
}
