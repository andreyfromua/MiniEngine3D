#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/scene.hpp>

using namespace mgl3d;

TEST_CASE("create_entity returns a valid handle") {
    SceneSystem scene;
    EntityHandle h = scene.create_entity();
    CHECK(h.is_valid());
    CHECK(scene.entity_valid(h));
}

TEST_CASE("Two created entities have different handles") {
    SceneSystem scene;
    EntityHandle a = scene.create_entity();
    EntityHandle b = scene.create_entity();
    CHECK(a.index != b.index);
}

TEST_CASE("entity_count increments on create") {
    SceneSystem scene;
    CHECK(scene.entity_count() == 0u);
    (void)scene.create_entity();
    CHECK(scene.entity_count() == 1u);
    (void)scene.create_entity();
    CHECK(scene.entity_count() == 2u);
}

TEST_CASE("destroy_entity invalidates the handle") {
    SceneSystem scene;
    EntityHandle h = scene.create_entity();
    scene.destroy_entity(h);
    CHECK(!scene.entity_valid(h));
}

TEST_CASE("entity_count decrements on destroy") {
    SceneSystem scene;
    EntityHandle h = scene.create_entity();
    (void)scene.create_entity();
    CHECK(scene.entity_count() == 2u);
    scene.destroy_entity(h);
    CHECK(scene.entity_count() == 1u);
}

TEST_CASE("destroy_entity with invalid handle is a no-op") {
    SceneSystem scene;
    scene.destroy_entity(EntityHandle::null());  // must not crash
}

TEST_CASE("Slot is reused after destroy") {
    SceneSystem scene;
    EntityHandle a = scene.create_entity();
    const auto idx = a.index;
    scene.destroy_entity(a);
    EntityHandle b = scene.create_entity();
    CHECK(b.index == idx);
    CHECK(b.generation != a.generation);
    CHECK(scene.entity_valid(b));
    CHECK(!scene.entity_valid(a));  // stale handle must be invalid
}

TEST_CASE("entity_valid returns false for null handle") {
    SceneSystem scene;
    CHECK(!scene.entity_valid(EntityHandle::null()));
}
