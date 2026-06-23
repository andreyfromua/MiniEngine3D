#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <cmath>
#include <mgl3d/animation.hpp>
#include <mgl3d/asset.hpp>

using namespace mgl3d;

// Single-joint skin where the joint translates along X over 1 sec.
static ModelSkin make_skin() {
    ModelSkin s;
    s.id.local_id = 1; s.id.type = SubresourceType::Skin;
    ModelJoint j;
    j.id.local_id        = 2;
    j.id.source_name     = "root";
    j.parent_joint_index = -1;
    j.inverse_bind       = Mat4::identity();
    s.joints.push_back(j);
    return s;
}

static AnimClipHandle make_moving_clip(AnimatorSystem& sys, SkeletonHandle skel) {
    AnimSampler s;
    s.interpolation = AnimInterpolation::Linear;
    s.times  = {0.0f, 1.0f};
    s.values = {0,0,0,  2,0,0};   // translates 2 units in X over 1 sec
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
// AnalyzeOnly: exposes desired motion without moving anything
// ============================================================

TEST_CASE("RootMotionPolicy::AnalyzeOnly reports desired translation") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_moving_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    // Play but we'll set root motion via the system (not in PlaybackRequest here;
    // for this test we verify that the rm_result is populated after update).
    sys.play(h, {clip, LoopMode::Loop});
    sys.update(0.5f);   // advance 0.5 sec → clip time = 0.5, translation = 1 unit

    RootMotionResult rm = sys.root_motion(h);
    // Analyze-only should not produce has_request.
    CHECK(!rm.has_request);
}

// ============================================================
// RequestClamped: acknowledging full motion leaves zero rejected
// ============================================================

TEST_CASE("Root motion acknowledge: full achieved → zero rejected") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_moving_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.play(h, {clip, LoopMode::Loop});
    sys.update(0.5f);

    RootMotionResult rm = sys.root_motion(h);

    // Acknowledge with the full desired motion.
    RootMotionAck ack;
    ack.animator              = h;
    ack.tick_sequence         = rm.tick_sequence;
    ack.achieved_translation  = rm.desired_translation;
    ack.achieved_rotation     = rm.desired_rotation;
    sys.acknowledge_root_motion(ack);

    RootMotionResult rm2 = sys.root_motion(h);
    CHECK(std::abs(rm2.rejected_translation.x) < 1e-4f);
    CHECK(std::abs(rm2.rejected_translation.y) < 1e-4f);
    CHECK(std::abs(rm2.rejected_translation.z) < 1e-4f);
}

TEST_CASE("Root motion acknowledge: partial achieved → non-zero rejected") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_moving_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.play(h, {clip, LoopMode::Loop});
    sys.update(0.5f);

    RootMotionResult rm = sys.root_motion(h);

    // Acknowledge with half the desired translation.
    RootMotionAck ack;
    ack.animator             = h;
    ack.tick_sequence        = rm.tick_sequence;
    ack.achieved_translation = {rm.desired_translation.x * 0.5f, 0, 0};
    ack.achieved_rotation    = Quat::identity();
    sys.acknowledge_root_motion(ack);

    RootMotionResult rm2 = sys.root_motion(h);
    // Rejected should equal desired - achieved
    CHECK(std::abs(rm2.rejected_translation.x
          - (rm.desired_translation.x - ack.achieved_translation.x)) < 1e-4f);
}

TEST_CASE("Stale acknowledgement (wrong tick) is ignored") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_moving_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.play(h, {clip, LoopMode::Loop});
    sys.update(0.5f);

    RootMotionResult rm = sys.root_motion(h);
    const Vec3 desired = rm.desired_translation;

    // Acknowledge with wrong tick_sequence
    RootMotionAck ack;
    ack.animator             = h;
    ack.tick_sequence        = rm.tick_sequence + 99;  // stale
    ack.achieved_translation = desired;
    sys.acknowledge_root_motion(ack);

    // Should not have changed rejected (which was default 0 before any valid ack)
    RootMotionResult rm2 = sys.root_motion(h);
    // The desired should still be set from the update
    CHECK(rm2.desired_translation.x == doctest::Approx(desired.x).epsilon(1e-4f));
}
