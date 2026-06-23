#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/collision.hpp>

using namespace mgl3d;

TEST_CASE("two overlapping AABB colliders found by overlap_aabb") {
    CollisionSystem2D cs;

    ColliderDesc desc1;
    desc1.shape.type = ShapeType2D::Aabb;
    desc1.shape.aabb.min = {-1.0f, -1.0f};
    desc1.shape.aabb.max = {1.0f, 1.0f};
    desc1.world_position = {0.0f, 0.0f};
    ColliderHandle h1 = cs.add_collider(desc1);

    AabbShape2D query;
    query.min = {-0.5f, -0.5f};
    query.max = {0.5f, 0.5f};
    QueryFilter2D filter;
    OverlapResult2D r = cs.overlap_aabb(query, {0.0f, 0.0f}, filter);
    CHECK(r.count >= 1u);
    (void)h1;
}

TEST_CASE("non-overlapping AABBs give count=0") {
    CollisionSystem2D cs;

    ColliderDesc desc;
    desc.shape.type = ShapeType2D::Aabb;
    desc.shape.aabb.min = {-0.5f, -0.5f};
    desc.shape.aabb.max = {0.5f, 0.5f};
    desc.world_position = {10.0f, 10.0f};  // far away
    ColliderHandle h = cs.add_collider(desc);

    AabbShape2D query;
    query.min = {-0.5f, -0.5f};
    query.max = {0.5f, 0.5f};
    QueryFilter2D filter;
    OverlapResult2D r = cs.overlap_aabb(query, {0.0f, 0.0f}, filter);
    CHECK(r.count == 0u);
    (void)h;
}

TEST_CASE("circle overlapping AABB found by overlap_circle") {
    CollisionSystem2D cs;

    ColliderDesc desc;
    desc.shape.type = ShapeType2D::Aabb;
    desc.shape.aabb.min = {-1.0f, -1.0f};
    desc.shape.aabb.max = {1.0f, 1.0f};
    desc.world_position = {0.0f, 0.0f};
    ColliderHandle h = cs.add_collider(desc);

    CircleShape2D circle;
    circle.center = {0.0f, 0.0f};
    circle.radius = 0.5f;
    QueryFilter2D filter;
    OverlapResult2D r = cs.overlap_circle(circle, {0.0f, 0.0f}, filter);
    CHECK(r.count >= 1u);
    (void)h;
}

TEST_CASE("layer mask: collider on layer 2 not found with mask=1") {
    CollisionSystem2D cs;

    ColliderDesc desc;
    desc.shape.type = ShapeType2D::Aabb;
    desc.shape.aabb.min = {-1.0f, -1.0f};
    desc.shape.aabb.max = {1.0f, 1.0f};
    desc.world_position = {0.0f, 0.0f};
    desc.layer = 2;
    ColliderHandle h = cs.add_collider(desc);

    AabbShape2D query;
    query.min = {-0.5f, -0.5f};
    query.max = {0.5f, 0.5f};
    QueryFilter2D filter;
    filter.layer_mask = 1;  // only layer 1
    OverlapResult2D r = cs.overlap_aabb(query, {0.0f, 0.0f}, filter);
    CHECK(r.count == 0u);
    (void)h;
}

TEST_CASE("layer mask: collider on layer 2 found with mask=2") {
    CollisionSystem2D cs;

    ColliderDesc desc;
    desc.shape.type = ShapeType2D::Aabb;
    desc.shape.aabb.min = {-1.0f, -1.0f};
    desc.shape.aabb.max = {1.0f, 1.0f};
    desc.world_position = {0.0f, 0.0f};
    desc.layer = 2;
    ColliderHandle h = cs.add_collider(desc);

    AabbShape2D query;
    query.min = {-0.5f, -0.5f};
    query.max = {0.5f, 0.5f};
    QueryFilter2D filter;
    filter.layer_mask = 2;  // layer 2
    OverlapResult2D r = cs.overlap_aabb(query, {0.0f, 0.0f}, filter);
    CHECK(r.count >= 1u);
    (void)h;
}

TEST_CASE("trigger collider not included by default") {
    CollisionSystem2D cs;

    ColliderDesc desc;
    desc.shape.type = ShapeType2D::Aabb;
    desc.shape.aabb.min = {-1.0f, -1.0f};
    desc.shape.aabb.max = {1.0f, 1.0f};
    desc.world_position = {0.0f, 0.0f};
    desc.response = ColliderResponse::Trigger;
    ColliderHandle h = cs.add_collider(desc);

    AabbShape2D query;
    query.min = {-0.5f, -0.5f};
    query.max = {0.5f, 0.5f};
    QueryFilter2D filter;
    filter.include_triggers = false;
    OverlapResult2D r = cs.overlap_aabb(query, {0.0f, 0.0f}, filter);
    CHECK(r.count == 0u);
    (void)h;
}

TEST_CASE("trigger collider included when include_triggers=true") {
    CollisionSystem2D cs;

    ColliderDesc desc;
    desc.shape.type = ShapeType2D::Aabb;
    desc.shape.aabb.min = {-1.0f, -1.0f};
    desc.shape.aabb.max = {1.0f, 1.0f};
    desc.world_position = {0.0f, 0.0f};
    desc.response = ColliderResponse::Trigger;
    ColliderHandle h = cs.add_collider(desc);

    AabbShape2D query;
    query.min = {-0.5f, -0.5f};
    query.max = {0.5f, 0.5f};
    QueryFilter2D filter;
    filter.include_triggers = true;
    OverlapResult2D r = cs.overlap_aabb(query, {0.0f, 0.0f}, filter);
    CHECK(r.count >= 1u);
    (void)h;
}

TEST_CASE("ignored collider handle is filtered out") {
    CollisionSystem2D cs;

    ColliderDesc desc;
    desc.shape.type = ShapeType2D::Aabb;
    desc.shape.aabb.min = {-1.0f, -1.0f};
    desc.shape.aabb.max = {1.0f, 1.0f};
    desc.world_position = {0.0f, 0.0f};
    ColliderHandle h = cs.add_collider(desc);

    AabbShape2D query;
    query.min = {-0.5f, -0.5f};
    query.max = {0.5f, 0.5f};
    QueryFilter2D filter;
    filter.add_ignored(h);
    OverlapResult2D r = cs.overlap_aabb(query, {0.0f, 0.0f}, filter);
    CHECK(r.count == 0u);
    (void)h;
}
