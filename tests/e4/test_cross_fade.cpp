#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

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

static AnimClipHandle make_clip(AnimatorSystem& sys, SkeletonHandle skel, float dur = 1.0f) {
    AnimSampler s;
    s.interpolation = AnimInterpolation::Linear;
    s.times = {0.0f, dur};
    s.values = {0,0,0, 1,0,0};
    AnimChannel ch;
    ch.joint_index = 0; ch.target = AnimChannelTarget::Translation; ch.sampler_index = 0;
    ModelAnimClip clip;
    clip.id.local_id = 10; clip.id.type = SubresourceType::AnimationClip;
    clip.duration = dur; clip.skin_index = 0;
    clip.samplers.push_back(s);
    clip.channels.push_back(ch);
    return sys.register_anim_clip(clip, skel);
}

static AnimClipHandle make_constant_clip(AnimatorSystem& sys,
                                         SkeletonHandle skel,
                                         float x,
                                         float dur = 1.0f) {
    AnimSampler s;
    s.interpolation = AnimInterpolation::Linear;
    s.times = {0.0f, dur};
    s.values = {x,0,0, x,0,0};
    AnimChannel ch;
    ch.joint_index = 0; ch.target = AnimChannelTarget::Translation; ch.sampler_index = 0;
    ModelAnimClip clip;
    clip.id.local_id = 11; clip.id.type = SubresourceType::AnimationClip;
    clip.duration = dur; clip.skin_index = 0;
    clip.samplers.push_back(s);
    clip.channels.push_back(ch);
    return sys.register_anim_clip(clip, skel);
}

// ============================================================
// Cross-fade
// ============================================================

TEST_CASE("cross_fade enters CrossFading state") {
    AnimatorSystem sys;
    SkeletonHandle skel  = sys.register_skeleton(make_skin());
    AnimClipHandle clip1 = make_clip(sys, skel);
    AnimClipHandle clip2 = make_clip(sys, skel);

    AnimatorHandle h = sys.create_animator(skel);
    sys.play(h, {clip1, LoopMode::Loop});

    CrossFadeRequest req;
    req.target_clip   = clip2;
    req.fade_duration = 0.2f;
    sys.cross_fade(h, req);

    CHECK(sys.state(h) == AnimatorState::CrossFading);
    CHECK(sys.current_clip(h) == clip2);
}

TEST_CASE("cross_fade resolves to Playing after fade completes") {
    AnimatorSystem sys;
    SkeletonHandle skel  = sys.register_skeleton(make_skin());
    AnimClipHandle clip1 = make_clip(sys, skel);
    AnimClipHandle clip2 = make_clip(sys, skel);

    AnimatorHandle h = sys.create_animator(skel);
    sys.play(h, {clip1, LoopMode::Loop});

    CrossFadeRequest req;
    req.target_clip   = clip2;
    req.fade_duration = 0.2f;
    sys.cross_fade(h, req);

    // Advance past the fade duration
    sys.update(0.3f);

    CHECK(sys.state(h) == AnimatorState::Playing);
    CHECK(sys.current_clip(h) == clip2);
}

TEST_CASE("cross_fade to invalid clip is ignored") {
    AnimatorSystem sys;
    SkeletonHandle skel  = sys.register_skeleton(make_skin());
    AnimClipHandle clip1 = make_clip(sys, skel);

    AnimatorHandle h = sys.create_animator(skel);
    sys.play(h, {clip1, LoopMode::Loop});

    CrossFadeRequest req;
    req.target_clip   = {};       // null handle
    req.fade_duration = 0.2f;
    sys.cross_fade(h, req);      // should be no-op

    CHECK(sys.state(h) == AnimatorState::Playing);
    CHECK(sys.current_clip(h) == clip1);
}

TEST_CASE("cross_fade from completed once clip holds final source pose") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_skin());
    AnimClipHandle once_clip = make_clip(sys, skel);
    AnimClipHandle idle_clip = make_constant_clip(sys, skel, 0.0f);

    AnimatorHandle h = sys.create_animator(skel);
    sys.play(h, {once_clip, LoopMode::Once, 1.0f, 1.0f});

    CrossFadeRequest req;
    req.target_clip = idle_clip;
    req.fade_duration = 1.0f;
    req.loop_mode = LoopMode::Loop;
    req.speed = 1.0f;
    sys.cross_fade(h, req);
    sys.update(0.1f);

    const JointTransform root = sys.joint_local_transform(h, 0);
    CHECK(root.translation.x == doctest::Approx(0.9f).epsilon(1e-4f));
}
