#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/animation.hpp>
#include <mgl3d/asset.hpp>

using namespace mgl3d;

static ModelSkin make_two_joint_skin() {
    ModelSkin skin;
    skin.id.local_id    = 1;
    skin.id.type        = SubresourceType::Skin;
    skin.id.source_name = "TestSkin";

    // Root joint
    ModelJoint root;
    root.id.local_id          = 2;
    root.id.source_name       = "root";
    root.parent_joint_index   = -1;
    root.inverse_bind         = Mat4::identity();
    skin.joints.push_back(root);

    // Child joint
    ModelJoint child;
    child.id.local_id         = 3;
    child.id.source_name      = "child";
    child.parent_joint_index  = 0;
    // Inverse bind shifts by -1 in Y (child is at Y=1 in bind pose)
    child.inverse_bind        = make_translation(Vec3{0.0f, -1.0f, 0.0f});
    skin.joints.push_back(child);

    return skin;
}

// ============================================================
// SkeletonHandle / register_skeleton
// ============================================================

TEST_CASE("register_skeleton returns a valid handle") {
    AnimatorSystem sys;
    ModelSkin skin = make_two_joint_skin();
    SkeletonHandle h = sys.register_skeleton(skin);
    CHECK(h.is_valid());
}

TEST_CASE("Two register_skeleton calls return different handles") {
    AnimatorSystem sys;
    ModelSkin skin = make_two_joint_skin();
    SkeletonHandle h1 = sys.register_skeleton(skin);
    SkeletonHandle h2 = sys.register_skeleton(skin);
    CHECK(h1 != h2);
}

TEST_CASE("skeleton_joint_count returns correct value") {
    AnimatorSystem sys;
    ModelSkin skin = make_two_joint_skin();
    SkeletonHandle h = sys.register_skeleton(skin);
    CHECK(sys.skeleton_joint_count(h) == 2u);
}

TEST_CASE("skeleton_joint_count returns 0 for invalid handle") {
    AnimatorSystem sys;
    CHECK(sys.skeleton_joint_count(SkeletonHandle::null()) == 0u);
}

// ============================================================
// max_joint_palette_size
// ============================================================

TEST_CASE("max_joint_palette_size meets spec baseline of 128") {
    AnimatorSystem sys;
    CHECK(sys.max_joint_palette_size() >= 128u);
}

// ============================================================
// Animator creation
// ============================================================

TEST_CASE("create_animator returns a valid handle") {
    AnimatorSystem sys;
    ModelSkin skin = make_two_joint_skin();
    SkeletonHandle skel = sys.register_skeleton(skin);
    AnimatorHandle h = sys.create_animator(skel);
    CHECK(h.is_valid());
    CHECK(sys.animator_valid(h));
}

TEST_CASE("Two animators have different handles") {
    AnimatorSystem sys;
    ModelSkin skin = make_two_joint_skin();
    SkeletonHandle skel = sys.register_skeleton(skin);
    AnimatorHandle h1 = sys.create_animator(skel);
    AnimatorHandle h2 = sys.create_animator(skel);
    CHECK(h1 != h2);
}

TEST_CASE("animator_valid returns false after destroy") {
    AnimatorSystem sys;
    ModelSkin skin = make_two_joint_skin();
    SkeletonHandle skel = sys.register_skeleton(skin);
    AnimatorHandle h = sys.create_animator(skel);
    REQUIRE(sys.animator_valid(h));
    sys.destroy_animator(h);
    CHECK(!sys.animator_valid(h));
}

TEST_CASE("joint_count matches skeleton") {
    AnimatorSystem sys;
    ModelSkin skin = make_two_joint_skin();
    SkeletonHandle skel = sys.register_skeleton(skin);
    AnimatorHandle h    = sys.create_animator(skel);
    CHECK(sys.joint_count(h) == 2u);
}

// ============================================================
// JointPaletteEntry size
// ============================================================

TEST_CASE("JointPaletteEntry is exactly 48 bytes") {
    static_assert(sizeof(JointPaletteEntry) == 48);
    CHECK(sizeof(JointPaletteEntry) == 48u);
}
