#include "debug_drawer.hpp"

#include "actor_bounds.hpp"

namespace {

void draw_edges(RenderSystem& renderer, const Vec3 (&corners)[8], Color color) {
    const int edges[12][2] = {
        {0,1},{1,2},{2,3},{3,0},
        {4,5},{5,6},{6,7},{7,4},
        {0,4},{1,5},{2,6},{3,7},
    };
    for (const auto& edge : edges) {
        renderer.submit_debug_line(corners[edge[0]], corners[edge[1]], color);
    }
}

void draw_aabb(RenderSystem& renderer, const Vec3& mn, const Vec3& mx, Color color) {
    const Vec3 corners[8] = {
        {mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mx.x, mn.y, mx.z}, {mn.x, mn.y, mx.z},
        {mn.x, mx.y, mn.z}, {mx.x, mx.y, mn.z}, {mx.x, mx.y, mx.z}, {mn.x, mx.y, mx.z},
    };
    draw_edges(renderer, corners, color);
}

bool draw_animated_actor_bounds(const SceneEntityInstance& hero,
                                EngineServices& services,
                                Color color) {
    Aabb bounds;
    if (!compute_animated_actor_bounds(hero, services, bounds)) { return false; }
    draw_aabb(services.render(), bounds.min, bounds.max, color);
    return true;
}

}  // namespace

void DebugDrawer::draw_paths(const SceneManifest& manifest, EngineServices& services) {
    auto& renderer = services.render();
    auto& paths = services.paths();

    constexpr Color k_blue = {0.20f, 0.55f, 1.00f, 1.0f};
    constexpr Color k_cyan = {0.40f, 1.00f, 1.00f, 1.0f};
    constexpr int k_segs = 96;

    renderer.submit_debug_line({0,0,0}, {10,0,0}, {1,0,0,1});
    renderer.submit_debug_line({0,0,0}, {0,10,0}, {0,1,0,1});
    renderer.submit_debug_line({0,0,0}, {0,0,10}, {0,0,1,1});

    for (const auto& [name, ph] : manifest.paths) {
        (void)name;
        if (!paths.path_valid(ph)) { continue; }
        const float total = paths.path_length(ph);
        if (total <= 0.0f) { continue; }

        const float tick_len = total / static_cast<float>(k_segs) * 0.5f;
        PathSample prev = paths.sample_by_distance(ph, 0.0f);
        for (int i = 1; i <= k_segs; ++i) {
            const float d = total * (static_cast<float>(i) / k_segs);
            const PathSample curr = paths.sample_by_distance(ph, d);
            renderer.submit_debug_line(prev.position, curr.position, k_blue);
            if (i % 8 == 0) {
                const Vec3 tip = prev.position + prev.tangent * tick_len;
                renderer.submit_debug_line(prev.position, tip, k_cyan);
            }
            prev = curr;
        }
    }
}

void DebugDrawer::draw_actor_bounds(const SceneManifest& manifest,
                                    int controlled_entity_idx,
                                    float hero_height,
                                    const CrateObstacleSystem& crate_obstacles,
                                    EngineServices& services) {
    auto& renderer = services.render();
    auto& scene = services.scene();

    constexpr Color k_hero_color = {0.20f, 1.00f, 0.35f, 1.0f};
    constexpr Color k_other_color = {1.00f, 0.80f, 0.15f, 1.0f};

    if (controlled_entity_idx >= 0) {
        const auto& hero = manifest.entities[static_cast<std::size_t>(controlled_entity_idx)];
        if (!draw_animated_actor_bounds(hero, services, k_hero_color)
                && scene.entity_valid(hero.entity_root)) {
            const Vec3 p = scene.local_transform(hero.entity_root).translation;
            constexpr float hw = 0.30f;
            draw_aabb(renderer,
                      {p.x - hw, p.y, p.z - hw},
                      {p.x + hw, p.y + hero_height, p.z + hw},
                      k_hero_color);
        }
    }

    crate_obstacles.draw_debug(renderer, k_other_color);
}

void DebugDrawer::draw_obstacle_test_vectors(
    const SceneManifest& manifest,
    int controlled_entity_idx,
    const HeroLocomotionTelemetry& telemetry,
    float hero_height,
    const CrateObstacleSystem& crate_obstacles,
    EngineServices& services) {
    if (controlled_entity_idx < 0
            || static_cast<std::size_t>(controlled_entity_idx) >= manifest.entities.size()) {
        return;
    }

    Vec3 hero_position = telemetry.position;
    int facing_direction = telemetry.obstacle_probe_direction;
    if (!telemetry.valid) {
        const auto& hero = manifest.entities[static_cast<std::size_t>(controlled_entity_idx)];
        if (!services.scene().entity_valid(hero.entity_root)) { return; }
        hero_position = services.scene().local_transform(hero.entity_root).translation;
        facing_direction = 1;
    }

    crate_obstacles.draw_obstacle_test_vectors(
        services.render(), hero_position, facing_direction, hero_height);
}
