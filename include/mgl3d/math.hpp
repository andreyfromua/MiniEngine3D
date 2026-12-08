#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

#include <mgl3d/export.hpp>

namespace mgl3d {

// ============================================================
// Vec2 — 2D float vector, +X right +Y up
// ============================================================
struct Vec2 {
    float x{0.0f};
    float y{0.0f};

    constexpr Vec2() = default;
    constexpr Vec2(float vx, float vy) noexcept : x(vx), y(vy) {}
    explicit constexpr Vec2(float scalar) noexcept : x(scalar), y(scalar) {}

    [[nodiscard]] constexpr float& operator[](int i) noexcept { return (&x)[i]; }
    [[nodiscard]] constexpr float operator[](int i) const noexcept { return (&x)[i]; }

    [[nodiscard]] constexpr Vec2 operator+(Vec2 rhs) const noexcept { return {x + rhs.x, y + rhs.y}; }
    [[nodiscard]] constexpr Vec2 operator-(Vec2 rhs) const noexcept { return {x - rhs.x, y - rhs.y}; }
    [[nodiscard]] constexpr Vec2 operator*(float s) const noexcept { return {x * s, y * s}; }
    [[nodiscard]] constexpr Vec2 operator/(float s) const noexcept { return {x / s, y / s}; }
    [[nodiscard]] constexpr Vec2 operator*(Vec2 rhs) const noexcept { return {x * rhs.x, y * rhs.y}; }
    [[nodiscard]] constexpr Vec2 operator-() const noexcept { return {-x, -y}; }

    constexpr Vec2& operator+=(Vec2 rhs) noexcept { x += rhs.x; y += rhs.y; return *this; }
    constexpr Vec2& operator-=(Vec2 rhs) noexcept { x -= rhs.x; y -= rhs.y; return *this; }
    constexpr Vec2& operator*=(float s) noexcept { x *= s; y *= s; return *this; }
    constexpr Vec2& operator/=(float s) noexcept { x /= s; y /= s; return *this; }

    [[nodiscard]] constexpr bool operator==(Vec2 rhs) const noexcept { return x == rhs.x && y == rhs.y; }
    [[nodiscard]] constexpr bool operator!=(Vec2 rhs) const noexcept { return !(*this == rhs); }

    [[nodiscard]] constexpr float length_squared() const noexcept { return x * x + y * y; }
    [[nodiscard]] float length() const noexcept { return std::sqrt(length_squared()); }

    [[nodiscard]] static constexpr Vec2 zero() noexcept { return {0.0f, 0.0f}; }
    [[nodiscard]] static constexpr Vec2 one() noexcept { return {1.0f, 1.0f}; }
};

[[nodiscard]] inline Vec2 operator*(float s, Vec2 v) noexcept { return v * s; }

[[nodiscard]] inline constexpr float dot(Vec2 a, Vec2 b) noexcept { return a.x * b.x + a.y * b.y; }

[[nodiscard]] MGL3D_API Vec2 normalize(Vec2 v) noexcept;
[[nodiscard]] MGL3D_API Vec2 lerp(Vec2 a, Vec2 b, float t) noexcept;
[[nodiscard]] MGL3D_API float distance(Vec2 a, Vec2 b) noexcept;


// ============================================================
// Vec3 — 3D float vector, +X right +Y up +Z toward viewer
// ============================================================
struct Vec3 {
    float x{0.0f};
    float y{0.0f};
    float z{0.0f};

    constexpr Vec3() = default;
    constexpr Vec3(float vx, float vy, float vz) noexcept : x(vx), y(vy), z(vz) {}
    explicit constexpr Vec3(float scalar) noexcept : x(scalar), y(scalar), z(scalar) {}
    constexpr Vec3(Vec2 xy, float vz) noexcept : x(xy.x), y(xy.y), z(vz) {}

    [[nodiscard]] constexpr float& operator[](int i) noexcept { return (&x)[i]; }
    [[nodiscard]] constexpr float operator[](int i) const noexcept { return (&x)[i]; }

    [[nodiscard]] constexpr Vec2 xy() const noexcept { return {x, y}; }

    [[nodiscard]] constexpr Vec3 operator+(Vec3 rhs) const noexcept { return {x + rhs.x, y + rhs.y, z + rhs.z}; }
    [[nodiscard]] constexpr Vec3 operator-(Vec3 rhs) const noexcept { return {x - rhs.x, y - rhs.y, z - rhs.z}; }
    [[nodiscard]] constexpr Vec3 operator*(float s) const noexcept { return {x * s, y * s, z * s}; }
    [[nodiscard]] constexpr Vec3 operator/(float s) const noexcept { return {x / s, y / s, z / s}; }
    [[nodiscard]] constexpr Vec3 operator*(Vec3 rhs) const noexcept { return {x * rhs.x, y * rhs.y, z * rhs.z}; }
    [[nodiscard]] constexpr Vec3 operator-() const noexcept { return {-x, -y, -z}; }

    constexpr Vec3& operator+=(Vec3 rhs) noexcept { x += rhs.x; y += rhs.y; z += rhs.z; return *this; }
    constexpr Vec3& operator-=(Vec3 rhs) noexcept { x -= rhs.x; y -= rhs.y; z -= rhs.z; return *this; }
    constexpr Vec3& operator*=(float s) noexcept { x *= s; y *= s; z *= s; return *this; }
    constexpr Vec3& operator/=(float s) noexcept { x /= s; y /= s; z /= s; return *this; }

    [[nodiscard]] constexpr bool operator==(Vec3 rhs) const noexcept { return x == rhs.x && y == rhs.y && z == rhs.z; }
    [[nodiscard]] constexpr bool operator!=(Vec3 rhs) const noexcept { return !(*this == rhs); }

    [[nodiscard]] constexpr float length_squared() const noexcept { return x * x + y * y + z * z; }
    [[nodiscard]] float length() const noexcept { return std::sqrt(length_squared()); }

    [[nodiscard]] static constexpr Vec3 zero() noexcept { return {0.0f, 0.0f, 0.0f}; }
    [[nodiscard]] static constexpr Vec3 one() noexcept { return {1.0f, 1.0f, 1.0f}; }
    [[nodiscard]] static constexpr Vec3 right() noexcept { return {1.0f, 0.0f, 0.0f}; }
    [[nodiscard]] static constexpr Vec3 up() noexcept { return {0.0f, 1.0f, 0.0f}; }
    [[nodiscard]] static constexpr Vec3 forward() noexcept { return {0.0f, 0.0f, 1.0f}; }
};

[[nodiscard]] inline Vec3 operator*(float s, Vec3 v) noexcept { return v * s; }

[[nodiscard]] inline constexpr float dot(Vec3 a, Vec3 b) noexcept {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
[[nodiscard]] inline constexpr Vec3 cross(Vec3 a, Vec3 b) noexcept {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

[[nodiscard]] MGL3D_API Vec3 normalize(Vec3 v) noexcept;
[[nodiscard]] MGL3D_API Vec3 lerp(Vec3 a, Vec3 b, float t) noexcept;
[[nodiscard]] MGL3D_API float distance(Vec3 a, Vec3 b) noexcept;
[[nodiscard]] MGL3D_API Vec3 reflect(Vec3 incident, Vec3 normal) noexcept;


// ============================================================
// Vec4 — 4D float vector
// ============================================================
struct Vec4 {
    float x{0.0f};
    float y{0.0f};
    float z{0.0f};
    float w{0.0f};

    constexpr Vec4() = default;
    constexpr Vec4(float vx, float vy, float vz, float vw) noexcept : x(vx), y(vy), z(vz), w(vw) {}
    explicit constexpr Vec4(float scalar) noexcept : x(scalar), y(scalar), z(scalar), w(scalar) {}
    constexpr Vec4(Vec3 xyz, float vw) noexcept : x(xyz.x), y(xyz.y), z(xyz.z), w(vw) {}
    constexpr Vec4(Vec2 xy, float vz, float vw) noexcept : x(xy.x), y(xy.y), z(vz), w(vw) {}

    [[nodiscard]] constexpr float& operator[](int i) noexcept { return (&x)[i]; }
    [[nodiscard]] constexpr float operator[](int i) const noexcept { return (&x)[i]; }

    [[nodiscard]] constexpr Vec2 xy() const noexcept { return {x, y}; }
    [[nodiscard]] constexpr Vec3 xyz() const noexcept { return {x, y, z}; }

    [[nodiscard]] constexpr Vec4 operator+(Vec4 rhs) const noexcept { return {x + rhs.x, y + rhs.y, z + rhs.z, w + rhs.w}; }
    [[nodiscard]] constexpr Vec4 operator-(Vec4 rhs) const noexcept { return {x - rhs.x, y - rhs.y, z - rhs.z, w - rhs.w}; }
    [[nodiscard]] constexpr Vec4 operator*(float s) const noexcept { return {x * s, y * s, z * s, w * s}; }
    [[nodiscard]] constexpr Vec4 operator/(float s) const noexcept { return {x / s, y / s, z / s, w / s}; }
    [[nodiscard]] constexpr Vec4 operator-() const noexcept { return {-x, -y, -z, -w}; }

    constexpr Vec4& operator+=(Vec4 rhs) noexcept { x += rhs.x; y += rhs.y; z += rhs.z; w += rhs.w; return *this; }
    constexpr Vec4& operator-=(Vec4 rhs) noexcept { x -= rhs.x; y -= rhs.y; z -= rhs.z; w -= rhs.w; return *this; }
    constexpr Vec4& operator*=(float s) noexcept { x *= s; y *= s; z *= s; w *= s; return *this; }

    [[nodiscard]] constexpr bool operator==(Vec4 rhs) const noexcept {
        return x == rhs.x && y == rhs.y && z == rhs.z && w == rhs.w;
    }
    [[nodiscard]] constexpr bool operator!=(Vec4 rhs) const noexcept { return !(*this == rhs); }

    [[nodiscard]] constexpr float length_squared() const noexcept { return x * x + y * y + z * z + w * w; }
    [[nodiscard]] float length() const noexcept { return std::sqrt(length_squared()); }
};

[[nodiscard]] inline Vec4 operator*(float s, Vec4 v) noexcept { return v * s; }
[[nodiscard]] inline constexpr float dot(Vec4 a, Vec4 b) noexcept {
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}


// ============================================================
// Mat3 — column-major 3×3 float matrix
// ============================================================
struct Mat3 {
    Vec3 columns[3]{};

    constexpr Mat3() = default;
    constexpr Mat3(Vec3 c0, Vec3 c1, Vec3 c2) noexcept : columns{c0, c1, c2} {}

    [[nodiscard]] constexpr Vec3& operator[](int col) noexcept { return columns[col]; }
    [[nodiscard]] constexpr const Vec3& operator[](int col) const noexcept { return columns[col]; }

    [[nodiscard]] static constexpr Mat3 identity() noexcept {
        return {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    }
    [[nodiscard]] static constexpr Mat3 zero() noexcept {
        return {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
    }

    [[nodiscard]] constexpr bool operator==(const Mat3& rhs) const noexcept {
        return columns[0] == rhs.columns[0] && columns[1] == rhs.columns[1] && columns[2] == rhs.columns[2];
    }
};

[[nodiscard]] MGL3D_API Mat3 operator*(const Mat3& a, const Mat3& b) noexcept;
[[nodiscard]] MGL3D_API Vec3 operator*(const Mat3& m, Vec3 v) noexcept;
[[nodiscard]] MGL3D_API Mat3 transpose(const Mat3& m) noexcept;
[[nodiscard]] MGL3D_API float determinant(const Mat3& m) noexcept;
[[nodiscard]] MGL3D_API Mat3 inverse(const Mat3& m) noexcept;


// ============================================================
// Mat4 — column-major 4×4 float matrix
// ============================================================
struct Mat4 {
    Vec4 columns[4]{};

    constexpr Mat4() = default;
    constexpr Mat4(Vec4 c0, Vec4 c1, Vec4 c2, Vec4 c3) noexcept : columns{c0, c1, c2, c3} {}

    [[nodiscard]] constexpr Vec4& operator[](int col) noexcept { return columns[col]; }
    [[nodiscard]] constexpr const Vec4& operator[](int col) const noexcept { return columns[col]; }

    [[nodiscard]] static constexpr Mat4 identity() noexcept {
        return {
            {1.0f, 0.0f, 0.0f, 0.0f},
            {0.0f, 1.0f, 0.0f, 0.0f},
            {0.0f, 0.0f, 1.0f, 0.0f},
            {0.0f, 0.0f, 0.0f, 1.0f},
        };
    }

    [[nodiscard]] constexpr bool operator==(const Mat4& rhs) const noexcept {
        return columns[0] == rhs.columns[0] && columns[1] == rhs.columns[1]
            && columns[2] == rhs.columns[2] && columns[3] == rhs.columns[3];
    }

    [[nodiscard]] const float* data() const noexcept { return &columns[0].x; }
    [[nodiscard]] float* data() noexcept { return &columns[0].x; }
};

[[nodiscard]] MGL3D_API Mat4 operator*(const Mat4& a, const Mat4& b) noexcept;
[[nodiscard]] MGL3D_API Vec4 operator*(const Mat4& m, Vec4 v) noexcept;
[[nodiscard]] MGL3D_API Vec3 transform_point(const Mat4& m, Vec3 p) noexcept;
[[nodiscard]] MGL3D_API Vec3 transform_direction(const Mat4& m, Vec3 d) noexcept;
[[nodiscard]] MGL3D_API Mat4 transpose(const Mat4& m) noexcept;
[[nodiscard]] MGL3D_API Mat4 inverse(const Mat4& m) noexcept;
[[nodiscard]] MGL3D_API Mat3 mat3_from_mat4(const Mat4& m) noexcept;

// Camera matrix constructors
[[nodiscard]] MGL3D_API Mat4 look_at(Vec3 eye, Vec3 center, Vec3 up) noexcept;
[[nodiscard]] MGL3D_API Mat4 make_perspective(float fovy_radians, float aspect, float near, float far) noexcept;
[[nodiscard]] MGL3D_API Mat4 make_orthographic(float left, float right, float bottom, float top, float near, float far) noexcept;

// Transform constructors
[[nodiscard]] MGL3D_API Mat4 make_translation(Vec3 t) noexcept;
[[nodiscard]] MGL3D_API Mat4 make_scale(Vec3 s) noexcept;
[[nodiscard]] MGL3D_API Mat4 make_rotation_x(float radians) noexcept;
[[nodiscard]] MGL3D_API Mat4 make_rotation_y(float radians) noexcept;
[[nodiscard]] MGL3D_API Mat4 make_rotation_z(float radians) noexcept;


// ============================================================
// Quat — unit quaternion: x,y,z imaginary; w scalar
// Identity = (0,0,0,1) stored as {x=0, y=0, z=0, w=1}
// ============================================================
struct Quat {
    float x{0.0f};
    float y{0.0f};
    float z{0.0f};
    float w{1.0f};

    constexpr Quat() = default;
    constexpr Quat(float qx, float qy, float qz, float qw) noexcept : x(qx), y(qy), z(qz), w(qw) {}

    [[nodiscard]] constexpr bool operator==(Quat rhs) const noexcept {
        return x == rhs.x && y == rhs.y && z == rhs.z && w == rhs.w;
    }
    [[nodiscard]] constexpr bool operator!=(Quat rhs) const noexcept { return !(*this == rhs); }

    [[nodiscard]] constexpr float length_squared() const noexcept { return x * x + y * y + z * z + w * w; }
    [[nodiscard]] float length() const noexcept { return std::sqrt(length_squared()); }

    [[nodiscard]] constexpr Quat conjugate() const noexcept { return {-x, -y, -z, w}; }

    [[nodiscard]] static constexpr Quat identity() noexcept { return {0.0f, 0.0f, 0.0f, 1.0f}; }
};

[[nodiscard]] MGL3D_API Quat operator*(Quat a, Quat b) noexcept;
[[nodiscard]] MGL3D_API Quat normalize(Quat q) noexcept;
[[nodiscard]] MGL3D_API Quat inverse(Quat q) noexcept;
[[nodiscard]] MGL3D_API Quat slerp(Quat a, Quat b, float t) noexcept;
[[nodiscard]] MGL3D_API Vec3 rotate(Quat q, Vec3 v) noexcept;
[[nodiscard]] MGL3D_API Mat4 quat_to_mat4(Quat q) noexcept;
[[nodiscard]] MGL3D_API Mat3 quat_to_mat3(Quat q) noexcept;
[[nodiscard]] MGL3D_API Quat quat_from_axis_angle(Vec3 axis, float radians) noexcept;
[[nodiscard]] MGL3D_API Quat quat_from_euler(float pitch, float yaw, float roll) noexcept;
[[nodiscard]] MGL3D_API Quat quat_from_mat3(const Mat3& m) noexcept;
[[nodiscard]] MGL3D_API Quat quat_from_mat4(const Mat4& m) noexcept;
[[nodiscard]] MGL3D_API float dot(Quat a, Quat b) noexcept;


// ============================================================
// Color — linear RGBA in [0, 1]
// ============================================================
struct Color {
    float r{0.0f};
    float g{0.0f};
    float b{0.0f};
    float a{1.0f};

    constexpr Color() = default;
    constexpr Color(float red, float green, float blue, float alpha = 1.0f) noexcept
        : r(red), g(green), b(blue), a(alpha) {}

    [[nodiscard]] constexpr Vec3 rgb() const noexcept { return {r, g, b}; }
    [[nodiscard]] constexpr Vec4 rgba() const noexcept { return {r, g, b, a}; }

    [[nodiscard]] constexpr Color operator*(float s) const noexcept { return {r * s, g * s, b * s, a * s}; }
    [[nodiscard]] constexpr bool operator==(Color rhs) const noexcept {
        return r == rhs.r && g == rhs.g && b == rhs.b && a == rhs.a;
    }

    [[nodiscard]] static constexpr Color white() noexcept { return {1.0f, 1.0f, 1.0f, 1.0f}; }
    [[nodiscard]] static constexpr Color black() noexcept { return {0.0f, 0.0f, 0.0f, 1.0f}; }
    [[nodiscard]] static constexpr Color transparent() noexcept { return {0.0f, 0.0f, 0.0f, 0.0f}; }
    [[nodiscard]] static constexpr Color red() noexcept { return {1.0f, 0.0f, 0.0f, 1.0f}; }
    [[nodiscard]] static constexpr Color green() noexcept { return {0.0f, 1.0f, 0.0f, 1.0f}; }
    [[nodiscard]] static constexpr Color blue() noexcept { return {0.0f, 0.0f, 1.0f, 1.0f}; }
    [[nodiscard]] static constexpr Color yellow() noexcept { return {1.0f, 1.0f, 0.0f, 1.0f}; }
    [[nodiscard]] static constexpr Color magenta() noexcept { return {1.0f, 0.0f, 1.0f, 1.0f}; }
    [[nodiscard]] static constexpr Color cyan() noexcept { return {0.0f, 1.0f, 1.0f, 1.0f}; }

    [[nodiscard]] static Color from_srgb(float r, float g, float b, float a = 1.0f) noexcept;
    [[nodiscard]] static Color from_bytes(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a = 255) noexcept;
};

[[nodiscard]] MGL3D_API Color lerp(Color a, Color b, float t) noexcept;


// ============================================================
// Rect — screen-space rectangle (pixel or normalized coords)
// ============================================================
struct Rect {
    float x{0.0f};
    float y{0.0f};
    float width{0.0f};
    float height{0.0f};

    constexpr Rect() = default;
    constexpr Rect(float rect_x, float rect_y, float rect_width, float rect_height) noexcept
        : x(rect_x), y(rect_y), width(rect_width), height(rect_height) {}

    [[nodiscard]] constexpr Vec2 min_point() const noexcept { return {x, y}; }
    [[nodiscard]] constexpr Vec2 max_point() const noexcept { return {x + width, y + height}; }
    [[nodiscard]] constexpr Vec2 center() const noexcept { return {x + width * 0.5f, y + height * 0.5f}; }

    [[nodiscard]] constexpr bool contains(Vec2 p) const noexcept {
        return p.x >= x && p.x < x + width && p.y >= y && p.y < y + height;
    }
    [[nodiscard]] constexpr bool is_empty() const noexcept { return width <= 0.0f || height <= 0.0f; }

    [[nodiscard]] constexpr bool operator==(Rect rhs) const noexcept {
        return x == rhs.x && y == rhs.y && width == rhs.width && height == rhs.height;
    }

    [[nodiscard]] static constexpr Rect from_min_max(Vec2 min_point, Vec2 max_point) noexcept {
        return {min_point.x, min_point.y, max_point.x - min_point.x, max_point.y - min_point.y};
    }
};


// ============================================================
// Ray — parametric ray: P(t) = origin + t * direction
// direction should be unit length
// ============================================================
struct Ray {
    Vec3 origin{};
    Vec3 direction{0.0f, 0.0f, -1.0f};

    constexpr Ray() = default;
    constexpr Ray(Vec3 ray_origin, Vec3 ray_direction) noexcept
        : origin(ray_origin), direction(ray_direction) {}

    [[nodiscard]] constexpr Vec3 at(float t) const noexcept {
        return {origin.x + direction.x * t, origin.y + direction.y * t, origin.z + direction.z * t};
    }
};

[[nodiscard]] MGL3D_API Ray make_ray(Vec3 origin, Vec3 direction_unnormalized) noexcept;


// ============================================================
// Plane — defined by n·p = -d for any point p on the plane
// normal must be unit length; distance = -dot(normal, point_on_plane)
// ============================================================
struct Plane {
    Vec3 normal{0.0f, 1.0f, 0.0f};
    float distance{0.0f};

    constexpr Plane() = default;
    constexpr Plane(Vec3 plane_normal, float plane_distance) noexcept
        : normal(plane_normal), distance(plane_distance) {}

    [[nodiscard]] constexpr float signed_distance(Vec3 p) const noexcept {
        return dot(normal, p) + distance;
    }
};

[[nodiscard]] MGL3D_API Plane make_plane(Vec3 normal_unnormalized, Vec3 point_on_plane) noexcept;
[[nodiscard]] MGL3D_API Plane normalize_plane(Plane p) noexcept;


// Forward declaration required because Aabb and Sphere mutually reference each other.
struct Sphere;

// ============================================================
// Aabb — axis-aligned bounding box
// ============================================================
struct Aabb {
    Vec3 min{
        std::numeric_limits<float>::max(),
        std::numeric_limits<float>::max(),
        std::numeric_limits<float>::max()
    };
    Vec3 max{
        std::numeric_limits<float>::lowest(),
        std::numeric_limits<float>::lowest(),
        std::numeric_limits<float>::lowest()
    };

    constexpr Aabb() = default;
    constexpr Aabb(Vec3 min_corner, Vec3 max_corner) noexcept : min(min_corner), max(max_corner) {}

    [[nodiscard]] constexpr Vec3 center() const noexcept {
        return {(min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f, (min.z + max.z) * 0.5f};
    }
    [[nodiscard]] constexpr Vec3 size() const noexcept {
        return {max.x - min.x, max.y - min.y, max.z - min.z};
    }
    [[nodiscard]] constexpr Vec3 half_size() const noexcept {
        return {(max.x - min.x) * 0.5f, (max.y - min.y) * 0.5f, (max.z - min.z) * 0.5f};
    }
    [[nodiscard]] constexpr bool is_valid() const noexcept {
        return min.x <= max.x && min.y <= max.y && min.z <= max.z;
    }
    [[nodiscard]] constexpr bool contains(Vec3 p) const noexcept {
        return p.x >= min.x && p.x <= max.x
            && p.y >= min.y && p.y <= max.y
            && p.z >= min.z && p.z <= max.z;
    }
    [[nodiscard]] constexpr bool overlaps(const Aabb& other) const noexcept {
        return min.x <= other.max.x && max.x >= other.min.x
            && min.y <= other.max.y && max.y >= other.min.y
            && min.z <= other.max.z && max.z >= other.min.z;
    }
    [[nodiscard]] constexpr Aabb expanded(float amount) const noexcept {
        return {{min.x - amount, min.y - amount, min.z - amount},
                {max.x + amount, max.y + amount, max.z + amount}};
    }

    [[nodiscard]] static constexpr Aabb from_center_half(Vec3 center, Vec3 half) noexcept {
        return {center - half, center + half};
    }
    [[nodiscard]] static constexpr Aabb empty() noexcept { return {}; }
};

[[nodiscard]] MGL3D_API Aabb aabb_union(const Aabb& a, const Aabb& b) noexcept;
[[nodiscard]] MGL3D_API Aabb aabb_enclosing_sphere(const Sphere& s) noexcept;
[[nodiscard]] MGL3D_API Aabb aabb_transform(const Aabb& box, const Mat4& m) noexcept;
[[nodiscard]] MGL3D_API Vec3 aabb_closest_point(const Aabb& box, Vec3 p) noexcept;
[[nodiscard]] MGL3D_API float aabb_distance_squared(const Aabb& box, Vec3 p) noexcept;


// ============================================================
// Sphere — bounding sphere
// ============================================================
struct Sphere {
    Vec3 center{};
    float radius{0.0f};

    constexpr Sphere() = default;
    constexpr Sphere(Vec3 sphere_center, float sphere_radius) noexcept
        : center(sphere_center), radius(sphere_radius) {}

    [[nodiscard]] constexpr bool contains(Vec3 p) const noexcept {
        return (p - center).length_squared() <= radius * radius;
    }
    [[nodiscard]] constexpr bool overlaps_sphere(const Sphere& other) const noexcept {
        float r = radius + other.radius;
        return (center - other.center).length_squared() <= r * r;
    }
    [[nodiscard]] constexpr bool overlaps_aabb(const Aabb& box) const noexcept;
};


// ============================================================
// Frustum — 6 clipping planes extracted from a view-projection matrix
// Planes face inward (positive half-space = inside the frustum)
// ============================================================
struct Frustum {
    // Planes: left, right, bottom, top, near, far
    Plane planes[6]{};

    [[nodiscard]] constexpr bool contains_point(Vec3 p) const noexcept {
        for (const auto& plane : planes) {
            if (plane.signed_distance(p) < 0.0f) {
                return false;
            }
        }
        return true;
    }
};

[[nodiscard]] MGL3D_API Frustum frustum_from_view_proj(const Mat4& view_proj) noexcept;
[[nodiscard]] MGL3D_API bool frustum_intersects_aabb(const Frustum& f, const Aabb& box) noexcept;
[[nodiscard]] MGL3D_API bool frustum_intersects_sphere(const Frustum& f, const Sphere& s) noexcept;

// Sphere::overlaps_aabb — defined after Aabb
inline constexpr bool Sphere::overlaps_aabb(const Aabb& box) const noexcept {
    float d2 = 0.0f;
    if (center.x < box.min.x) { float e = center.x - box.min.x; d2 += e * e; }
    else if (center.x > box.max.x) { float e = center.x - box.max.x; d2 += e * e; }
    if (center.y < box.min.y) { float e = center.y - box.min.y; d2 += e * e; }
    else if (center.y > box.max.y) { float e = center.y - box.max.y; d2 += e * e; }
    if (center.z < box.min.z) { float e = center.z - box.min.z; d2 += e * e; }
    else if (center.z > box.max.z) { float e = center.z - box.max.z; d2 += e * e; }
    return d2 <= radius * radius;
}


// ============================================================
// Project / unproject helpers
// ============================================================
[[nodiscard]] MGL3D_API Vec3 project(Vec3 world_pos, const Mat4& view_proj, const Rect& viewport) noexcept;
[[nodiscard]] MGL3D_API Vec3 unproject(Vec3 ndc, const Mat4& inv_view_proj, const Rect& viewport) noexcept;


// ============================================================
// Finite-value validation (used by debug assertions)
// ============================================================
[[nodiscard]] inline bool is_finite(float v) noexcept { return std::isfinite(v); }
[[nodiscard]] inline bool is_finite(Vec2 v) noexcept { return std::isfinite(v.x) && std::isfinite(v.y); }
[[nodiscard]] inline bool is_finite(Vec3 v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
[[nodiscard]] inline bool is_finite(Vec4 v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && std::isfinite(v.w);
}
[[nodiscard]] inline bool is_finite(Quat q) noexcept {
    return std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) && std::isfinite(q.w);
}

// Clamp helpers
[[nodiscard]] inline constexpr float clamp(float v, float lo, float hi) noexcept {
    return v < lo ? lo : (v > hi ? hi : v);
}
[[nodiscard]] inline constexpr Vec3 clamp(Vec3 v, Vec3 lo, Vec3 hi) noexcept {
    return {clamp(v.x, lo.x, hi.x), clamp(v.y, lo.y, hi.y), clamp(v.z, lo.z, hi.z)};
}
[[nodiscard]] inline constexpr float saturate(float v) noexcept { return clamp(v, 0.0f, 1.0f); }

// Common constants
inline constexpr float k_pi = 3.14159265358979323846f;
inline constexpr float k_two_pi = 6.28318530717958647692f;
inline constexpr float k_half_pi = 1.57079632679489661923f;
inline constexpr float k_deg_to_rad = k_pi / 180.0f;
inline constexpr float k_rad_to_deg = 180.0f / k_pi;

[[nodiscard]] inline constexpr float radians(float degrees) noexcept { return degrees * k_deg_to_rad; }
[[nodiscard]] inline constexpr float degrees(float rads) noexcept { return rads * k_rad_to_deg; }

}  // namespace mgl3d
