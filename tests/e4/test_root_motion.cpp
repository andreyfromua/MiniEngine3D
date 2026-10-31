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

static AnimClipHandle make_oriented_moving_clip(AnimatorSystem& sys, SkeletonHandle skel) {
    const Quat root_basis = quat_from_axis_angle({1.0f, 0.0f, 0.0f}, -k_half_pi);

    AnimSampler translation;
    translation.interpolation = AnimInterpolation::Linear;
    translation.times  = {0.0f, 1.0f};
    translation.values = {0,0,0,  2,0,0};

    AnimSampler rotation;
    rotation.interpolation = AnimInterpolation::Linear;
    rotation.times = {0.0f, 1.0f};
    rotation.values = {
        root_basis.x, root_basis.y, root_basis.z, root_basis.w,
        root_basis.x, root_basis.y, root_basis.z, root_basis.w,
    };

    AnimChannel t_ch;
    t_ch.joint_index = 0;
    t_ch.target = AnimChannelTarget::Translation;
    t_ch.sampler_index = 0;

    AnimChannel r_ch;
    r_ch.joint_index = 0;
    r_ch.target = AnimChannelTarget::Rotation;
    r_ch.sampler_index = 1;

    ModelAnimClip clip;
    clip.id.local_id = 11;
    clip.id.type = SubresourceType::AnimationClip;
    clip.duration = 1.0f;
    clip.skin_index = 0;
    clip.samplers.push_back(translation);
    clip.samplers.push_back(rotation);
    clip.channels.push_back(t_ch);
    clip.channels.push_back(r_ch);
    return sys.register_anim_clip(clip, skel);
}

static AnimClipHandle make_crouch_jump_clip(AnimatorSystem& sys, SkeletonHandle skel) {
    AnimSampler s;
    s.interpolation = AnimInterpolation::Linear;
    s.times  = {0.0f, 0.5f, 1.0f};
    s.values = {
        0.0f,  0.0f, 0.0f,
        1.0f, -0.2f, 0.0f,
        2.0f,  0.0f, 0.0f,
    };

    AnimChannel ch;
    ch.joint_index = 0;
    ch.target = AnimChannelTarget::Translation;
    ch.sampler_index = 0;

    ModelAnimClip clip;
    clip.id.local_id = 12;
    clip.id.type = SubresourceType::AnimationClip;
    clip.duration = 1.0f;
    clip.skin_index = 0;
    clip.samplers.push_back(s);
    clip.channels.push_back(ch);
    return sys.register_anim_clip(clip, skel);
}

static AnimClipHandle make_visual_root_pose_clip(AnimatorSystem& sys, SkeletonHandle skel) {
    const Quat lean = quat_from_axis_angle({0.0f, 0.0f, 1.0f}, k_half_pi * 0.5f);

    AnimSampler translation;
    translation.interpolation = AnimInterpolation::Linear;
    translation.times  = {0.0f, 0.5f};
    translation.values = {0,0,0,  1,0,0};

    AnimSampler rotation;
    rotation.interpolation = AnimInterpolation::Linear;
    rotation.times = {0.0f, 0.5f};
    rotation.values = {
        0.0f, 0.0f, 0.0f, 1.0f,
        lean.x, lean.y, lean.z, lean.w,
    };

    AnimChannel t_ch;
    t_ch.joint_index = 0;
    t_ch.target = AnimChannelTarget::Translation;
    t_ch.sampler_index = 0;

    AnimChannel r_ch;
    r_ch.joint_index = 0;
    r_ch.target = AnimChannelTarget::Rotation;
    r_ch.sampler_index = 1;

    ModelAnimClip clip;
    clip.id.local_id = 13;
    clip.id.type = SubresourceType::AnimationClip;
    clip.duration = 0.5f;
    clip.skin_index = 0;
    clip.samplers.push_back(translation);
    clip.samplers.push_back(rotation);
    clip.channels.push_back(t_ch);
    clip.channels.push_back(r_ch);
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

    sys.set_root_motion_policy(h, RootMotionPolicy::AnalyzeOnly, 0);
    sys.play(h, {clip, LoopMode::Loop});
    sys.update(0.5f);   // advance 0.5 sec → clip time = 0.5, translation = 1 unit

    RootMotionResult rm = sys.root_motion(h);
    // Analyze-only should not produce has_request.
    CHECK(!rm.has_request);
    CHECK(rm.desired_translation.x == doctest::Approx(1.0f).epsilon(1e-4f));
}

// ============================================================
// RequestClamped: acknowledging full motion leaves zero rejected
// ============================================================

TEST_CASE("Root motion acknowledge: full achieved → zero rejected") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_moving_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.set_root_motion_policy(h, RootMotionPolicy::RequestClamped, 0);
    sys.play(h, {clip, LoopMode::Loop});
    sys.update(0.5f);

    RootMotionResult rm = sys.root_motion(h);
    CHECK(rm.has_request);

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

    sys.set_root_motion_policy(h, RootMotionPolicy::RequestClamped, 0);
    sys.play(h, {clip, LoopMode::Loop});
    sys.update(0.5f);

    RootMotionResult rm = sys.root_motion(h);
    CHECK(rm.has_request);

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

TEST_CASE("RequestClamped preserves root joint orientation basis") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_oriented_moving_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.play(h, {clip, LoopMode::Loop});
    sys.update(0.0f);

    const Quat anchor = sys.joint_local_transform(h, 0).rotation;
    sys.set_root_motion_policy(h, RootMotionPolicy::RequestClamped, 0);
    sys.update(0.5f);

    RootMotionResult rm = sys.root_motion(h);
    CHECK(rm.has_request);
    CHECK(rm.desired_translation.x == doctest::Approx(1.0f).epsilon(1e-4f));

    const Quat visual_root = sys.joint_local_transform(h, 0).rotation;
    const Vec3 expected_up = rotate(anchor, {0.0f, 1.0f, 0.0f});
    const Vec3 actual_up = rotate(visual_root, {0.0f, 1.0f, 0.0f});
    CHECK(actual_up.x == doctest::Approx(expected_up.x).epsilon(1e-4f));
    CHECK(actual_up.y == doctest::Approx(expected_up.y).epsilon(1e-4f));
    CHECK(actual_up.z == doctest::Approx(expected_up.z).epsilon(1e-4f));
}

TEST_CASE("RequestClamped preserves unaccepted vertical root pose") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_crouch_jump_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.set_root_motion_policy(h, RootMotionPolicy::RequestClamped, 0);
    sys.play(h, {clip, LoopMode::Once});
    sys.update(0.5f);

    RootMotionResult rm = sys.root_motion(h);
    CHECK(rm.has_request);
    CHECK(rm.desired_translation.x == doctest::Approx(1.0f).epsilon(1e-4f));
    CHECK(rm.desired_translation.y == doctest::Approx(-0.2f).epsilon(1e-4f));

    RootMotionAck ack;
    ack.animator = h;
    ack.tick_sequence = rm.tick_sequence;
    ack.achieved_translation = {rm.desired_translation.x, 0.0f, 0.0f};
    ack.achieved_rotation = rm.desired_rotation;
    sys.acknowledge_root_motion(ack);

    const JointTransform root = sys.joint_local_transform(h, 0);
    CHECK(root.translation.x == doctest::Approx(0.0f).epsilon(1e-4f));
    CHECK(root.translation.y == doctest::Approx(-0.2f).epsilon(1e-4f));

    RootMotionResult compensated = sys.root_motion(h);
    CHECK(compensated.rejected_translation.x == doctest::Approx(0.0f).epsilon(1e-4f));
    CHECK(compensated.rejected_translation.y == doctest::Approx(-0.2f).epsilon(1e-4f));
}

TEST_CASE("RequestClamped preserves visual root pose when movement is not consumed") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_crouch_jump_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.set_root_motion_policy(h, RootMotionPolicy::RequestClamped, 0);
    sys.play(h, {clip, LoopMode::Once});
    sys.update(0.5f);

    RootMotionResult rm = sys.root_motion(h);
    CHECK(rm.has_request);

    RootMotionAck ack;
    ack.animator = h;
    ack.tick_sequence = rm.tick_sequence;
    ack.achieved_translation = {};
    ack.achieved_rotation = Quat::identity();
    sys.acknowledge_root_motion(ack);

    const JointTransform root = sys.joint_local_transform(h, 0);
    CHECK(root.translation.x == doctest::Approx(1.0f).epsilon(1e-4f));
    CHECK(root.translation.y == doctest::Approx(-0.2f).epsilon(1e-4f));

    RootMotionResult compensated = sys.root_motion(h);
    CHECK(compensated.rejected_translation.x == doctest::Approx(1.0f).epsilon(1e-4f));
    CHECK(compensated.rejected_translation.y == doctest::Approx(-0.2f).epsilon(1e-4f));
}

TEST_CASE("RequestClamped preserves visual root rotation when rotation is not consumed") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_visual_root_pose_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.set_root_motion_policy(h, RootMotionPolicy::RequestClamped, 0);
    sys.play(h, {clip, LoopMode::Once});
    sys.update(0.5f);

    RootMotionResult rm = sys.root_motion(h);
    CHECK(rm.has_request);

    RootMotionAck ack;
    ack.animator = h;
    ack.tick_sequence = rm.tick_sequence;
    ack.achieved_translation = {};
    ack.achieved_rotation = Quat::identity();
    sys.acknowledge_root_motion(ack);

    const JointTransform root = sys.joint_local_transform(h, 0);
    const Vec3 leaned_up = rotate(root.rotation, {0.0f, 1.0f, 0.0f});
    CHECK(leaned_up.x == doctest::Approx(-0.7071f).epsilon(1e-3f));
    CHECK(leaned_up.y == doctest::Approx(0.7071f).epsilon(1e-3f));

    RootMotionResult compensated = sys.root_motion(h);
    const Vec3 rejected_up = rotate(compensated.rejected_rotation, {0.0f, 1.0f, 0.0f});
    CHECK(rejected_up.x == doctest::Approx(-0.7071f).epsilon(1e-3f));
    CHECK(rejected_up.y == doctest::Approx(0.7071f).epsilon(1e-3f));
}

TEST_CASE("Stale acknowledgement (wrong tick) is ignored") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_moving_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.set_root_motion_policy(h, RootMotionPolicy::RequestClamped, 0);
    sys.play(h, {clip, LoopMode::Loop});
    sys.update(0.5f);

    RootMotionResult rm = sys.root_motion(h);
    CHECK(rm.has_request);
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

TEST_CASE("Duplicate acknowledgement for the same root motion tick is ignored") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle clip = make_moving_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.set_root_motion_policy(h, RootMotionPolicy::RequestClamped, 0);
    sys.play(h, {clip, LoopMode::Loop});
    sys.update(0.5f);

    RootMotionResult rm = sys.root_motion(h);
    CHECK(rm.has_request);

    RootMotionAck ack;
    ack.animator = h;
    ack.tick_sequence = rm.tick_sequence;
    ack.achieved_translation = rm.desired_translation;
    ack.achieved_rotation = rm.desired_rotation;
    sys.acknowledge_root_motion(ack);

    const JointTransform once = sys.joint_local_transform(h, 0);
    CHECK(!sys.root_motion(h).has_request);

    sys.acknowledge_root_motion(ack);

    const JointTransform twice = sys.joint_local_transform(h, 0);
    CHECK(twice.translation.x == doctest::Approx(once.translation.x).epsilon(1e-4f));
    CHECK(twice.translation.y == doctest::Approx(once.translation.y).epsilon(1e-4f));
    CHECK(twice.translation.z == doctest::Approx(once.translation.z).epsilon(1e-4f));
}
