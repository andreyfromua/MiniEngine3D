#pragma once

#include <mgl3d/mgl3d.hpp>

#include "crate_obstacle_system.hpp"

#include <vector>

using namespace mgl3d;

class ShurikenProjectileSystem {
public:
    struct ThrowRequest {
        Vec3 position{};
        Vec3 direction{1.0f, 0.0f, 0.0f};
        bool from_left_hand{false};
    };

    void initialize(EngineServices& services);
    void clear() noexcept;
    void spawn(const ThrowRequest& request);
    void update(float dt, const CrateObstacleSystem& crates) noexcept;
    void submit(std::vector<RenderSubmission>& submissions) const;

private:
    struct Projectile {
        Vec3 position{};
        Vec3 velocity{};
        float age{0.0f};
        float spin{0.0f};
        float angular_velocity{0.0f};
        float tilt{0.0f};
        float rest_age{0.0f};
        float rest_surface_y{0.0f};
        float collision_cooldown{0.0f};
        int obstacle_bounces{0};
        bool touched_surface{false};
        bool stuck{false};
        bool resting{false};
        bool active{true};
    };

    void ensure_resources(EngineServices& services);
    static void settle_on_surface(Projectile& projectile, float surface_y) noexcept;
    static void stick_to_obstacle(Projectile& projectile, Vec3 normal, const Aabb& box) noexcept;
    [[nodiscard]] MeshDesc make_shuriken_mesh() const;

    MeshHandle mesh_{};
    MaterialHandle material_base_{};
    MaterialInstanceHandle material_{};
    std::vector<Projectile> projectiles_;
};
