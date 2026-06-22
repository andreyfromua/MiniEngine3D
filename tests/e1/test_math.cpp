#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/math.hpp>

#include <cmath>

using namespace mgl3d;

static bool approx_eq(float a, float b, float eps = 1e-5f) {
    return std::abs(a - b) < eps;
}
static bool vec3_approx_eq(Vec3 a, Vec3 b, float eps = 1e-5f) {
    return approx_eq(a.x, b.x, eps) && approx_eq(a.y, b.y, eps) && approx_eq(a.z, b.z, eps);
}
static bool mat4_approx_eq(const Mat4& a, const Mat4& b, float eps = 1e-5f) {
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            if (!approx_eq(a.columns[c][r], b.columns[c][r], eps)) { return false; }
    return true;
}

// ============================================================
// Vec2
// ============================================================

TEST_CASE("Vec2 construction and arithmetic") {
    Vec2 a{3.0f, 4.0f};
    CHECK(a.x == 3.0f);
    CHECK(a.y == 4.0f);

    Vec2 b{1.0f, 2.0f};
    Vec2 sum = a + b;
    CHECK(sum.x == 4.0f);
    CHECK(sum.y == 6.0f);

    CHECK(approx_eq(dot(a, b), 3.0f * 1.0f + 4.0f * 2.0f));
    CHECK(approx_eq(a.length(), 5.0f));
}

TEST_CASE("Vec2 normalize") {
    Vec2 v{3.0f, 4.0f};
    Vec2 n = normalize(v);
    CHECK(approx_eq(n.x, 0.6f));
    CHECK(approx_eq(n.y, 0.8f));
    CHECK(approx_eq(n.length(), 1.0f));
}

TEST_CASE("Vec2 lerp") {
    Vec2 a{0.0f, 0.0f};
    Vec2 b{10.0f, 20.0f};
    Vec2 mid = lerp(a, b, 0.5f);
    CHECK(approx_eq(mid.x, 5.0f));
    CHECK(approx_eq(mid.y, 10.0f));
}

// ============================================================
// Vec3
// ============================================================

TEST_CASE("Vec3 arithmetic") {
    Vec3 a{1.0f, 0.0f, 0.0f};
    Vec3 b{0.0f, 1.0f, 0.0f};

    CHECK(approx_eq(dot(a, b), 0.0f));

    Vec3 c = cross(a, b);
    CHECK(vec3_approx_eq(c, {0.0f, 0.0f, 1.0f}));

    Vec3 scaled = a * 3.0f;
    CHECK(vec3_approx_eq(scaled, {3.0f, 0.0f, 0.0f}));
}

TEST_CASE("Vec3 normalize zero-length returns zero") {
    Vec3 zero{};
    Vec3 n = normalize(zero);
    CHECK(n.x == 0.0f);
    CHECK(n.y == 0.0f);
    CHECK(n.z == 0.0f);
}

TEST_CASE("Vec3 coordinate semantics: +X right, +Y up, +Z toward viewer") {
    // Cross product: right × up = forward (into screen = +Z in our convention)
    Vec3 right = Vec3::right();
    Vec3 up = Vec3::up();
    Vec3 forward = Vec3::forward();
    Vec3 computed = cross(right, up);
    CHECK(vec3_approx_eq(computed, forward));
}

// ============================================================
// Mat4
// ============================================================

TEST_CASE("Mat4 identity") {
    Mat4 I = Mat4::identity();
    Vec4 v{1.0f, 2.0f, 3.0f, 1.0f};
    Vec4 result = I * v;
    CHECK(approx_eq(result.x, 1.0f));
    CHECK(approx_eq(result.y, 2.0f));
    CHECK(approx_eq(result.z, 3.0f));
    CHECK(approx_eq(result.w, 1.0f));
}

TEST_CASE("Mat4 multiplication: identity ∘ identity = identity") {
    Mat4 I = Mat4::identity();
    Mat4 result = I * I;
    CHECK(mat4_approx_eq(result, I));
}

TEST_CASE("Mat4 translation transform") {
    Mat4 T = make_translation({5.0f, 0.0f, 0.0f});
    Vec3 pt{1.0f, 2.0f, 3.0f};
    Vec3 moved = transform_point(T, pt);
    CHECK(approx_eq(moved.x, 6.0f));
    CHECK(approx_eq(moved.y, 2.0f));
    CHECK(approx_eq(moved.z, 3.0f));
}

TEST_CASE("Mat4 scale transform") {
    Mat4 S = make_scale({2.0f, 3.0f, 4.0f});
    Vec3 pt{1.0f, 1.0f, 1.0f};
    Vec3 scaled = transform_point(S, pt);
    CHECK(approx_eq(scaled.x, 2.0f));
    CHECK(approx_eq(scaled.y, 3.0f));
    CHECK(approx_eq(scaled.z, 4.0f));
}

TEST_CASE("Mat4 inverse: M * inverse(M) ≈ identity") {
    Mat4 T = make_translation({1.0f, 2.0f, 3.0f});
    Mat4 Ti = inverse(T);
    Mat4 I = T * Ti;
    CHECK(mat4_approx_eq(I, Mat4::identity(), 1e-4f));
}

TEST_CASE("Mat4 transpose: transpose(transpose(M)) = M") {
    Mat4 T = make_translation({1.0f, 2.0f, 3.0f});
    Mat4 Tt = transpose(T);
    Mat4 Ttt = transpose(Tt);
    CHECK(mat4_approx_eq(Ttt, T, 1e-6f));
}

// ============================================================
// Camera matrices
// ============================================================

TEST_CASE("look_at: view matrix transforms eye to origin") {
    Vec3 eye{0.0f, 0.0f, 5.0f};
    Vec3 center{0.0f, 0.0f, 0.0f};
    Vec3 up{0.0f, 1.0f, 0.0f};
    Mat4 view = look_at(eye, center, up);
    Vec3 eye_in_view = transform_point(view, eye);
    // Eye should map to the origin in view space
    CHECK(approx_eq(eye_in_view.x, 0.0f, 1e-4f));
    CHECK(approx_eq(eye_in_view.y, 0.0f, 1e-4f));
    CHECK(approx_eq(eye_in_view.z, 0.0f, 1e-4f));
}

TEST_CASE("make_perspective: NDC z for near plane ≈ -1 and far plane ≈ +1") {
    // GLM perspective: near maps to -1, far maps to +1 in OpenGL clip space
    const float fovy = radians(60.0f);
    const float aspect = 16.0f / 9.0f;
    const float near = 0.1f;
    const float far = 100.0f;

    Mat4 P = make_perspective(fovy, aspect, near, far);

    // A point at (0, 0, -near) in view space should be at NDC z = -1
    Vec4 near_point{0.0f, 0.0f, -near, 1.0f};
    Vec4 clip = P * near_point;
    const float ndc_z_near = clip.z / clip.w;
    CHECK(approx_eq(ndc_z_near, -1.0f, 1e-4f));

    // A point at (0, 0, -far) should be at NDC z = +1
    Vec4 far_point{0.0f, 0.0f, -far, 1.0f};
    Vec4 clip_far = P * far_point;
    const float ndc_z_far = clip_far.z / clip_far.w;
    CHECK(approx_eq(ndc_z_far, 1.0f, 1e-4f));
}

TEST_CASE("make_orthographic: center maps to NDC origin") {
    Mat4 O = make_orthographic(-10.0f, 10.0f, -10.0f, 10.0f, 0.1f, 100.0f);
    Vec4 center_view{0.0f, 0.0f, -50.0f, 1.0f};
    Vec4 clip = O * center_view;
    const float ndc_x = clip.x / clip.w;
    const float ndc_y = clip.y / clip.w;
    CHECK(approx_eq(ndc_x, 0.0f, 1e-5f));
    CHECK(approx_eq(ndc_y, 0.0f, 1e-5f));
}

// ============================================================
// Quaternion
// ============================================================

TEST_CASE("Quat identity: rotate a vector by identity = same vector") {
    Quat q = Quat::identity();
    Vec3 v{1.0f, 2.0f, 3.0f};
    Vec3 r = rotate(q, v);
    CHECK(vec3_approx_eq(r, v));
}

TEST_CASE("Quat from_axis_angle: 90 degrees around Y maps +X to -Z") {
    Quat q = quat_from_axis_angle({0.0f, 1.0f, 0.0f}, k_half_pi);
    Vec3 x_axis{1.0f, 0.0f, 0.0f};
    Vec3 r = rotate(q, x_axis);
    // +X rotated 90° around +Y = -Z (right-hand rule)
    CHECK(approx_eq(r.x, 0.0f, 1e-5f));
    CHECK(approx_eq(r.y, 0.0f, 1e-5f));
    CHECK(approx_eq(r.z, -1.0f, 1e-5f));
}

TEST_CASE("Quat slerp: at t=0 returns a, at t=1 returns b") {
    Quat a = Quat::identity();
    Quat b = quat_from_axis_angle({0.0f, 1.0f, 0.0f}, k_half_pi);

    Quat at0 = slerp(a, b, 0.0f);
    CHECK(approx_eq(at0.x, a.x));
    CHECK(approx_eq(at0.w, a.w));

    Quat at1 = slerp(a, b, 1.0f);
    CHECK(approx_eq(at1.x, b.x, 1e-5f));
    CHECK(approx_eq(at1.w, b.w, 1e-5f));
}

TEST_CASE("Quat to/from mat4 round-trip") {
    Quat q = normalize(quat_from_axis_angle({1.0f, 1.0f, 0.0f}, radians(45.0f)));
    Mat4 m = quat_to_mat4(q);
    Quat q2 = quat_from_mat4(m);
    // q and q2 may differ by a sign — both represent the same rotation
    const float same = std::abs(dot(q, q2));
    CHECK(approx_eq(same, 1.0f, 1e-5f));
}

// ============================================================
// Aabb
// ============================================================

TEST_CASE("Aabb contains and overlaps") {
    Aabb box{{-1.0f, -1.0f, -1.0f}, {1.0f, 1.0f, 1.0f}};
    CHECK(box.contains({0.0f, 0.0f, 0.0f}));
    CHECK(!box.contains({2.0f, 0.0f, 0.0f}));

    Aabb other{{0.5f, 0.5f, 0.5f}, {2.0f, 2.0f, 2.0f}};
    CHECK(box.overlaps(other));

    Aabb far{{3.0f, 3.0f, 3.0f}, {4.0f, 4.0f, 4.0f}};
    CHECK(!box.overlaps(far));
}

TEST_CASE("Aabb center and size") {
    Aabb box{{0.0f, 0.0f, 0.0f}, {4.0f, 2.0f, 6.0f}};
    Vec3 c = box.center();
    CHECK(approx_eq(c.x, 2.0f));
    CHECK(approx_eq(c.y, 1.0f));
    CHECK(approx_eq(c.z, 3.0f));
}

TEST_CASE("Aabb transform: unit cube scaled to 2x2x2") {
    Aabb unit{{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}};
    Mat4 S = make_scale({2.0f, 2.0f, 2.0f});
    Aabb scaled = aabb_transform(unit, S);
    CHECK(approx_eq(scaled.min.x, -1.0f, 1e-5f));
    CHECK(approx_eq(scaled.max.x, 1.0f, 1e-5f));
}

// ============================================================
// Sphere / Frustum
// ============================================================

TEST_CASE("Sphere contains point and overlaps aabb") {
    Sphere s{{0.0f, 0.0f, 0.0f}, 1.0f};
    CHECK(s.contains({0.5f, 0.0f, 0.0f}));
    CHECK(!s.contains({2.0f, 0.0f, 0.0f}));

    Aabb inside{{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}};
    CHECK(s.overlaps_aabb(inside));

    Aabb outside{{2.0f, 0.0f, 0.0f}, {3.0f, 1.0f, 1.0f}};
    CHECK(!s.overlaps_aabb(outside));
}

TEST_CASE("Frustum culling: sphere and AABB inside perspective frustum") {
    Vec3 eye{0.0f, 0.0f, 5.0f};
    Vec3 center{0.0f, 0.0f, 0.0f};
    Mat4 view = look_at(eye, center, {0.0f, 1.0f, 0.0f});
    Mat4 proj = make_perspective(radians(90.0f), 1.0f, 0.5f, 50.0f);
    Mat4 vp = proj * view;

    Frustum f = frustum_from_view_proj(vp);

    // Origin is between eye and far, well inside frustum
    Sphere inside_sphere{{0.0f, 0.0f, 0.0f}, 0.5f};
    CHECK(frustum_intersects_sphere(f, inside_sphere));

    // Sphere far behind the camera
    Sphere behind{{0.0f, 0.0f, 100.0f}, 0.5f};
    CHECK(!frustum_intersects_sphere(f, behind));
}

// ============================================================
// Clamp / saturate / radians
// ============================================================

TEST_CASE("Clamp and saturate") {
    CHECK(approx_eq(clamp(5.0f, 0.0f, 3.0f), 3.0f));
    CHECK(approx_eq(clamp(-1.0f, 0.0f, 3.0f), 0.0f));
    CHECK(approx_eq(saturate(2.0f), 1.0f));
    CHECK(approx_eq(saturate(-1.0f), 0.0f));
}

TEST_CASE("Radians/degrees conversion") {
    CHECK(approx_eq(radians(180.0f), k_pi));
    CHECK(approx_eq(degrees(k_pi), 180.0f));
}

// ============================================================
// Finite-value validation
// ============================================================

TEST_CASE("is_finite detects NaN and Inf") {
    CHECK(is_finite(1.0f));
    CHECK(!is_finite(std::numeric_limits<float>::infinity()));
    CHECK(!is_finite(std::numeric_limits<float>::quiet_NaN()));
    CHECK(is_finite(Vec3{1.0f, 2.0f, 3.0f}));
    CHECK(!is_finite(Vec3{1.0f, std::numeric_limits<float>::infinity(), 3.0f}));
}
