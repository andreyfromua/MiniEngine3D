#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/collision.hpp>

using namespace mgl3d;

TEST_CASE("add_collider returns valid handle") {
    CollisionSystem2D cs;
    ColliderDesc desc;
    ColliderHandle h = cs.add_collider(desc);
    CHECK(cs.collider_valid(h));
    (void)h;
}

TEST_CASE("remove_collider invalidates handle") {
    CollisionSystem2D cs;
    ColliderDesc desc;
    ColliderHandle h = cs.add_collider(desc);
    CHECK(cs.collider_valid(h));
    cs.remove_collider(h);
    CHECK(!cs.collider_valid(h));
}

TEST_CASE("set and get position") {
    CollisionSystem2D cs;
    ColliderDesc desc;
    ColliderHandle h = cs.add_collider(desc);
    cs.set_collider_position(h, {3.0f, 5.0f});
    Vec2 pos = cs.collider_position(h);
    CHECK(pos.x > 2.9f);
    CHECK(pos.x < 3.1f);
    CHECK(pos.y > 4.9f);
    CHECK(pos.y < 5.1f);
    (void)h;
}

TEST_CASE("disabled colliders not found in queries") {
    CollisionSystem2D cs;
    ColliderDesc desc;
    desc.world_position = {0.0f, 0.0f};
    ColliderHandle h = cs.add_collider(desc);
    cs.set_collider_enabled(h, false);

    AabbShape2D query;
    query.min = {-1.0f, -1.0f};
    query.max = {1.0f, 1.0f};
    QueryFilter2D filter;
    OverlapResult2D r = cs.overlap_aabb(query, {0.0f, 0.0f}, filter);
    CHECK(r.count == 0u);
    (void)h;
}

TEST_CASE("two colliders have different handles") {
    CollisionSystem2D cs;
    ColliderDesc desc;
    ColliderHandle h1 = cs.add_collider(desc);
    ColliderHandle h2 = cs.add_collider(desc);
    CHECK(cs.collider_valid(h1));
    CHECK(cs.collider_valid(h2));
    CHECK(h1 != h2);
    (void)h1;
    (void)h2;
}

TEST_CASE("invalid handle operations are safe") {
    CollisionSystem2D cs;
    ColliderHandle null_h{};
    CHECK(!cs.collider_valid(null_h));
    cs.remove_collider(null_h);      // should not crash
    cs.set_collider_position(null_h, {0.0f, 0.0f}); // should not crash
    Vec2 pos = cs.collider_position(null_h);
    CHECK(pos.x < 1e-6f);
    CHECK(pos.y < 1e-6f);
}
