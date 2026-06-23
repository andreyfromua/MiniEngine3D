#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <cmath>
#include <mgl3d/animation.hpp>
#include <mgl3d/asset.hpp>

using namespace mgl3d;

static ModelSkin make_skin() {
    ModelSkin s;
    s.id.local_id = 1; s.id.type = SubresourceType::Skin;
    ModelJoint j;
    j.id.local_id = 2; j.parent_joint_index = -1; j.inverse_bind = Mat4::identity();
    s.joints.push_back(j);
    return s;
}

static AnimClipHandle make_constant_y_clip(AnimatorSystem& sys,
                                             SkeletonHandle skel,
                                             float y_value) {
    AnimSampler s;
    s.interpolation = AnimInterpolation::Linear;
    s.times  = {0.0f, 1.0f};
    s.values = {0, y_value, 0, 0, y_value, 0};  // constant Y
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
// Locomotion blend
// ============================================================

TEST_CASE("At speed 0 uses idle clip (Y = 0)") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    // idle → Y=0, walk → Y=1, run → Y=2
    AnimClipHandle idle = make_constant_y_clip(sys, skel, 0.0f);
    AnimClipHandle walk = make_constant_y_clip(sys, skel, 1.0f);
    AnimClipHandle run  = make_constant_y_clip(sys, skel, 2.0f);

    AnimatorHandle h = sys.create_animator(skel);
    LocomotionBlend lb;
    lb.idle_clip   = idle;
    lb.walk_clip   = walk;
    lb.run_clip    = run;
    lb.walk_speed  = 2.0f;
    lb.run_speed   = 6.0f;
    sys.set_locomotion_blend(h, lb);
    sys.set_locomotion_speed(h, 0.0f);
    sys.play(h, {idle, LoopMode::Loop});

    sys.update(0.3f);
    JointTransform jt = sys.joint_local_transform(h, 0);
    // At speed 0: blend between idle(0) and idle(0) → Y ≈ 0
    CHECK(std::abs(jt.translation.y) < 0.1f);
}

TEST_CASE("At walk speed blends between idle and walk") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle idle = make_constant_y_clip(sys, skel, 0.0f);
    AnimClipHandle walk = make_constant_y_clip(sys, skel, 1.0f);
    AnimClipHandle run  = make_constant_y_clip(sys, skel, 2.0f);

    AnimatorHandle h = sys.create_animator(skel);
    LocomotionBlend lb;
    lb.idle_clip  = idle; lb.walk_clip = walk; lb.run_clip = run;
    lb.walk_speed = 2.0f; lb.run_speed = 6.0f;
    sys.set_locomotion_blend(h, lb);
    sys.set_locomotion_speed(h, 1.0f);  // half of walk_speed → alpha=0.5
    sys.play(h, {idle, LoopMode::Loop});

    sys.update(0.3f);
    JointTransform jt = sys.joint_local_transform(h, 0);
    // lerp(0, 1, 0.5) = 0.5
    CHECK(std::abs(jt.translation.y - 0.5f) < 0.1f);
}

TEST_CASE("At full run speed uses run clip (Y ≈ 2)") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle idle = make_constant_y_clip(sys, skel, 0.0f);
    AnimClipHandle walk = make_constant_y_clip(sys, skel, 1.0f);
    AnimClipHandle run  = make_constant_y_clip(sys, skel, 2.0f);

    AnimatorHandle h = sys.create_animator(skel);
    LocomotionBlend lb;
    lb.idle_clip  = idle; lb.walk_clip = walk; lb.run_clip = run;
    lb.walk_speed = 2.0f; lb.run_speed = 6.0f;
    sys.set_locomotion_blend(h, lb);
    sys.set_locomotion_speed(h, 6.0f);  // at run speed → alpha→run
    sys.play(h, {idle, LoopMode::Loop});

    sys.update(0.3f);
    JointTransform jt = sys.joint_local_transform(h, 0);
    CHECK(std::abs(jt.translation.y - 2.0f) < 0.1f);
}
