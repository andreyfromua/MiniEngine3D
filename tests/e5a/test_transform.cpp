#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <cmath>
#include <mgl3d/scene.hpp>

using namespace mgl3d;

TEST_CASE("Default local transform is identity TRS") {
    SceneSystem scene;
    EntityHandle e = scene.create_entity();
    LocalTransform lt = scene.local_transform(e);
    CHECK(lt.translation.x == doctest::Approx(0.0f));
    CHECK(lt.translation.y == doctest::Approx(0.0f));
    CHECK(lt.translation.z == doctest::Approx(0.0f));
    CHECK(lt.scale.x == doctest::Approx(1.0f));
    CHECK(lt.scale.y == doctest::Approx(1.0f));
    CHECK(lt.scale.z == doctest::Approx(1.0f));
}

TEST_CASE("set_local_transform stores and returns the value") {
    SceneSystem scene;
    EntityHandle e = scene.create_entity();
    LocalTransform lt;
    lt.translation = {1.0f, 2.0f, 3.0f};
    lt.scale       = {2.0f, 2.0f, 2.0f};
    scene.set_local_transform(e, lt);
    LocalTransform got = scene.local_transform(e);
    CHECK(got.translation.x == doctest::Approx(1.0f));
    CHECK(got.translation.y == doctest::Approx(2.0f));
    CHECK(got.translation.z == doctest::Approx(3.0f));
}

TEST_CASE("World transform of root entity equals local after propagate") {
    SceneSystem scene;
    EntityHandle e = scene.create_entity();
    LocalTransform lt;
    lt.translation = {5.0f, 0.0f, 0.0f};
    scene.set_local_transform(e, lt);
    scene.propagate_transforms();
    Mat4 w = scene.world_transform(e);
    CHECK(w.columns[3].x == doctest::Approx(5.0f));
    CHECK(w.columns[3].y == doctest::Approx(0.0f));
}

TEST_CASE("World transform of child combines parent and local translations") {
    SceneSystem scene;
    EntityHandle parent = scene.create_entity();
    EntityHandle child  = scene.create_entity();
    scene.set_parent(child, parent, ReparentPolicy::KeepLocalTransform);

    LocalTransform pt; pt.translation = {1.0f, 0.0f, 0.0f};
    LocalTransform ct; ct.translation = {0.0f, 2.0f, 0.0f};
    scene.set_local_transform(parent, pt);
    scene.set_local_transform(child,  ct);
    scene.propagate_transforms();

    Mat4 w = scene.world_transform(child);
    CHECK(w.columns[3].x == doctest::Approx(1.0f));
    CHECK(w.columns[3].y == doctest::Approx(2.0f));
}

TEST_CASE("prev_world_transform captures world before last propagate") {
    SceneSystem scene;
    EntityHandle e = scene.create_entity();

    LocalTransform lt; lt.translation = {1.0f, 0.0f, 0.0f};
    scene.set_local_transform(e, lt);
    scene.propagate_transforms();  // world = (1,0,0)

    lt.translation = {5.0f, 0.0f, 0.0f};
    scene.set_local_transform(e, lt);
    scene.propagate_transforms();  // prev = (1,0,0), world = (5,0,0)

    Mat4 prev = scene.prev_world_transform(e);
    Mat4 cur  = scene.world_transform(e);
    CHECK(prev.columns[3].x == doctest::Approx(1.0f));
    CHECK(cur.columns[3].x  == doctest::Approx(5.0f));
}

TEST_CASE("Three-level hierarchy propagates correctly") {
    SceneSystem scene;
    EntityHandle a = scene.create_entity();
    EntityHandle b = scene.create_entity();
    EntityHandle c = scene.create_entity();
    scene.set_parent(b, a, ReparentPolicy::KeepLocalTransform);
    scene.set_parent(c, b, ReparentPolicy::KeepLocalTransform);

    LocalTransform t; t.translation = {1.0f, 0.0f, 0.0f};
    scene.set_local_transform(a, t);
    scene.set_local_transform(b, t);
    scene.set_local_transform(c, t);
    scene.propagate_transforms();

    Mat4 wc = scene.world_transform(c);
    CHECK(wc.columns[3].x == doctest::Approx(3.0f).epsilon(0.01f));
}

TEST_CASE("world_transform for invalid handle returns identity") {
    SceneSystem scene;
    Mat4 w = scene.world_transform(EntityHandle::null());
    CHECK(w == Mat4::identity());
}
