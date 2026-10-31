#pragma once

#include <mgl3d/mgl3d.hpp>

#include "crate_obstacle_system.hpp"
#include "hero_locomotion_controller.hpp"
#include "orbit_camera.hpp"
#include "particle_fx_controller.hpp"
#include "scene_loader.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

class HeroController {
public:
    struct ShurikenThrowRequest {
        mgl3d::Vec3 position{};
        mgl3d::Vec3 direction{1.0f, 0.0f, 0.0f};
        bool from_left_hand{false};
    };

    struct AnimationPanelState {
        bool available{false};
        int active_clip_index{0};
        std::size_t clip_count{0};
        float phase_time{0.0f};
        float normalized_time{0.0f};
        std::uint32_t loop_count{0};
        float duration{0.0f};
        bool playing{false};
        mgl3d::LoopMode loop_mode{mgl3d::LoopMode::Loop};
        float speed{1.0f};
    };

    void setup(SceneManifest& manifest, mgl3d::EngineServices& services);
    void teardown(mgl3d::EngineServices& services) noexcept;
    void reset_motion(CrateObstacleSystem& crates) noexcept;

    void update_motion(const mgl3d::FixedUpdateContext& ctx,
                       const mgl3d::InputSnapshot& snap,
                       SceneManifest& manifest,
                       mgl3d::EngineServices& services,
                       CrateObstacleSystem& crates,
                       OrbitCamera& camera);
    void update_animation_state(const mgl3d::FixedUpdateContext& ctx,
                                const mgl3d::InputSnapshot& snap,
                                SceneManifest& manifest,
                                mgl3d::EngineServices& services,
                                const CrateObstacleSystem& crates);
    void update_animation_shortcuts(const mgl3d::InputSnapshot& snap,
                                    SceneManifest& manifest,
                                    mgl3d::EngineServices& services,
                                    CrateObstacleSystem& crates);
    void update_post_animation_throw_collision(SceneManifest& manifest,
                                               mgl3d::EngineServices& services,
                                               CrateObstacleSystem& crates);
    void update_socket_particle(ParticleFxController& particles,
                                mgl3d::EngineServices& services) const;
    [[nodiscard]] bool consume_shuriken_throw(ShurikenThrowRequest& out) noexcept;

    [[nodiscard]] bool animation_panel_available(mgl3d::EngineServices& services) const;
    [[nodiscard]] AnimationPanelState animation_panel_state(mgl3d::EngineServices& services) const;
    void select_animation_clip(int clip_index, mgl3d::EngineServices& services);
    void seek_animation(float time, mgl3d::EngineServices& services);
    void toggle_animation_playback(mgl3d::EngineServices& services);
    void restart_animation(mgl3d::EngineServices& services);
    void set_animation_speed(float speed, mgl3d::EngineServices& services);
    void set_animation_loop_mode(mgl3d::LoopMode loop, mgl3d::EngineServices& services);
    void cross_fade_to_next_animation(mgl3d::EngineServices& services);

    [[nodiscard]] HeroLocomotionSyncMode locomotion_sync_mode() const noexcept;
    [[nodiscard]] std::string_view locomotion_sync_mode_name() const noexcept;
    [[nodiscard]] HeroLocomotionTelemetry locomotion_telemetry() const noexcept;
    void set_locomotion_sync_mode(HeroLocomotionSyncMode mode,
                                  mgl3d::EngineServices& services);

    [[nodiscard]] int controlled_entity_index() const noexcept { return controlled_entity_idx_; }
    [[nodiscard]] bool has_controlled_entity() const noexcept { return controlled_entity_idx_ >= 0; }
    [[nodiscard]] bool model_has_skin() const noexcept { return model_has_skin_; }
    [[nodiscard]] bool has_socket() const noexcept { return has_socket_; }
    [[nodiscard]] std::size_t clip_count() const noexcept { return anim_clips_.size(); }

private:
    enum class AnimState : std::uint8_t {
        Idle,
        Running,
        Jumping,
        Dropping,
        Throwing,
    };

    [[nodiscard]] int clip_index_by_name(std::string_view name) const;
    void fade_to_clip(int idx,
                      mgl3d::LoopMode loop,
                      float duration,
                      mgl3d::EngineServices& services);
    bool start_shuriken_throw(SceneManifest& manifest,
                              mgl3d::EngineServices& services);
    [[nodiscard]] bool apply_throw_collision_guard(SceneManifest& manifest,
                                     mgl3d::EngineServices& services,
                                     CrateObstacleSystem& crates,
                                     bool include_animated_bounds);
    [[nodiscard]] bool build_shuriken_throw_request(
        bool from_left_hand,
        SceneManifest& manifest,
        mgl3d::EngineServices& services,
        ShurikenThrowRequest& out) const;

    int primary_entity_idx_{-1};
    int controlled_entity_idx_{-1};

    HeroLocomotionController locomotion_;

    mgl3d::AnimatorHandle animator_{};
    std::vector<mgl3d::AnimClipHandle> anim_clips_;
    std::vector<std::string> anim_clip_names_;
    bool model_has_skin_{false};
    int active_clip_index_{0};
    bool anim_playing_{false};
    mgl3d::LoopMode anim_loop_{mgl3d::LoopMode::Loop};
    float anim_speed_{1.0f};

    AnimState hero_anim_state_{AnimState::Idle};
    int run_clip_index_{-1};
    int jump_clip_index_{-1};
    int running_jump_clip_index_{-1};
    int running_flip_clip_index_{-1};
    int jump_down_clip_index_{-1};
    int idle_clip_index_{-1};
    int frisbee_throw_right_clip_index_{-1};
    int frisbee_throw_left_clip_index_{-1};
    int active_throw_clip_index_{-1};
    int root_parent_node_index_{-1};

    mgl3d::SocketHandle socket_{};
    bool has_socket_{false};
    mgl3d::SocketHandle right_hand_socket_{};
    mgl3d::SocketHandle left_hand_socket_{};
    bool has_right_hand_socket_{false};
    bool has_left_hand_socket_{false};
    bool jump_flip_active_{false};
    bool next_throw_left_{false};
    bool active_throw_from_left_{false};
    bool throw_release_pending_{false};
    bool pending_throw_valid_{false};
    ShurikenThrowRequest pending_throw_{};
};
