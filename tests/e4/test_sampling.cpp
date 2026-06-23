#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <cmath>
#include <mgl3d/animation.hpp>
#include <mgl3d/asset.hpp>

using namespace mgl3d;

// ============================================================
// Helpers to build a minimal 2-joint skeleton + clip
// ============================================================

static ModelSkin make_single_joint_skin() {
    ModelSkin skin;
    skin.id.local_id = 1;
    skin.id.type     = SubresourceType::Skin;
    ModelJoint j;
    j.id.local_id         = 2;
    j.id.source_name      = "bone";
    j.parent_joint_index  = -1;
    j.inverse_bind        = Mat4::identity();
    skin.joints.push_back(j);
    return skin;
}

// Build a LINEAR translation clip with 3 keyframes: t=0 → (0,0,0), t=0.5 → (0,1,0), t=1 → (0,0,0)
static ModelAnimClip make_translation_clip() {
    AnimSampler s;
    s.interpolation = AnimInterpolation::Linear;
    s.times  = {0.0f, 0.5f, 1.0f};
    s.values = {0.0f,0.0f,0.0f,  0.0f,1.0f,0.0f,  0.0f,0.0f,0.0f};

    AnimChannel ch;
    ch.joint_index   = 0;
    ch.target        = AnimChannelTarget::Translation;
    ch.sampler_index = 0;

    ModelAnimClip clip;
    clip.id.local_id    = 3;
    clip.id.type        = SubresourceType::AnimationClip;
    clip.id.source_name = "translate";
    clip.duration       = 1.0f;
    clip.skin_index     = 0;
    clip.samplers.push_back(s);
    clip.channels.push_back(ch);
    return clip;
}

// Build a STEP rotation clip: t=0 → identity, t=0.5 → 90-deg Y
static ModelAnimClip make_step_rotation_clip() {
    const float s45 = 0.7071068f;  // sin/cos 45-deg
    AnimSampler s;
    s.interpolation = AnimInterpolation::Step;
    s.times  = {0.0f, 0.5f};
    s.values = {0,0,0,1,  0,s45,0,s45};

    AnimChannel ch;
    ch.joint_index   = 0;
    ch.target        = AnimChannelTarget::Rotation;
    ch.sampler_index = 0;

    ModelAnimClip clip;
    clip.id.local_id    = 4;
    clip.id.type        = SubresourceType::AnimationClip;
    clip.id.source_name = "step_rot";
    clip.duration       = 1.0f;
    clip.skin_index     = 0;
    clip.samplers.push_back(s);
    clip.channels.push_back(ch);
    return clip;
}

// ============================================================
// LINEAR translation sampling
// ============================================================

TEST_CASE("LINEAR translation: before first key returns first value") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_single_joint_skin());
    ModelAnimClip raw   = make_translation_clip();
    AnimClipHandle clip = sys.register_anim_clip(raw, skel);

    AnimatorHandle h = sys.create_animator(skel);
    sys.play(h, {clip, LoopMode::Once, 1.0f, 0.0f});

    sys.update(0.0f);
    JointTransform jt = sys.joint_local_transform(h, 0);
    CHECK(std::abs(jt.translation.y) < 1e-4f);
}

TEST_CASE("LINEAR translation: at midpoint returns interpolated value") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_single_joint_skin());
    ModelAnimClip raw   = make_translation_clip();
    AnimClipHandle clip = sys.register_anim_clip(raw, skel);

    AnimatorHandle h = sys.create_animator(skel);
    sys.play(h, {clip, LoopMode::Once, 1.0f, 0.0f});

    // Advance to exactly 0.25 sec (halfway between keys 0 and 0.5)
    sys.update(0.25f);
    JointTransform jt = sys.joint_local_transform(h, 0);
    // Expected: lerp(0, 1, 0.5) = 0.5 in Y
    CHECK(std::abs(jt.translation.y - 0.5f) < 0.02f);
}

TEST_CASE("LINEAR translation: at key boundary returns exact value") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_single_joint_skin());
    ModelAnimClip raw   = make_translation_clip();
    AnimClipHandle clip = sys.register_anim_clip(raw, skel);

    AnimatorHandle h = sys.create_animator(skel);
    sys.play(h, {clip, LoopMode::Once, 1.0f, 0.5f});  // start at 0.5

    sys.update(0.0f);
    JointTransform jt = sys.joint_local_transform(h, 0);
    CHECK(std::abs(jt.translation.y - 1.0f) < 1e-4f);
}

// ============================================================
// STEP rotation sampling
// ============================================================

TEST_CASE("STEP rotation: holds previous key until next key") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_single_joint_skin());
    ModelAnimClip raw   = make_step_rotation_clip();
    AnimClipHandle clip = sys.register_anim_clip(raw, skel);

    AnimatorHandle h = sys.create_animator(skel);
    sys.play(h, {clip, LoopMode::Once, 1.0f, 0.0f});

    // At t=0.3 (between key 0 and key 0.5) the rotation should still be identity
    sys.update(0.3f);
    JointTransform jt = sys.joint_local_transform(h, 0);
    CHECK(std::abs(jt.rotation.w - 1.0f) < 1e-4f);  // identity quaternion
}

TEST_CASE("STEP rotation: at second key returns second value") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_single_joint_skin());
    ModelAnimClip raw   = make_step_rotation_clip();
    AnimClipHandle clip = sys.register_anim_clip(raw, skel);

    AnimatorHandle h = sys.create_animator(skel);
    sys.play(h, {clip, LoopMode::Once, 1.0f, 0.5f});  // start exactly at key 1

    sys.update(0.0f);
    JointTransform jt = sys.joint_local_transform(h, 0);
    // w = cos(45°) ≈ 0.707
    CHECK(std::abs(jt.rotation.w - 0.7071068f) < 0.01f);
}

// ============================================================
// Loop mode
// ============================================================

TEST_CASE("LoopMode::Loop wraps time and increments loop_count") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_single_joint_skin());
    ModelAnimClip raw   = make_translation_clip();  // duration = 1.0
    AnimClipHandle clip = sys.register_anim_clip(raw, skel);

    AnimatorHandle h = sys.create_animator(skel);
    sys.play(h, {clip, LoopMode::Loop, 1.0f, 0.0f});

    sys.update(1.1f);  // advance past the end
    AnimatorPhase p = sys.phase(h);
    CHECK(p.loop_count >= 1u);
    CHECK(p.time < 1.0f);  // wrapped
    CHECK(sys.state(h) == AnimatorState::Playing);
}

TEST_CASE("LoopMode::Once stops at clip end") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_single_joint_skin());
    ModelAnimClip raw   = make_translation_clip();
    AnimClipHandle clip = sys.register_anim_clip(raw, skel);

    AnimatorHandle h = sys.create_animator(skel);
    sys.play(h, {clip, LoopMode::Once, 1.0f, 0.0f});

    sys.update(2.0f);  // well past the end
    CHECK(sys.state(h) == AnimatorState::Idle);
}

// ============================================================
// Palette is non-empty after update
// ============================================================

TEST_CASE("joint_palette is non-null after play + update") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_single_joint_skin());
    ModelAnimClip raw   = make_translation_clip();
    AnimClipHandle clip = sys.register_anim_clip(raw, skel);

    AnimatorHandle h = sys.create_animator(skel);
    sys.play(h, {clip, LoopMode::Loop, 1.0f, 0.0f});
    sys.update(0.1f);

    const JointPaletteEntry* pal = sys.joint_palette(h);
    REQUIRE(pal != nullptr);
    CHECK(sys.joint_palette_count(h) == 1u);
}
