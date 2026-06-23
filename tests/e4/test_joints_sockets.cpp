#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <cmath>
#include <mgl3d/animation.hpp>
#include <mgl3d/asset.hpp>

using namespace mgl3d;

static ModelSkin make_two_joint_skin() {
    ModelSkin skin;
    skin.id.local_id = 1; skin.id.type = SubresourceType::Skin;

    ModelJoint root;
    root.id.local_id        = 2;
    root.id.source_name     = "hip";
    root.parent_joint_index = -1;
    root.inverse_bind       = Mat4::identity();
    skin.joints.push_back(root);

    ModelJoint child;
    child.id.local_id        = 3;
    child.id.source_name     = "knee";
    child.parent_joint_index = 0;
    child.inverse_bind       = make_translation(Vec3{0.0f, -1.0f, 0.0f});
    skin.joints.push_back(child);

    return skin;
}

static AnimClipHandle make_translation_clip(AnimatorSystem& sys, SkeletonHandle skel) {
    AnimSampler s;
    s.interpolation = AnimInterpolation::Linear;
    s.times  = {0.0f, 1.0f};
    s.values = {0,0,0, 0,1,0};   // root moves Y: 0→1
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
// find_joint
// ============================================================

TEST_CASE("find_joint returns true for a named joint") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_two_joint_skin());
    AnimatorHandle h    = sys.create_animator(skel);

    std::uint32_t idx = 999;
    bool found = sys.find_joint(h, "hip", idx);
    CHECK(found);
    CHECK(idx == 0u);
}

TEST_CASE("find_joint returns true for child joint") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_two_joint_skin());
    AnimatorHandle h    = sys.create_animator(skel);

    std::uint32_t idx = 999;
    bool found = sys.find_joint(h, "knee", idx);
    CHECK(found);
    CHECK(idx == 1u);
}

TEST_CASE("find_joint returns false for missing name") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_two_joint_skin());
    AnimatorHandle h    = sys.create_animator(skel);

    std::uint32_t idx = 999;
    bool found = sys.find_joint(h, "nonexistent", idx);
    CHECK(!found);
}

// ============================================================
// joint_local_transform
// ============================================================

TEST_CASE("joint_local_transform reflects sampled value after update") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_two_joint_skin());
    AnimClipHandle clip = make_translation_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.play(h, {clip, LoopMode::Once, 1.0f, 1.0f});  // start at end → Y=1
    sys.update(0.0f);
    JointTransform jt = sys.joint_local_transform(h, 0);
    CHECK(std::abs(jt.translation.y - 1.0f) < 0.02f);
}

TEST_CASE("joint_local_transform for out-of-range index returns default") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_two_joint_skin());
    AnimatorHandle h    = sys.create_animator(skel);

    JointTransform jt = sys.joint_local_transform(h, 999);
    CHECK(jt.translation.x == doctest::Approx(0.0f));
    CHECK(jt.translation.y == doctest::Approx(0.0f));
    CHECK(jt.translation.z == doctest::Approx(0.0f));
}

// ============================================================
// Socket attachments
// ============================================================

TEST_CASE("create_socket returns a valid handle") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_two_joint_skin());
    AnimatorHandle h    = sys.create_animator(skel);

    SocketDesc desc;
    desc.animator     = h;
    desc.joint_index  = 0;
    desc.local_offset = Mat4::identity();
    SocketHandle sh   = sys.create_socket(desc);
    CHECK(sh.is_valid());
    CHECK(sys.socket_valid(sh));
}

TEST_CASE("destroy_socket invalidates the handle") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_two_joint_skin());
    AnimatorHandle h    = sys.create_animator(skel);

    SocketDesc desc;
    desc.animator = h; desc.joint_index = 0;
    SocketHandle sh = sys.create_socket(desc);
    REQUIRE(sys.socket_valid(sh));
    sys.destroy_socket(sh);
    CHECK(!sys.socket_valid(sh));
}

TEST_CASE("socket_world_transform with identity offset equals joint global transform") {
    AnimatorSystem sys;
    SkeletonHandle skel = sys.register_skeleton(make_two_joint_skin());
    AnimClipHandle clip = make_translation_clip(sys, skel);
    AnimatorHandle h    = sys.create_animator(skel);

    sys.play(h, {clip, LoopMode::Once, 1.0f, 1.0f});
    sys.update(0.0f);

    SocketDesc desc;
    desc.animator     = h;
    desc.joint_index  = 0;
    desc.local_offset = Mat4::identity();
    SocketHandle sh   = sys.create_socket(desc);

    Mat4 sw = sys.socket_world_transform(sh);
    JointTransform jw = sys.joint_world_transform(h, 0);
    // Translation column of sw should match joint world translation.
    CHECK(std::abs(sw.columns[3].y - jw.translation.y) < 0.02f);
}

TEST_CASE("socket_world_transform for invalid handle returns identity") {
    AnimatorSystem sys;
    Mat4 m = sys.socket_world_transform(SocketHandle::null());
    CHECK(m == Mat4::identity());
}
