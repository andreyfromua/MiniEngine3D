#pragma once

#include <mgl3d/mgl3d.hpp>

#include "crate_obstacle_system.hpp"
#include "orbit_camera.hpp"
#include "scene_loader.hpp"

#include <cstdint>
#include <memory>
#include <string_view>

enum class HeroLocomotionSyncMode : std::uint8_t {
    PathDriven,
    PathRunRootJump,
};

struct HeroLocomotionTelemetry {
    bool valid{false};
    bool moving{false};
    bool blocked{false};
    bool grounded{true};
    bool jump_started{false};
    bool air_bounce_started{false};
    bool jump_active{false};
    bool drop_started{false};
    bool drop_active{false};
    bool root_motion_requested{false};
    float actual_horizontal_speed{0.0f};
    float animation_speed_scale{1.0f};
    float jump_elapsed{0.0f};
    float jump_flight_time{0.0f};
    float drop_elapsed{0.0f};
    float drop_duration{0.0f};
    float drop_height{0.0f};
    float drop_motion_scale{1.0f};
    mgl3d::Vec3 position{};
    int obstacle_probe_direction{1};
};

class HeroLocomotionController {
public:
    struct Runtime {
        int controlled_entity_idx{-1};
        mgl3d::Vec3 follow_prev{};
        bool follow_valid{false};
        float vertical_offset{0.0f};
        float vertical_velocity{0.0f};
        bool grounded{true};
        bool jump_active{false};
        bool air_bounce_used{false};
        float jump_elapsed{0.0f};
        float jump_flight_duration{0.0f};
        float jump_takeoff_delay_remaining{0.0f};
        float jump_ground_base{0.0f};
        float jump_path_start_distance{0.0f};
        float jump_path_speed{0.0f};
        int jump_direction{1};
        int last_move_direction{1};
        bool drop_active{false};
        bool drop_landed{false};
        float drop_elapsed{0.0f};
        float drop_base_duration{0.75f};
        float drop_duration{0.75f};
        float drop_authored_height{0.75f};
        float drop_height{0.0f};
        float drop_motion_scale{1.0f};
        float drop_start_y{0.0f};
        float drop_target_ground{0.0f};
        bool root_motion_active{false};
    };

    struct UpdateContext {
        const mgl3d::FixedUpdateContext& fixed;
        const mgl3d::InputSnapshot& input;
        SceneManifest& manifest;
        mgl3d::EngineServices& services;
        CrateObstacleSystem& crates;
        OrbitCamera& camera;
        mgl3d::AnimatorHandle animator{};
    };

    HeroLocomotionController();
    ~HeroLocomotionController();

    HeroLocomotionController(const HeroLocomotionController&) = delete;
    HeroLocomotionController& operator=(const HeroLocomotionController&) = delete;

    void set_controlled_entity(int entity_index,
                               mgl3d::EngineServices& services,
                               mgl3d::AnimatorHandle animator);
    void reset(CrateObstacleSystem& crates) noexcept;
    void shutdown(mgl3d::EngineServices& services,
                  mgl3d::AnimatorHandle animator) noexcept;

    void set_mode(HeroLocomotionSyncMode mode,
                  mgl3d::EngineServices& services,
                  mgl3d::AnimatorHandle animator);
    void set_drop_profile(float seconds, float authored_height) noexcept;
    void sync_follow_anchor(mgl3d::Vec3 hero_position) noexcept;
    [[nodiscard]] HeroLocomotionSyncMode mode() const noexcept { return mode_; }
    [[nodiscard]] std::string_view mode_name() const noexcept;

    [[nodiscard]] HeroLocomotionTelemetry update(const UpdateContext& ctx);
    [[nodiscard]] const HeroLocomotionTelemetry& last_telemetry() const noexcept {
        return last_;
    }

private:
    class SyncStrategy {
    public:
        virtual ~SyncStrategy() = default;
        virtual HeroLocomotionSyncMode mode() const noexcept = 0;
        virtual std::string_view name() const noexcept = 0;
        virtual void on_enter(Runtime& runtime,
                              mgl3d::EngineServices& services,
                              mgl3d::AnimatorHandle animator);
        virtual void on_exit(Runtime& runtime,
                             mgl3d::EngineServices& services,
                             mgl3d::AnimatorHandle animator);
        [[nodiscard]] virtual HeroLocomotionTelemetry update(Runtime& runtime,
                                                             const UpdateContext& ctx) = 0;
    };

    class PathDrivenSyncStrategy;
    class PathRunRootJumpSyncStrategy;

    [[nodiscard]] SyncStrategy& active_strategy() noexcept;
    [[nodiscard]] const SyncStrategy& active_strategy() const noexcept;

    Runtime runtime_;
    HeroLocomotionSyncMode mode_{HeroLocomotionSyncMode::PathRunRootJump};
    std::unique_ptr<SyncStrategy> path_driven_;
    std::unique_ptr<SyncStrategy> path_run_root_jump_;
    HeroLocomotionTelemetry last_;
};
