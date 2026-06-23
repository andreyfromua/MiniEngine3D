#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/collision.hpp>

using namespace mgl3d;

TEST_CASE("move into empty space: full displacement achieved") {
    CollisionSystem2D cs;
    KinematicBody2D body;

    ShapeDesc2D shape;
    shape.type = ShapeType2D::Aabb;
    shape.aabb.min = {-0.5f, -0.5f};
    shape.aabb.max = {0.5f, 0.5f};
    body.set_shape(shape);
    body.set_position({0.0f, 0.0f});

    QueryFilter2D filter;
    KinematicResult2D r = body.move({3.0f, 0.0f}, cs, filter);
    Vec2 pos = body.position();
    CHECK(pos.x > 2.9f);
    CHECK(pos.x < 3.1f);
    CHECK(r.contact_count == 0u);
}

TEST_CASE("body blocked by wall, stops short") {
    CollisionSystem2D cs;

    // Wall at x=2..3
    ColliderDesc wall_desc;
    wall_desc.shape.type = ShapeType2D::Aabb;
    wall_desc.shape.aabb.min = {-0.5f, -2.0f};
    wall_desc.shape.aabb.max = {0.5f, 2.0f};
    wall_desc.world_position = {2.5f, 0.0f};
    ColliderHandle wall = cs.add_collider(wall_desc);

    KinematicBody2D body;
    ShapeDesc2D shape;
    shape.type = ShapeType2D::Aabb;
    shape.aabb.min = {-0.25f, -0.25f};
    shape.aabb.max = {0.25f, 0.25f};
    body.set_shape(shape);
    body.set_position({0.0f, 0.0f});

    QueryFilter2D filter;
    KinematicResult2D r = body.move({5.0f, 0.0f}, cs, filter);
    Vec2 pos = body.position();
    // Should not reach x=5
    CHECK(pos.x < 4.5f);
    // Should have at least one contact
    CHECK(r.contact_count >= 1u);
    (void)wall;
}

TEST_CASE("vertical movement blocked by floor") {
    CollisionSystem2D cs;

    // Floor at y=-1..0
    ColliderDesc floor_desc;
    floor_desc.shape.type = ShapeType2D::Aabb;
    floor_desc.shape.aabb.min = {-5.0f, -0.5f};
    floor_desc.shape.aabb.max = {5.0f, 0.5f};
    floor_desc.world_position = {0.0f, -1.0f};
    ColliderHandle floor = cs.add_collider(floor_desc);

    KinematicBody2D body;
    ShapeDesc2D shape;
    shape.type = ShapeType2D::Aabb;
    shape.aabb.min = {-0.25f, -0.25f};
    shape.aabb.max = {0.25f, 0.25f};
    body.set_shape(shape);
    body.set_position({0.0f, 2.0f});

    QueryFilter2D filter;
    KinematicResult2D r = body.move({0.0f, -5.0f}, cs, filter);
    Vec2 pos = body.position();
    // Should not fall through the floor
    CHECK(pos.y > -2.0f);
    CHECK(r.contact_count >= 1u);
    (void)floor;
}

TEST_CASE("move with no colliders: pass-through") {
    CollisionSystem2D cs;
    KinematicBody2D body;
    ShapeDesc2D shape;
    shape.type = ShapeType2D::Aabb;
    shape.aabb.min = {-0.5f, -0.5f};
    shape.aabb.max = {0.5f, 0.5f};
    body.set_shape(shape);
    body.set_position({0.0f, 0.0f});

    QueryFilter2D filter;
    KinematicResult2D r = body.move({2.0f, 3.0f}, cs, filter);
    Vec2 pos = body.position();
    CHECK(pos.x > 1.9f);
    CHECK(pos.y > 2.9f);
    CHECK(r.contact_count == 0u);
}
