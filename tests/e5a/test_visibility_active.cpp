#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/scene.hpp>

using namespace mgl3d;

TEST_CASE("Entity is visible by default") {
    SceneSystem scene;
    EntityHandle e = scene.create_entity();
    CHECK(scene.visible(e));
    CHECK(scene.visible_in_hierarchy(e));
}

TEST_CASE("set_visible false hides entity") {
    SceneSystem scene;
    EntityHandle e = scene.create_entity();
    scene.set_visible(e, false);
    CHECK(!scene.visible(e));
    CHECK(!scene.visible_in_hierarchy(e));
}

TEST_CASE("visible_in_hierarchy: hidden parent hides child") {
    SceneSystem scene;
    EntityHandle parent = scene.create_entity();
    EntityHandle child  = scene.create_entity();
    scene.set_parent(child, parent, ReparentPolicy::KeepLocalTransform);
    scene.set_visible(parent, false);
    CHECK(scene.visible(child));               // self still visible
    CHECK(!scene.visible_in_hierarchy(child)); // hidden by parent
}

TEST_CASE("visible_in_hierarchy: child hidden, parent visible") {
    SceneSystem scene;
    EntityHandle parent = scene.create_entity();
    EntityHandle child  = scene.create_entity();
    scene.set_parent(child, parent, ReparentPolicy::KeepLocalTransform);
    scene.set_visible(child, false);
    CHECK(scene.visible(parent));
    CHECK(!scene.visible_in_hierarchy(child));
}

TEST_CASE("visible_in_hierarchy for invalid handle returns true (no-op)") {
    SceneSystem scene;
    // A null handle traversal should not crash and should return true
    // (by convention: no entity in the chain is hidden).
    CHECK(scene.visible_in_hierarchy(EntityHandle::null()));
}

// ---- active / update group ---------------------------------

TEST_CASE("Entity group is Running by default") {
    SceneSystem scene;
    EntityHandle e = scene.create_entity();
    CHECK(scene.entity_group(e) == EntityGroup::Running);
}

TEST_CASE("active_in_hierarchy true when all groups are non-None") {
    SceneSystem scene;
    EntityHandle parent = scene.create_entity();
    EntityHandle child  = scene.create_entity();
    scene.set_parent(child, parent, ReparentPolicy::KeepLocalTransform);
    CHECK(scene.active_in_hierarchy(child));
}

TEST_CASE("set_entity_group None makes entity inactive") {
    SceneSystem scene;
    EntityHandle e = scene.create_entity();
    scene.set_entity_group(e, EntityGroup::None);
    CHECK(!scene.active_in_hierarchy(e));
}

TEST_CASE("active_in_hierarchy: parent group None propagates to child") {
    SceneSystem scene;
    EntityHandle parent = scene.create_entity();
    EntityHandle child  = scene.create_entity();
    scene.set_parent(child, parent, ReparentPolicy::KeepLocalTransform);
    scene.set_entity_group(parent, EntityGroup::None);
    CHECK(scene.entity_group(child) == EntityGroup::Running);  // self unchanged
    CHECK(!scene.active_in_hierarchy(child));                  // inactive via parent
}

TEST_CASE("set_entity_group Paused still active in hierarchy") {
    SceneSystem scene;
    EntityHandle e = scene.create_entity();
    scene.set_entity_group(e, EntityGroup::Paused);
    CHECK(scene.active_in_hierarchy(e));  // Paused != None
}

TEST_CASE("entity_group for invalid handle returns None") {
    SceneSystem scene;
    CHECK(scene.entity_group(EntityHandle::null()) == EntityGroup::None);
}
