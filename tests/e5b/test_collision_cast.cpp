#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/collision.hpp>

using namespace mgl3d;

TEST_CASE("cast_ray hits AABB") {
    CollisionSystem2D cs;

    // Collider at x=5..6, y=-0.5..0.5
    ColliderDesc desc;
    desc.shape.type = ShapeType2D::Aabb;
    desc.shape.aabb.min = {-0.5f, -0.5f};
    desc.shape.aabb.max = {0.5f, 0.5f};
    desc.world_position = {5.5f, 0.0f};  // center at (5.5, 0), AABB covers (5..6, -0.5..0.5)
    ColliderHandle h = cs.add_collider(desc);

    QueryFilter2D filter;
    CastResult2D r = cs.cast_ray({0.0f, 0.0f}, {1.0f, 0.0f}, 10.0f, filter);
    CHECK(r.hit);
    CHECK(r.t > 4.9f);
    CHECK(r.t < 6.0f);
    (void)h;
}

TEST_CASE("cast_ray miss (parallel direction misses)") {
    CollisionSystem2D cs;

    ColliderDesc desc;
    desc.shape.type = ShapeType2D::Aabb;
    desc.shape.aabb.min = {-0.5f, -0.5f};
    desc.shape.aabb.max = {0.5f, 0.5f};
    desc.world_position = {5.0f, 5.0f};  // far above the ray
    ColliderHandle h = cs.add_collider(desc);

    QueryFilter2D filter;
    // Ray shoots right along y=0, misses the collider at y=5
    CastResult2D r = cs.cast_ray({0.0f, 0.0f}, {1.0f, 0.0f}, 10.0f, filter);
    CHECK(!r.hit);
    (void)h;
}

TEST_CASE("cast_ray with no colliders returns no hit") {
    CollisionSystem2D cs;
    QueryFilter2D filter;
    CastResult2D r = cs.cast_ray({0.0f, 0.0f}, {1.0f, 0.0f}, 10.0f, filter);
    CHECK(!r.hit);
}

TEST_CASE("cast_aabb hits a wall") {
    CollisionSystem2D cs;

    // Wall collider at x=2..3
    ColliderDesc desc;
    desc.shape.type = ShapeType2D::Aabb;
    desc.shape.aabb.min = {-0.5f, -2.0f};
    desc.shape.aabb.max = {0.5f, 2.0f};
    desc.world_position = {2.5f, 0.0f};
    ColliderHandle wall = cs.add_collider(desc);

    // Body AABB: 0.5 wide
    AabbShape2D body_shape;
    body_shape.min = {-0.25f, -0.25f};
    body_shape.max = {0.25f, 0.25f};

    QueryFilter2D filter;
    // Try to move right by 5 units from (0,0)
    CastResult2D r = cs.cast_aabb(body_shape, {0.0f, 0.0f}, {5.0f, 0.0f}, filter);
    CHECK(r.hit);
    CHECK(r.t < 5.0f);
    (void)wall;
}

TEST_CASE("cast_aabb with no colliders returns no hit") {
    CollisionSystem2D cs;
    AabbShape2D body;
    body.min = {-0.5f, -0.5f};
    body.max = {0.5f, 0.5f};
    QueryFilter2D filter;
    CastResult2D r = cs.cast_aabb(body, {0.0f, 0.0f}, {5.0f, 0.0f}, filter);
    CHECK(!r.hit);
}
