#pragma once

#include <mgl3d/mgl3d.hpp>

#include "scene_loader.hpp"

#include <array>
#include <vector>

using namespace mgl3d;

class CrateObstacleSystem {
public:
    struct Crate {
        Mat4  transform{Mat4::identity()};
        Aabb  world_bounds{};
        int   type_label{1};
        float center_x{0.0f};
        float half_x{0.0f};
        float half_z{0.0f};
    };

    struct GroundProbeSet {
        float rear_ground{0.0f};
        float center_ground{0.0f};
        float front_ground{0.0f};
        float support_ground{0.0f};
        float leading_ground{0.0f};
    };

    struct ActorCollisionCorrection {
        float x{0.0f};
        bool corrected{false};
        bool blocked{false};
    };

    void setup(const SceneManifest& manifest,
               int controlled_entity_idx,
               EngineServices& services);
    void clear() noexcept;
    void set_tile_metrics(float center_x, float length) noexcept;
    void regenerate_tiles(int first_tile, float first_offset,
                          int second_tile, float second_offset);

    [[nodiscard]] bool blocks_at(float x, float feet_y) const;
    [[nodiscard]] ActorCollisionCorrection resolve_actor_blocking_x(
        float x,
        float feet_y,
        int facing_direction,
        float extra_half_x) const;
    [[nodiscard]] ActorCollisionCorrection resolve_actor_bounds_x(
        const Aabb& actor_bounds,
        float actor_x,
        float feet_y,
        int facing_direction) const;
    [[nodiscard]] GroundProbeSet ground_probes_at(float x,
                                                  int facing_direction,
                                                  float feet_y) const;
    [[nodiscard]] float ground_at(float x, float feet_y) const;
    [[nodiscard]] float landing_ground_at(float x,
                                          float previous_feet_y,
                                          float next_feet_y) const;

    void submit(std::vector<RenderSubmission>& submissions) const;
    void draw_debug(RenderSystem& renderer, Color color) const;
    void draw_obstacle_test_vectors(RenderSystem& renderer,
                                    Vec3 hero_position,
                                    int facing_direction,
                                    float hero_height) const;

    [[nodiscard]] bool enabled() const noexcept { return enabled_; }
    [[nodiscard]] bool blocked() const noexcept { return blocked_; }
    void set_blocked(bool blocked) noexcept { blocked_ = blocked; }
    [[nodiscard]] float hero_height() const noexcept { return hero_height_; }
    [[nodiscard]] const std::vector<Crate>& crates() const noexcept { return crates_; }

private:
    void ensure_grey_material(EngineServices& services);
    void ensure_marker_resources(EngineServices& services);
    void generate_tile(int tile_index, float offset);
    void add_crate(float cx, float wx, float h, float wz, float theta, int type_label);
    [[nodiscard]] float point_ground_at(float x, float feet_y) const;
    [[nodiscard]] float point_landing_ground_at(float x,
                                                float previous_feet_y,
                                                float next_feet_y) const;
    MeshDesc make_unit_cube() const;
    MeshDesc make_digit_marker_mesh(int digit) const;

    MeshHandle             mesh_{};
    MaterialHandle         material_base_{};
    MaterialInstanceHandle material_{};
    std::array<MeshHandle, 4> marker_meshes_{};
    MaterialHandle         marker_material_base_{};
    MaterialInstanceHandle marker_material_{};
    std::vector<Crate>     crates_;
    bool  enabled_{false};
    bool  blocked_{false};
    float hero_height_{1.75f};
    float tile_center_x_{0.0f};
    float tile_length_{0.0f};
};
