#include "shuriken_projectile_system.hpp"

#include <algorithm>
#include <cmath>

namespace {
constexpr float k_projectile_speed = 18.0f;
constexpr float k_launch_rise_degrees = 3.0f;
constexpr float k_gravity = 9.8f;
constexpr float k_radius = 0.12f;
constexpr float k_half_thickness = k_radius * 0.05f;
constexpr float k_lifetime = 8.0f;
constexpr float k_spin_speed = 34.0f;
constexpr float k_flight_tilt = k_half_pi * 0.5f;
constexpr float k_glide_stall_speed = 3.0f;
constexpr float k_glide_full_speed = k_projectile_speed;
constexpr float k_min_glide_gravity_scale = 0.30f;
constexpr float k_glide_air_drag = 0.12f;
constexpr float k_rest_speed = 1.0f;
constexpr float k_rest_tilt_settle_speed = 5.0f;
constexpr float k_rest_visible_time = 0.75f;
constexpr float k_obstacle_collision_radius = k_radius * 0.45f;
constexpr float k_obstacle_collision_cooldown = 0.08f;
constexpr float k_obstacle_collision_epsilon = 0.015f;
constexpr float k_obstacle_restitution = 0.32f;
constexpr float k_obstacle_slide_damping = 0.55f;
constexpr float k_obstacle_vertical_damping = 0.35f;
constexpr float k_obstacle_rest_speed = 2.0f;
constexpr float k_wood_embed_depth = k_half_thickness * 0.7f;
constexpr int k_max_obstacle_bounces = 3;

[[nodiscard]] Vec3 horizontal_normalized(Vec3 v) noexcept {
    v.y = 0.0f;
    const float len = v.length();
    if (len <= 1e-5f) { return {1.0f, 0.0f, 0.0f}; }
    return v / len;
}

[[nodiscard]] float horizontal_speed(Vec3 v) noexcept {
    v.y = 0.0f;
    return v.length();
}

[[nodiscard]] float launch_vertical_speed() noexcept {
    return k_projectile_speed * std::tan(k_launch_rise_degrees * k_deg_to_rad);
}

[[nodiscard]] float glide_gravity_scale(Vec3 velocity, float tilt) noexcept {
    const float speed_t = saturate(
        (horizontal_speed(velocity) - k_glide_stall_speed)
            / (k_glide_full_speed - k_glide_stall_speed));
    const float flatness = saturate(std::abs(std::cos(tilt)));
    const float glide_lift = speed_t * flatness;
    return 1.0f - glide_lift * (1.0f - k_min_glide_gravity_scale);
}

void apply_glide_physics(Vec3& velocity, float tilt, float dt) noexcept {
    velocity.y -= k_gravity * glide_gravity_scale(velocity, tilt) * dt;
    const float drag = std::max(0.0f, 1.0f - k_glide_air_drag * dt);
    velocity.x *= drag;
    velocity.z *= drag;
}

void push_vertex(MeshDesc& md, Vec3 p, Vec3 n, Vec3 t, Vec2 uv) {
    const float v[12] = {
        p.x, p.y, p.z,
        n.x, n.y, n.z,
        t.x, t.y, t.z, 1.0f,
        uv.x, uv.y,
    };
    md.vertex_data.insert(md.vertex_data.end(), v, v + 12);
    ++md.vertex_count;
}

void push_tri(MeshDesc& md, Vec3 a, Vec3 b, Vec3 c, Vec3 n, Vec3 t) {
    const std::uint32_t base = md.vertex_count;
    push_vertex(md, a, n, t, {0.0f, 0.0f});
    push_vertex(md, b, n, t, {1.0f, 0.0f});
    push_vertex(md, c, n, t, {0.5f, 1.0f});
    md.indices.push_back(base + 0U);
    md.indices.push_back(base + 1U);
    md.indices.push_back(base + 2U);
}

[[nodiscard]] bool projectile_overlaps_crate(Vec3 p,
                                             const CrateObstacleSystem::Crate& crate) noexcept {
    return crate.world_bounds.expanded(k_obstacle_collision_radius).contains(p);
}

[[nodiscard]] float vertical_half_extent_for_tilt(float tilt) noexcept {
    return std::abs(std::sin(tilt)) * k_radius
         + std::abs(std::cos(tilt)) * k_half_thickness;
}

[[nodiscard]] Vec3 collision_normal_from_box(Vec3 previous,
                                             Vec3 current,
                                             const Aabb& box) noexcept {
    if (previous.x < box.min.x) { return {-1.0f, 0.0f, 0.0f}; }
    if (previous.x > box.max.x) { return { 1.0f, 0.0f, 0.0f}; }
    if (previous.y < box.min.y) { return {0.0f, -1.0f, 0.0f}; }
    if (previous.y > box.max.y) { return {0.0f,  1.0f, 0.0f}; }
    if (previous.z < box.min.z) { return {0.0f, 0.0f, -1.0f}; }
    if (previous.z > box.max.z) { return {0.0f, 0.0f,  1.0f}; }

    const float to_min_x = std::abs(current.x - box.min.x);
    const float to_max_x = std::abs(box.max.x - current.x);
    const float to_min_y = std::abs(current.y - box.min.y);
    const float to_max_y = std::abs(box.max.y - current.y);
    const float to_min_z = std::abs(current.z - box.min.z);
    const float to_max_z = std::abs(box.max.z - current.z);

    float best = to_min_x;
    Vec3 normal{-1.0f, 0.0f, 0.0f};
    auto consider = [&](float distance, Vec3 candidate) {
        if (distance < best) {
            best = distance;
            normal = candidate;
        }
    };
    consider(to_max_x, { 1.0f, 0.0f, 0.0f});
    consider(to_min_y, {0.0f, -1.0f, 0.0f});
    consider(to_max_y, {0.0f,  1.0f, 0.0f});
    consider(to_min_z, {0.0f, 0.0f, -1.0f});
    consider(to_max_z, {0.0f, 0.0f,  1.0f});
    return normal;
}

[[nodiscard]] Vec3 pushed_out_of_box(Vec3 current, Vec3 normal, const Aabb& box) noexcept {
    Vec3 out = current;
    if (normal.x < 0.0f) { out.x = box.min.x - k_obstacle_collision_epsilon; }
    if (normal.x > 0.0f) { out.x = box.max.x + k_obstacle_collision_epsilon; }
    if (normal.y < 0.0f) { out.y = box.min.y - k_obstacle_collision_epsilon; }
    if (normal.y > 0.0f) { out.y = box.max.y + k_obstacle_collision_epsilon; }
    if (normal.z < 0.0f) { out.z = box.min.z - k_obstacle_collision_epsilon; }
    if (normal.z > 0.0f) { out.z = box.max.z + k_obstacle_collision_epsilon; }
    return out;
}

}  // namespace

void ShurikenProjectileSystem::settle_on_surface(Projectile& p, float surface_y) noexcept {
    p.resting = true;
    p.rest_age = 0.0f;
    p.rest_surface_y = std::max(0.0f, surface_y);
    p.tilt = 0.0f;
    p.velocity = Vec3::zero();
    p.angular_velocity = 0.0f;
    p.position.y = p.rest_surface_y + vertical_half_extent_for_tilt(p.tilt);
}

void ShurikenProjectileSystem::stick_to_obstacle(Projectile& p,
                                                 Vec3 normal,
                                                 const Aabb& box) noexcept {
    p.stuck = true;
    p.touched_surface = true;
    p.velocity = Vec3::zero();
    p.angular_velocity = 0.0f;
    p.collision_cooldown = 0.0f;
    p.position = pushed_out_of_box(p.position, normal, box) - normal * k_wood_embed_depth;
}

void ShurikenProjectileSystem::initialize(EngineServices& services) {
    ensure_resources(services);
}

void ShurikenProjectileSystem::clear() noexcept {
    projectiles_.clear();
}

void ShurikenProjectileSystem::spawn(const ThrowRequest& request) {
    Projectile p;
    const Vec3 dir = horizontal_normalized(request.direction);
    p.position = request.position + dir * (k_radius * 1.25f);
    p.velocity = dir * k_projectile_speed + Vec3{0.0f, launch_vertical_speed(), 0.0f};
    p.angular_velocity = request.from_left_hand ? -k_spin_speed : k_spin_speed;
    p.tilt = k_flight_tilt;
    projectiles_.push_back(p);
}

void ShurikenProjectileSystem::update(float dt, const CrateObstacleSystem& crates) noexcept {
    for (Projectile& p : projectiles_) {
        if (!p.active) { continue; }

        p.age += dt;
        p.collision_cooldown = std::max(0.0f, p.collision_cooldown - dt);

        if (p.stuck) {
            if (p.age >= k_lifetime) { p.active = false; }
            continue;
        }

        if (p.resting) {
            p.rest_age += dt;
            p.tilt = std::max(0.0f, p.tilt - k_rest_tilt_settle_speed * dt);
            p.position.y = p.rest_surface_y + vertical_half_extent_for_tilt(p.tilt);
            if (p.age >= k_lifetime && p.rest_age >= k_rest_visible_time) {
                p.active = false;
            }
            continue;
        }

        apply_glide_physics(p.velocity, p.tilt, dt);
        const Vec3 previous = p.position;
        p.position += p.velocity * dt;
        p.spin += p.angular_velocity * dt;

        const float floor_y = vertical_half_extent_for_tilt(p.tilt);
        if (p.position.y <= floor_y) {
            p.touched_surface = true;
            p.position.y = floor_y;
            p.velocity.y = std::abs(p.velocity.y) * 0.18f;
            p.velocity.x *= 0.55f;
            p.velocity.z *= 0.55f;
            p.angular_velocity *= 0.60f;
            if (p.velocity.length() < k_rest_speed) {
                settle_on_surface(p, 0.0f);
            }
        }

        if (p.collision_cooldown <= 0.0f && !p.resting) {
            for (const CrateObstacleSystem::Crate& crate : crates.crates()) {
                if (!projectile_overlaps_crate(p.position, crate)) { continue; }

                p.touched_surface = true;
                ++p.obstacle_bounces;

                const Aabb expanded =
                    crate.world_bounds.expanded(k_obstacle_collision_radius);
                const Vec3 normal =
                    collision_normal_from_box(previous, p.position, expanded);

                if (crate.surface == CrateObstacleSystem::SurfaceKind::Wood) {
                    stick_to_obstacle(p, normal, crate.world_bounds);
                    break;
                }

                p.position = pushed_out_of_box(p.position, normal, expanded);
                p.collision_cooldown = k_obstacle_collision_cooldown;

                const float normal_speed = dot(p.velocity, normal);
                if (normal_speed < 0.0f) {
                    p.velocity -= normal * ((1.0f + k_obstacle_restitution) * normal_speed);
                }
                p.velocity.x *= k_obstacle_slide_damping;
                p.velocity.z *= k_obstacle_slide_damping;
                p.velocity.y *= normal.y > 0.5f
                    ? k_obstacle_restitution
                    : k_obstacle_vertical_damping;
                p.angular_velocity *= 0.55f;

                const bool top_contact = normal.y > 0.5f;
                if ((top_contact && p.velocity.length() < k_obstacle_rest_speed)
                        || p.obstacle_bounces >= k_max_obstacle_bounces) {
                    const float surface_y = top_contact
                        ? crate.world_bounds.max.y
                        : (p.position.y >= crate.world_bounds.max.y - k_radius
                            ? crate.world_bounds.max.y
                            : 0.0f);
                    settle_on_surface(p, surface_y);
                }
                break;
            }
        }

        if (p.age >= k_lifetime) {
            if (p.touched_surface) {
                settle_on_surface(p, p.rest_surface_y);
            } else {
                p.active = false;
            }
        }
    }

    std::erase_if(projectiles_, [](const Projectile& p) { return !p.active; });
}

void ShurikenProjectileSystem::submit(std::vector<RenderSubmission>& submissions) const {
    if (!mesh_.is_valid()) { return; }
    for (const Projectile& p : projectiles_) {
        RenderSubmission sub;
        sub.mesh = mesh_;
        sub.material = material_;
        sub.transform = make_translation(p.position)
                      * make_rotation_y(p.spin)
                      * make_rotation_z(p.tilt);
        sub.world_bounds = Aabb::from_center_half(p.position, Vec3{k_radius, k_radius, k_radius});
        sub.visible = true;
        sub.casts_shadow = true;
        sub.overrides.tint = Color::white();
        submissions.push_back(std::move(sub));
    }
}

void ShurikenProjectileSystem::ensure_resources(EngineServices& services) {
    RenderSystem& render = services.render();
    if (!mesh_.is_valid()) {
        MeshInfo info;
        (void)render.create_mesh(make_shuriken_mesh(), mesh_, info);
    }

    if (!material_base_.is_valid()) {
        MaterialDesc md;
        md.package = render.find_package_by_name("mgl3d.standard");
        md.parameters.push_back(MaterialParamBinding{
            "u_base_color_factor",
            ShaderParamValue::make_color(Color{0.78f, 0.80f, 0.82f, 1.0f})
        });
        md.parameters.push_back(MaterialParamBinding{
            "u_metallic_factor",
            ShaderParamValue::make_scalar(1.0f)
        });
        md.parameters.push_back(MaterialParamBinding{
            "u_roughness_factor",
            ShaderParamValue::make_scalar(0.32f)
        });
        if (!md.package.is_valid() || !render.create_material(md, material_base_)) {
            material_ = services.assets().fallback_material_instance();
            return;
        }
    }

    if (!material_.is_valid()) {
        MaterialInstanceDesc mid;
        mid.base = material_base_;
        if (!render.create_material_instance(mid, material_)) {
            material_ = services.assets().fallback_material_instance();
        }
    }
}

MeshDesc ShurikenProjectileSystem::make_shuriken_mesh() const {
    MeshDesc md;
    md.topology = PrimitiveTopology::Triangles;
    md.layout.attributes = {
        {VertexSemantic::Position,  0}, {VertexSemantic::Normal,    1},
        {VertexSemantic::Tangent,   2}, {VertexSemantic::TexCoord0, 3},
    };
    md.layout.stride_floats = 12;

    constexpr int k_points = 8;
    constexpr float k_outer = k_radius;
    constexpr float k_inner = k_radius * 0.38f;

    Vec3 top[k_points]{};
    Vec3 bottom[k_points]{};
    for (int i = 0; i < k_points; ++i) {
        const float r = (i % 2) == 0 ? k_outer : k_inner;
        const float a = static_cast<float>(i) * k_two_pi / static_cast<float>(k_points);
        const Vec3 p{std::cos(a) * r, 0.0f, std::sin(a) * r};
        top[i] = {p.x, k_half_thickness, p.z};
        bottom[i] = {p.x, -k_half_thickness, p.z};
    }

    const Vec3 top_center{0.0f, k_half_thickness, 0.0f};
    const Vec3 bottom_center{0.0f, -k_half_thickness, 0.0f};
    for (int i = 0; i < k_points; ++i) {
        const int next = (i + 1) % k_points;
        push_tri(md, top_center, top[i], top[next], Vec3::up(), Vec3::right());
        push_tri(md, bottom_center, bottom[next], bottom[i], -Vec3::up(), Vec3::right());

        const Vec3 edge = top[next] - top[i];
        const Vec3 normal = normalize(cross(edge, Vec3::up()));
        push_tri(md, top[i], bottom[i], bottom[next], normal, normalize(edge));
        push_tri(md, top[i], bottom[next], top[next], normal, normalize(edge));
    }

    md.bounds = Aabb::from_center_half(Vec3::zero(),
        Vec3{k_radius, k_half_thickness, k_radius});
    return md;
}
