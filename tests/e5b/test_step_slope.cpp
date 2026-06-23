#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/collision.hpp>

using namespace mgl3d;

static ColliderHandle add_floor(CollisionSystem2D& cs, float y_top) {
    ColliderDesc desc;
    desc.shape.type = ShapeType2D::Aabb;
    desc.shape.aabb.min = {-10.0f, -0.5f};
    desc.shape.aabb.max = {10.0f, 0.5f};
    desc.world_position = {0.0f, y_top - 0.5f};
    return cs.add_collider(desc);
}

TEST_CASE("flat ground: grounded=true after downward probe") {
    CollisionSystem2D cs;
    ColliderHandle floor = add_floor(cs, 0.0f);  // floor top at y=0

    StepSlopeHelper2D helper;
    ShapeDesc2D shape;
    shape.type = ShapeType2D::Aabb;
    shape.aabb.min = {-0.25f, -0.25f};
    shape.aabb.max = {0.25f, 0.25f};
    helper.set_shape(shape);
    helper.set_position({0.0f, 1.0f});  // above floor

    StepSlopeConfig cfg;
    cfg.ground_probe_distance = 2.0f;
    helper.set_config(cfg);

    QueryFilter2D filter;
    StepSlopeResult2D r = helper.move({0.0f, -0.5f}, {0.0f, 0.0f}, cs, filter);
    CHECK(r.grounded);
    (void)floor;
}

TEST_CASE("moving on flat ground: ground_state=Walkable") {
    CollisionSystem2D cs;
    ColliderHandle floor = add_floor(cs, 0.0f);

    StepSlopeHelper2D helper;
    ShapeDesc2D shape;
    shape.type = ShapeType2D::Aabb;
    shape.aabb.min = {-0.25f, -0.25f};
    shape.aabb.max = {0.25f, 0.25f};
    helper.set_shape(shape);
    helper.set_position({0.0f, 0.5f});

    StepSlopeConfig cfg;
    cfg.ground_probe_distance = 1.0f;
    cfg.max_walkable_slope_radians = 0.7854f;
    helper.set_config(cfg);

    QueryFilter2D filter;
    StepSlopeResult2D r = helper.move({1.0f, 0.0f}, {0.0f, 0.0f}, cs, filter);
    CHECK(r.grounded);
    CHECK(r.ground_state == GroundState::Walkable);
    (void)floor;
}

TEST_CASE("ceiling contact detected") {
    CollisionSystem2D cs;

    // Ceiling at y=2..3
    ColliderDesc ceil_desc;
    ceil_desc.shape.type = ShapeType2D::Aabb;
    ceil_desc.shape.aabb.min = {-10.0f, -0.5f};
    ceil_desc.shape.aabb.max = {10.0f, 0.5f};
    ceil_desc.world_position = {0.0f, 2.5f};
    ColliderHandle ceiling = cs.add_collider(ceil_desc);

    StepSlopeHelper2D helper;
    ShapeDesc2D shape;
    shape.type = ShapeType2D::Aabb;
    shape.aabb.min = {-0.25f, -0.25f};
    shape.aabb.max = {0.25f, 0.25f};
    helper.set_shape(shape);
    helper.set_position({0.0f, 1.0f});

    QueryFilter2D filter;
    StepSlopeResult2D r = helper.move({0.0f, 5.0f}, {0.0f, 0.0f}, cs, filter);
    // Should be blocked by ceiling
    Vec2 pos = helper.position();
    CHECK(pos.y < 3.0f);
    (void)ceiling;
    (void)r;
}

TEST_CASE("platform displacement applied before body motion") {
    CollisionSystem2D cs;
    ColliderHandle floor = add_floor(cs, 0.0f);

    StepSlopeHelper2D helper;
    ShapeDesc2D shape;
    shape.type = ShapeType2D::Aabb;
    shape.aabb.min = {-0.25f, -0.25f};
    shape.aabb.max = {0.25f, 0.25f};
    helper.set_shape(shape);
    helper.set_position({0.0f, 1.0f});

    QueryFilter2D filter;
    // Platform moves 1 unit right, body moves 0
    StepSlopeResult2D r = helper.move({0.0f, 0.0f}, {1.0f, 0.0f}, cs, filter);
    Vec2 pos = helper.position();
    // Body should have moved with the platform
    CHECK(pos.x > 0.9f);
    (void)floor;
    (void)r;
}
