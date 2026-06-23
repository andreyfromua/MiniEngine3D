#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/scene.hpp>

using namespace mgl3d;

TEST_CASE("New entity has no parent") {
    SceneSystem scene;
    EntityHandle e = scene.create_entity();
    CHECK(!scene.parent(e).is_valid());
}

TEST_CASE("set_parent links child to parent") {
    SceneSystem scene;
    EntityHandle parent = scene.create_entity();
    EntityHandle child  = scene.create_entity();
    scene.set_parent(child, parent);
    CHECK(scene.parent(child).index == parent.index);
    CHECK(scene.child_count(parent) == 1u);
    CHECK(scene.child_at(parent, 0).index == child.index);
}

TEST_CASE("detach_from_parent removes parent link") {
    SceneSystem scene;
    EntityHandle parent = scene.create_entity();
    EntityHandle child  = scene.create_entity();
    scene.set_parent(child, parent);
    scene.detach_from_parent(child);
    CHECK(!scene.parent(child).is_valid());
    CHECK(scene.child_count(parent) == 0u);
}

TEST_CASE("Multiple children tracked in order") {
    SceneSystem scene;
    EntityHandle p  = scene.create_entity();
    EntityHandle c1 = scene.create_entity();
    EntityHandle c2 = scene.create_entity();
    EntityHandle c3 = scene.create_entity();
    scene.set_parent(c1, p);
    scene.set_parent(c2, p);
    scene.set_parent(c3, p);
    CHECK(scene.child_count(p) == 3u);
}

TEST_CASE("Reparenting moves child from old to new parent") {
    SceneSystem scene;
    EntityHandle p1 = scene.create_entity();
    EntityHandle p2 = scene.create_entity();
    EntityHandle c  = scene.create_entity();
    scene.set_parent(c, p1);
    scene.set_parent(c, p2);
    CHECK(scene.child_count(p1) == 0u);
    CHECK(scene.child_count(p2) == 1u);
    CHECK(scene.parent(c).index == p2.index);
}

TEST_CASE("Cycle prevention: cannot set child as parent of itself") {
    SceneSystem scene;
    EntityHandle e = scene.create_entity();
    scene.set_parent(e, e);  // must be silently ignored
    CHECK(!scene.parent(e).is_valid());
}

TEST_CASE("Cycle prevention: cannot create A→B→A cycle") {
    SceneSystem scene;
    EntityHandle a = scene.create_entity();
    EntityHandle b = scene.create_entity();
    scene.set_parent(b, a);   // a is parent of b
    scene.set_parent(a, b);   // would create cycle — must be ignored
    // a should still have no parent
    CHECK(!scene.parent(a).is_valid());
    // b should still have a as parent
    CHECK(scene.parent(b).index == a.index);
}

TEST_CASE("DestroyChildren destroys all descendants") {
    SceneSystem scene;
    EntityHandle root  = scene.create_entity();
    EntityHandle child = scene.create_entity();
    EntityHandle grand = scene.create_entity();
    scene.set_parent(child, root);
    scene.set_parent(grand, child);

    scene.destroy_entity(root, DestroyPolicy::DestroyChildren);
    CHECK(!scene.entity_valid(root));
    CHECK(!scene.entity_valid(child));
    CHECK(!scene.entity_valid(grand));
}

TEST_CASE("ReparentToParent moves children up on destroy") {
    SceneSystem scene;
    EntityHandle gp    = scene.create_entity();
    EntityHandle mid   = scene.create_entity();
    EntityHandle child = scene.create_entity();
    scene.set_parent(mid,   gp);
    scene.set_parent(child, mid);

    scene.destroy_entity(mid, DestroyPolicy::ReparentToParent);
    CHECK(!scene.entity_valid(mid));
    CHECK(scene.entity_valid(child));
    CHECK(scene.parent(child).index == gp.index);
    CHECK(scene.child_count(gp) == 1u);
}

TEST_CASE("ReparentToRoot detaches children on destroy") {
    SceneSystem scene;
    EntityHandle p     = scene.create_entity();
    EntityHandle child = scene.create_entity();
    scene.set_parent(child, p);

    scene.destroy_entity(p, DestroyPolicy::ReparentToRoot);
    CHECK(!scene.entity_valid(p));
    CHECK(scene.entity_valid(child));
    CHECK(!scene.parent(child).is_valid());
}

TEST_CASE("child_at out of range returns null handle") {
    SceneSystem scene;
    EntityHandle p = scene.create_entity();
    CHECK(!scene.child_at(p, 0).is_valid());
    CHECK(!scene.child_at(p, 99).is_valid());
}
