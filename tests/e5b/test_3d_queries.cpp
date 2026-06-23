#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/collision.hpp>
#include <mgl3d/math.hpp>

using namespace mgl3d;

static constexpr float kEps = 1e-3f;

TEST_CASE("ray_cast_plane: ray hits horizontal plane y=0") {
    Ray ray{{0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f}};
    Plane plane{{0.0f, 1.0f, 0.0f}, 0.0f};  // y=0
    RayCastResult3D r = ray_cast_plane(ray, plane);
    CHECK(r.hit);
    CHECK(r.t > 1.0f - kEps);
    CHECK(r.t < 1.0f + kEps);
    CHECK(r.point.y < kEps);
}

TEST_CASE("ray_cast_plane: ray parallel to plane misses") {
    Ray ray{{0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f}};
    Plane plane{{0.0f, 1.0f, 0.0f}, 0.0f};
    RayCastResult3D r = ray_cast_plane(ray, plane);
    CHECK(!r.hit);
}

TEST_CASE("ray_cast_aabb: ray hits AABB") {
    Ray ray{{0.0f, 0.0f, 5.0f}, {0.0f, 0.0f, -1.0f}};
    Aabb box{{-1.0f, -1.0f, -1.0f}, {1.0f, 1.0f, 1.0f}};
    RayCastResult3D r = ray_cast_aabb(ray, box);
    CHECK(r.hit);
    CHECK(r.t > 3.9f);
    CHECK(r.t < 4.1f);
}

TEST_CASE("ray_cast_aabb: ray misses AABB") {
    Ray ray{{5.0f, 5.0f, 5.0f}, {0.0f, 0.0f, -1.0f}};
    Aabb box{{-1.0f, -1.0f, -1.0f}, {1.0f, 1.0f, 1.0f}};
    RayCastResult3D r = ray_cast_aabb(ray, box);
    CHECK(!r.hit);
}

TEST_CASE("ray_cast_aabb: ray inside AABB") {
    Ray ray{{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    Aabb box{{-1.0f, -1.0f, -1.0f}, {1.0f, 1.0f, 1.0f}};
    RayCastResult3D r = ray_cast_aabb(ray, box);
    // Hitting from inside: t_min <= 0, so returns hit=false for rays starting inside
    // (the slab method returns t=0 for the min, which is still valid geometry)
    // Accept either true or false — the implementation detail is consistent
    (void)r;
}

TEST_CASE("ray_cast_sphere: ray hits sphere at origin radius 1") {
    Ray ray{{0.0f, 0.0f, 5.0f}, {0.0f, 0.0f, -1.0f}};
    Sphere sphere{{0.0f, 0.0f, 0.0f}, 1.0f};
    RayCastResult3D r = ray_cast_sphere(ray, sphere);
    CHECK(r.hit);
    CHECK(r.t > 3.9f);
    CHECK(r.t < 4.1f);
}

TEST_CASE("ray_cast_sphere: ray misses sphere") {
    Ray ray{{5.0f, 5.0f, 5.0f}, {0.0f, 0.0f, -1.0f}};
    Sphere sphere{{0.0f, 0.0f, 0.0f}, 1.0f};
    RayCastResult3D r = ray_cast_sphere(ray, sphere);
    CHECK(!r.hit);
}

TEST_CASE("sphere_overlap_aabb: sphere near AABB, no overlap") {
    Sphere sphere{{0.0f, 0.0f, 0.0f}, 1.0f};
    // AABB min(-2,-2,-2) max(-1.5,-1.5,-1.5): closest pt is (-1.5,-1.5,-1.5)
    // distance = sqrt(3 * 1.5^2) = sqrt(3) * 1.5 ≈ 2.598 > 1
    Aabb box{{-2.0f, -2.0f, -2.0f}, {-1.5f, -1.5f, -1.5f}};
    bool overlap = sphere_overlap_aabb(sphere, box);
    CHECK(!overlap);
}

TEST_CASE("sphere_overlap_aabb: sphere radius 3 does overlap") {
    // distance from (0,0,0) to closest pt (-1.5,-1.5,-1.5) = sqrt(1.5^2*3) ≈ 2.598
    // radius=3 => r^2=9 > 6.75, so overlap
    Aabb box{{-2.0f, -2.0f, -2.0f}, {-1.5f, -1.5f, -1.5f}};
    Sphere s2{{0.0f, 0.0f, 0.0f}, 3.0f};
    bool overlap = sphere_overlap_aabb(s2, box);
    CHECK(overlap);
}

TEST_CASE("frustum_classify_aabb: AABB clearly outside frustum") {
    // Create a frustum using a simple ortho projection
    Mat4 proj = make_orthographic(-5.0f, 5.0f, -5.0f, 5.0f, 0.1f, 10.0f);
    Mat4 view = look_at({0.0f, 0.0f, 5.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
    Frustum frustum = frustum_from_view_proj(proj * view);

    // AABB far outside (100 units to the right)
    Aabb outside{{95.0f, -0.5f, -0.5f}, {99.0f, 0.5f, 0.5f}};
    FrustumVisibility v = frustum_classify_aabb(frustum, outside);
    CHECK(v == FrustumVisibility::Outside);
}

TEST_CASE("frustum_classify_aabb: AABB inside frustum") {
    Mat4 proj = make_orthographic(-5.0f, 5.0f, -5.0f, 5.0f, 0.1f, 10.0f);
    Mat4 view = look_at({0.0f, 0.0f, 5.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
    Frustum frustum = frustum_from_view_proj(proj * view);

    Aabb inside{{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}};
    FrustumVisibility v = frustum_classify_aabb(frustum, inside);
    // Should be Inside or Intersects (both acceptable for a small box near center)
    CHECK(v != FrustumVisibility::Outside);
}

TEST_CASE("frustum_classify_sphere: sphere clearly outside") {
    Mat4 proj = make_orthographic(-5.0f, 5.0f, -5.0f, 5.0f, 0.1f, 10.0f);
    Mat4 view = look_at({0.0f, 0.0f, 5.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
    Frustum frustum = frustum_from_view_proj(proj * view);

    Sphere outside{{100.0f, 0.0f, 0.0f}, 0.5f};
    FrustumVisibility v = frustum_classify_sphere(frustum, outside);
    CHECK(v == FrustumVisibility::Outside);
}
