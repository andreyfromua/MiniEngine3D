#include <mgl3d/math.hpp>

#define GLM_FORCE_RADIANS
// Do not define GLM_FORCE_DEPTH_ZERO_TO_ONE — use OpenGL's [-1, 1] NDC depth range.
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/matrix_decompose.hpp>

#include <algorithm>
#include <cmath>

namespace mgl3d {
namespace {

// Memory-layout-compatible casts between engine types and GLM.
// Vec3 {x,y,z} matches glm::vec3 {x,y,z}.
// Vec4 {x,y,z,w} matches glm::vec4 {x,y,z,w}.
// Mat4 {Vec4[4]} matches glm::mat4 {glm::vec4[4]} (column-major).
// Quat {x,y,z,w} matches glm::quat {x,y,z,w} (GLM >=0.9.9 memory order).

[[nodiscard]] inline glm::vec3 to_glm(Vec3 v) noexcept { return {v.x, v.y, v.z}; }
[[nodiscard]] inline glm::vec4 to_glm(Vec4 v) noexcept { return {v.x, v.y, v.z, v.w}; }
[[nodiscard]] inline glm::mat3 to_glm(const Mat3& m) noexcept {
    return {to_glm(m.columns[0]), to_glm(m.columns[1]), to_glm(m.columns[2])};
}
[[nodiscard]] inline glm::mat4 to_glm(const Mat4& m) noexcept {
    return {to_glm(m.columns[0]), to_glm(m.columns[1]), to_glm(m.columns[2]), to_glm(m.columns[3])};
}
[[nodiscard]] inline glm::quat to_glm(Quat q) noexcept { return {q.w, q.x, q.y, q.z}; }

[[nodiscard]] inline Vec3 from_glm(glm::vec3 v) noexcept { return {v.x, v.y, v.z}; }
[[nodiscard]] inline Vec4 from_glm(glm::vec4 v) noexcept { return {v.x, v.y, v.z, v.w}; }
[[nodiscard]] inline Mat3 from_glm(const glm::mat3& m) noexcept {
    return {from_glm(m[0]), from_glm(m[1]), from_glm(m[2])};
}
[[nodiscard]] inline Mat4 from_glm(const glm::mat4& m) noexcept {
    return {from_glm(m[0]), from_glm(m[1]), from_glm(m[2]), from_glm(m[3])};
}
[[nodiscard]] inline Quat from_glm(glm::quat q) noexcept { return {q.x, q.y, q.z, q.w}; }

}  // namespace

// ============================================================
// Vec2 operations
// ============================================================

Vec2 normalize(Vec2 v) noexcept {
    const float len = v.length();
    return len > 0.0f ? Vec2{v.x / len, v.y / len} : Vec2{};
}

Vec2 lerp(Vec2 a, Vec2 b, float t) noexcept {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
}

float distance(Vec2 a, Vec2 b) noexcept { return (b - a).length(); }


// ============================================================
// Vec3 operations
// ============================================================

Vec3 normalize(Vec3 v) noexcept {
    const float len = v.length();
    return len > 0.0f ? Vec3{v.x / len, v.y / len, v.z / len} : Vec3{};
}

Vec3 lerp(Vec3 a, Vec3 b, float t) noexcept {
    return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

float distance(Vec3 a, Vec3 b) noexcept { return (b - a).length(); }

Vec3 reflect(Vec3 incident, Vec3 normal) noexcept {
    return incident - normal * (2.0f * dot(incident, normal));
}


// ============================================================
// Mat3 operations
// ============================================================

Mat3 operator*(const Mat3& a, const Mat3& b) noexcept {
    return from_glm(to_glm(a) * to_glm(b));
}

Vec3 operator*(const Mat3& m, Vec3 v) noexcept {
    return from_glm(to_glm(m) * to_glm(v));
}

Mat3 transpose(const Mat3& m) noexcept {
    return from_glm(glm::transpose(to_glm(m)));
}

float determinant(const Mat3& m) noexcept {
    return glm::determinant(to_glm(m));
}

Mat3 inverse(const Mat3& m) noexcept {
    return from_glm(glm::inverse(to_glm(m)));
}


// ============================================================
// Mat4 operations
// ============================================================

Mat4 operator*(const Mat4& a, const Mat4& b) noexcept {
    return from_glm(to_glm(a) * to_glm(b));
}

Vec4 operator*(const Mat4& m, Vec4 v) noexcept {
    return from_glm(to_glm(m) * to_glm(v));
}

Vec3 transform_point(const Mat4& m, Vec3 p) noexcept {
    const glm::vec4 r = to_glm(m) * glm::vec4{p.x, p.y, p.z, 1.0f};
    return {r.x / r.w, r.y / r.w, r.z / r.w};
}

Vec3 transform_direction(const Mat4& m, Vec3 d) noexcept {
    const glm::vec4 r = to_glm(m) * glm::vec4{d.x, d.y, d.z, 0.0f};
    return {r.x, r.y, r.z};
}

Mat4 transpose(const Mat4& m) noexcept {
    return from_glm(glm::transpose(to_glm(m)));
}

Mat4 inverse(const Mat4& m) noexcept {
    return from_glm(glm::inverse(to_glm(m)));
}

Mat3 mat3_from_mat4(const Mat4& m) noexcept {
    return {m.columns[0].xyz(), m.columns[1].xyz(), m.columns[2].xyz()};
}

Mat4 look_at(Vec3 eye, Vec3 center, Vec3 up) noexcept {
    return from_glm(glm::lookAt(to_glm(eye), to_glm(center), to_glm(up)));
}

Mat4 make_perspective(float fovy_radians, float aspect, float near, float far) noexcept {
    return from_glm(glm::perspective(fovy_radians, aspect, near, far));
}

Mat4 make_orthographic(float left, float right, float bottom, float top, float near, float far) noexcept {
    return from_glm(glm::ortho(left, right, bottom, top, near, far));
}

Mat4 make_translation(Vec3 t) noexcept {
    return from_glm(glm::translate(glm::mat4{1.0f}, to_glm(t)));
}

Mat4 make_scale(Vec3 s) noexcept {
    return from_glm(glm::scale(glm::mat4{1.0f}, to_glm(s)));
}

Mat4 make_rotation_x(float radians) noexcept {
    return from_glm(glm::rotate(glm::mat4{1.0f}, radians, {1.0f, 0.0f, 0.0f}));
}

Mat4 make_rotation_y(float radians) noexcept {
    return from_glm(glm::rotate(glm::mat4{1.0f}, radians, {0.0f, 1.0f, 0.0f}));
}

Mat4 make_rotation_z(float radians) noexcept {
    return from_glm(glm::rotate(glm::mat4{1.0f}, radians, {0.0f, 0.0f, 1.0f}));
}


// ============================================================
// Quat operations
// ============================================================

Quat operator*(Quat a, Quat b) noexcept {
    return from_glm(to_glm(a) * to_glm(b));
}

Quat normalize(Quat q) noexcept {
    return from_glm(glm::normalize(to_glm(q)));
}

Quat inverse(Quat q) noexcept {
    return from_glm(glm::inverse(to_glm(q)));
}

Quat slerp(Quat a, Quat b, float t) noexcept {
    // Ensure shortest path
    glm::quat ga = to_glm(a);
    glm::quat gb = to_glm(b);
    if (glm::dot(ga, gb) < 0.0f) { gb = -gb; }
    return from_glm(glm::slerp(ga, gb, t));
}

Vec3 rotate(Quat q, Vec3 v) noexcept {
    return from_glm(to_glm(q) * to_glm(v));
}

Mat4 quat_to_mat4(Quat q) noexcept {
    return from_glm(glm::mat4_cast(to_glm(q)));
}

Mat3 quat_to_mat3(Quat q) noexcept {
    return from_glm(glm::mat3_cast(to_glm(q)));
}

Quat quat_from_axis_angle(Vec3 axis, float radians) noexcept {
    return from_glm(glm::angleAxis(radians, to_glm(axis)));
}

Quat quat_from_euler(float pitch, float yaw, float roll) noexcept {
    return from_glm(glm::quat{glm::vec3{pitch, yaw, roll}});
}

Quat quat_from_mat3(const Mat3& m) noexcept {
    return from_glm(glm::quat_cast(to_glm(m)));
}

Quat quat_from_mat4(const Mat4& m) noexcept {
    return from_glm(glm::quat_cast(to_glm(m)));
}

float dot(Quat a, Quat b) noexcept {
    return glm::dot(to_glm(a), to_glm(b));
}


// ============================================================
// Color operations
// ============================================================

Color Color::from_srgb(float r, float g, float b, float a) noexcept {
    auto to_linear = [](float c) noexcept -> float {
        return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    };
    return {to_linear(r), to_linear(g), to_linear(b), a};
}

Color Color::from_bytes(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) noexcept {
    constexpr float inv255 = 1.0f / 255.0f;
    return {r * inv255, g * inv255, b * inv255, a * inv255};
}

Color lerp(Color a, Color b, float t) noexcept {
    return {
        a.r + (b.r - a.r) * t,
        a.g + (b.g - a.g) * t,
        a.b + (b.b - a.b) * t,
        a.a + (b.a - a.a) * t,
    };
}


// ============================================================
// Ray operations
// ============================================================

Ray make_ray(Vec3 origin, Vec3 direction_unnormalized) noexcept {
    return {origin, normalize(direction_unnormalized)};
}


// ============================================================
// Plane operations
// ============================================================

Plane make_plane(Vec3 normal_unnormalized, Vec3 point_on_plane) noexcept {
    const Vec3 n = normalize(normal_unnormalized);
    return {n, -dot(n, point_on_plane)};
}

Plane normalize_plane(Plane p) noexcept {
    const float len = p.normal.length();
    if (len <= 0.0f) { return p; }
    return {p.normal / len, p.distance / len};
}


// ============================================================
// Aabb operations
// ============================================================

Aabb aabb_union(const Aabb& a, const Aabb& b) noexcept {
    return {
        {std::min(a.min.x, b.min.x), std::min(a.min.y, b.min.y), std::min(a.min.z, b.min.z)},
        {std::max(a.max.x, b.max.x), std::max(a.max.y, b.max.y), std::max(a.max.z, b.max.z)},
    };
}

Aabb aabb_enclosing_sphere(const Sphere& s) noexcept {
    return {
        {s.center.x - s.radius, s.center.y - s.radius, s.center.z - s.radius},
        {s.center.x + s.radius, s.center.y + s.radius, s.center.z + s.radius},
    };
}

Aabb aabb_transform(const Aabb& box, const Mat4& m) noexcept {
    // Transform all 8 corners and compute new AABB
    const Vec3 corners[8] = {
        {box.min.x, box.min.y, box.min.z}, {box.max.x, box.min.y, box.min.z},
        {box.min.x, box.max.y, box.min.z}, {box.max.x, box.max.y, box.min.z},
        {box.min.x, box.min.y, box.max.z}, {box.max.x, box.min.y, box.max.z},
        {box.min.x, box.max.y, box.max.z}, {box.max.x, box.max.y, box.max.z},
    };

    Aabb result;
    result.min = {std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    result.max = {std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()};

    for (const Vec3& c : corners) {
        const Vec3 tc = transform_point(m, c);
        result.min = {std::min(result.min.x, tc.x), std::min(result.min.y, tc.y), std::min(result.min.z, tc.z)};
        result.max = {std::max(result.max.x, tc.x), std::max(result.max.y, tc.y), std::max(result.max.z, tc.z)};
    }
    return result;
}

Vec3 aabb_closest_point(const Aabb& box, Vec3 p) noexcept {
    return {
        clamp(p.x, box.min.x, box.max.x),
        clamp(p.y, box.min.y, box.max.y),
        clamp(p.z, box.min.z, box.max.z),
    };
}

float aabb_distance_squared(const Aabb& box, Vec3 p) noexcept {
    const Vec3 closest = aabb_closest_point(box, p);
    return (p - closest).length_squared();
}


// ============================================================
// Frustum operations
// ============================================================

Frustum frustum_from_view_proj(const Mat4& vp) noexcept {
    // Extract planes from the rows of the combined view-projection matrix.
    // vp[col][row] — column-major storage.
    // Row vectors of vp:
    const auto& c = vp.columns;
    // row i is {c[0][i], c[1][i], c[2][i], c[3][i]}

    Frustum f;

    auto plane_normalized = [](float a, float b, float cc, float d) noexcept -> Plane {
        const float len = std::sqrt(a*a + b*b + cc*cc);
        return {{a/len, b/len, cc/len}, d/len};
    };

    // Left:   row3 + row0
    f.planes[0] = plane_normalized(
        c[0][3] + c[0][0], c[1][3] + c[1][0], c[2][3] + c[2][0], c[3][3] + c[3][0]);
    // Right:  row3 - row0
    f.planes[1] = plane_normalized(
        c[0][3] - c[0][0], c[1][3] - c[1][0], c[2][3] - c[2][0], c[3][3] - c[3][0]);
    // Bottom: row3 + row1
    f.planes[2] = plane_normalized(
        c[0][3] + c[0][1], c[1][3] + c[1][1], c[2][3] + c[2][1], c[3][3] + c[3][1]);
    // Top:    row3 - row1
    f.planes[3] = plane_normalized(
        c[0][3] - c[0][1], c[1][3] - c[1][1], c[2][3] - c[2][1], c[3][3] - c[3][1]);
    // Near:   row3 + row2
    f.planes[4] = plane_normalized(
        c[0][3] + c[0][2], c[1][3] + c[1][2], c[2][3] + c[2][2], c[3][3] + c[3][2]);
    // Far:    row3 - row2
    f.planes[5] = plane_normalized(
        c[0][3] - c[0][2], c[1][3] - c[1][2], c[2][3] - c[2][2], c[3][3] - c[3][2]);

    return f;
}

bool frustum_intersects_aabb(const Frustum& f, const Aabb& box) noexcept {
    for (const Plane& plane : f.planes) {
        // Positive vertex (most positive in plane normal direction)
        Vec3 p = box.min;
        if (plane.normal.x >= 0.0f) { p.x = box.max.x; }
        if (plane.normal.y >= 0.0f) { p.y = box.max.y; }
        if (plane.normal.z >= 0.0f) { p.z = box.max.z; }
        if (plane.signed_distance(p) < 0.0f) { return false; }
    }
    return true;
}

bool frustum_intersects_sphere(const Frustum& f, const Sphere& s) noexcept {
    for (const Plane& plane : f.planes) {
        if (plane.signed_distance(s.center) < -s.radius) { return false; }
    }
    return true;
}


// ============================================================
// Project / unproject
// ============================================================

Vec3 project(Vec3 world_pos, const Mat4& view_proj, const Rect& viewport) noexcept {
    const glm::vec3 win = glm::project(
        to_glm(world_pos),
        glm::mat4{1.0f},  // model is identity — world_pos already in world space
        to_glm(view_proj),
        glm::vec4{viewport.x, viewport.y, viewport.width, viewport.height}
    );
    return from_glm(win);
}

Vec3 unproject(Vec3 ndc, const Mat4& inv_view_proj, const Rect& viewport) noexcept {
    const glm::vec3 world = glm::unProject(
        to_glm(ndc),
        glm::mat4{1.0f},
        to_glm(inv_view_proj),
        glm::vec4{viewport.x, viewport.y, viewport.width, viewport.height}
    );
    return from_glm(world);
}

}  // namespace mgl3d
