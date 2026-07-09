#pragma once

#include <mgl3d/mgl3d.hpp>

#include <cmath>

using namespace mgl3d;

struct OrbitCamera {
    float azimuth{0.5f};
    float elevation{0.35f};
    float distance{5.0f};
    Vec3  target{0.0f, 1.0f, 0.0f};

    [[nodiscard]] Vec3 eye() const noexcept {
        return target + Vec3{
            std::sin(azimuth) * std::cos(elevation) * distance,
            std::sin(elevation) * distance,
            std::cos(azimuth) * std::cos(elevation) * distance
        };
    }

    [[nodiscard]] Vec3 forward() const noexcept {
        return Vec3{
            -std::sin(azimuth) * std::cos(elevation),
            -std::sin(elevation),
            -std::cos(azimuth) * std::cos(elevation)
        };
    }

    [[nodiscard]] Mat4 view_matrix() const noexcept {
        return look_at(eye(), target, Vec3::up());
    }

    [[nodiscard]] Mat4 projection_matrix(float fov, float aspect) const noexcept {
        return make_perspective(fov, aspect, 0.01f, 1000.0f);
    }

    void reset() noexcept {
        azimuth   = 0.5f;
        elevation = 0.35f;
        distance  = 5.0f;
        target    = {0.0f, 1.0f, 0.0f};
    }

    void set_from_eye(Vec3 eye_pos) noexcept {
        const Vec3 off = eye_pos - target;
        distance = off.length();
        if (distance < 1e-4f) {
            distance = 0.1f;
            return;
        }
        elevation = std::asin(clamp(off.y / distance, -1.0f, 1.0f));
        azimuth   = std::atan2(off.x, off.z);
    }
};
