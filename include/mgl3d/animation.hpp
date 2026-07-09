#pragma once

// ============================================================
// mgl3d/animation.hpp — Public animation system surface (E4)
//
// Covers §11 (skeletal and node-transform animation).
// All types are engine-owned values, typed generation handles,
// and opaque service classes.  No third-party sampler or
// skeleton-library types appear here.
// ============================================================

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <mgl3d/asset.hpp>
#include <mgl3d/export.hpp>
#include <mgl3d/handle.hpp>
#include <mgl3d/math.hpp>

namespace mgl3d {

// ============================================================
// Typed handles  (§6.4)
// ============================================================

struct SkeletonTag {};
using SkeletonHandle = Handle<SkeletonTag>;

struct AnimClipTag {};
using AnimClipHandle = Handle<AnimClipTag>;

struct TransClipTag {};
using TransClipHandle = Handle<TransClipTag>;

struct AnimatorTag {};
using AnimatorHandle = Handle<AnimatorTag>;

struct SocketTag {};
using SocketHandle = Handle<SocketTag>;

// ============================================================
// Playback policy enums  (§11.2, §11.4, §11.5)
// ============================================================

enum class LoopMode : std::uint8_t {
    Once,
    Loop,
    PingPong,
};

enum class RootMotionPolicy : std::uint8_t {
    Ignore,
    AnalyzeOnly,
    ControllerOwned,
    RequestClamped,
};

enum class AnimatorState : std::uint8_t {
    Idle,
    Playing,
    Paused,
    CrossFading,
};

// ============================================================
// Palette layout  (§11.3)
//
// 48 bytes per joint: three vec4 rows of the skinning matrix.
// The shader reconstructs the 4th row as (0,0,0,1).
// Layout matches the std140 uniform buffer contract.
// ============================================================

struct JointPaletteEntry {
    Vec4 row0{1.0f, 0.0f, 0.0f, 0.0f};
    Vec4 row1{0.0f, 1.0f, 0.0f, 0.0f};
    Vec4 row2{0.0f, 0.0f, 1.0f, 0.0f};
};
static_assert(sizeof(JointPaletteEntry) == 48,
              "JointPaletteEntry must be exactly 48 bytes for std140 compliance");

// ============================================================
// Local joint transform (§11.1)
// ============================================================

struct JointTransform {
    Vec3 translation{};
    Quat rotation{};
    Vec3 scale{1.0f, 1.0f, 1.0f};
};

// ============================================================
// Playback phase query  (§11.8)
// ============================================================

struct AnimatorPhase {
    float         time{0.0f};        // seconds from clip start
    float         normalized{0.0f};  // [0, 1]
    std::uint32_t loop_count{0};
};

// ============================================================
// Playback requests  (§11.8)
// ============================================================

struct PlaybackRequest {
    AnimClipHandle clip;
    LoopMode       loop_mode{LoopMode::Loop};
    float          speed{1.0f};
    float          start_time{0.0f};
};

struct CrossFadeRequest {
    AnimClipHandle target_clip;
    float          fade_duration{0.3f};
    LoopMode       loop_mode{LoopMode::Loop};
    float          speed{1.0f};
};

// ============================================================
// Root motion  (§11.5)
// ============================================================

struct RootMotionResult {
    Vec3          desired_translation{};
    Quat          desired_rotation{Quat::identity()};
    Vec3          achieved_translation{};
    Quat          achieved_rotation{Quat::identity()};
    Vec3          rejected_translation{};
    Quat          rejected_rotation{Quat::identity()};
    bool          has_request{false};
    std::uint32_t tick_sequence{0};
};

struct RootMotionAck {
    AnimatorHandle animator;
    std::uint32_t  tick_sequence{0};
    Vec3           achieved_translation{};
    Quat           achieved_rotation{Quat::identity()};
};

// ============================================================
// Events  (§11.5)
// ============================================================

struct AnimEventMarker {
    std::string marker_id;
    float       time{0.0f};
};

struct AnimEvent {
    std::string   marker_id;
    float         time{0.0f};
    std::uint32_t loop_count{0};
};

// ============================================================
// Locomotion blend descriptor  (§11.4)
// ============================================================

struct LocomotionBlend {
    AnimClipHandle idle_clip;
    AnimClipHandle walk_clip;
    AnimClipHandle run_clip;
    float          walk_speed{1.0f};   // reference speed for walk clip (units/sec)
    float          run_speed{3.0f};    // reference speed for run clip
};

// ============================================================
// Socket attachment  (§11.7)
// ============================================================

struct SocketDesc {
    AnimatorHandle animator;
    std::uint32_t  joint_index{0};
    Mat4           local_offset{Mat4::identity()};
    std::string    semantic_id;
};

// ============================================================
// AnimatorSystem  (§11)
// ============================================================

class MGL3D_API AnimatorSystem final {
public:
    AnimatorSystem();
    ~AnimatorSystem();

    AnimatorSystem(const AnimatorSystem&)            = delete;
    AnimatorSystem& operator=(const AnimatorSystem&) = delete;

    void shutdown() noexcept;

    // -- Resource registration  (§11.1) --------------------------------

    // Register a skeleton from a loaded ModelSkin.
    [[nodiscard]] SkeletonHandle register_skeleton(const ModelSkin& skin);

    // Register a skeletal clip for a given skeleton.
    [[nodiscard]] AnimClipHandle register_anim_clip(
        const ModelAnimClip& clip,
        SkeletonHandle        skeleton);

    // Register a node-transform clip.
    [[nodiscard]] TransClipHandle register_transform_clip(
        const ModelTransformClip& clip);

    // -- Skeleton / clip metadata  (§11.1) -----------------------------

    [[nodiscard]] float         clip_duration(AnimClipHandle clip)          const noexcept;
    [[nodiscard]] float         transform_clip_duration(TransClipHandle clip) const noexcept;
    [[nodiscard]] std::uint32_t skeleton_joint_count(SkeletonHandle skel)   const noexcept;

    // Hardware / spec joint-palette capacity (§11.3).
    [[nodiscard]] std::uint32_t max_joint_palette_size() const noexcept;

    // -- Skeletal animator lifecycle  (§11.8) --------------------------

    [[nodiscard]] AnimatorHandle create_animator(SkeletonHandle skeleton);
    void         destroy_animator(AnimatorHandle handle) noexcept;
    [[nodiscard]] bool animator_valid(AnimatorHandle handle) const noexcept;

    // -- Playback control  (§11.8) -------------------------------------

    void play(AnimatorHandle handle, const PlaybackRequest& req);
    void stop(AnimatorHandle handle)                    noexcept;
    void pause(AnimatorHandle handle)                   noexcept;
    void resume(AnimatorHandle handle)                  noexcept;
    void restart(AnimatorHandle handle)                 noexcept;
    void seek(AnimatorHandle handle, float time_seconds) noexcept;
    void seek_normalized(AnimatorHandle handle, float t) noexcept;
    void set_speed(AnimatorHandle handle, float speed)  noexcept;
    void cross_fade(AnimatorHandle handle, const CrossFadeRequest& req);

    // -- Locomotion blend  (§11.4) -------------------------------------

    void set_locomotion_blend(AnimatorHandle handle, const LocomotionBlend& blend);
    void set_locomotion_speed(AnimatorHandle handle, float units_per_second) noexcept;

    // -- State queries  (§11.8) ----------------------------------------

    [[nodiscard]] AnimatorState  state(AnimatorHandle handle)        const noexcept;
    [[nodiscard]] AnimatorPhase  phase(AnimatorHandle handle)        const noexcept;
    [[nodiscard]] AnimClipHandle current_clip(AnimatorHandle handle) const noexcept;

    // -- Root motion  (§11.5) ------------------------------------------

    void set_root_motion_policy(AnimatorHandle handle,
                                RootMotionPolicy policy,
                                std::uint32_t root_joint_index = 0) noexcept;
    void acknowledge_root_motion(const RootMotionAck& ack) noexcept;
    [[nodiscard]] RootMotionResult root_motion(AnimatorHandle handle) const noexcept;

    // -- Joint queries and sockets  (§11.7) ----------------------------

    [[nodiscard]] std::uint32_t joint_count(AnimatorHandle handle) const noexcept;
    [[nodiscard]] bool find_joint(AnimatorHandle handle,
                                  std::string_view name,
                                  std::uint32_t&   out_index) const noexcept;
    [[nodiscard]] JointTransform joint_local_transform(
        AnimatorHandle handle, std::uint32_t joint_index) const noexcept;
    [[nodiscard]] JointTransform joint_world_transform(
        AnimatorHandle handle, std::uint32_t joint_index) const noexcept;

    // -- Palette access for renderer  (§11.3) --------------------------

    [[nodiscard]] const JointPaletteEntry* joint_palette(AnimatorHandle handle) const noexcept;
    [[nodiscard]] std::uint32_t            joint_palette_count(AnimatorHandle handle) const noexcept;

    // -- Socket attachments  (§11.7) -----------------------------------

    [[nodiscard]] SocketHandle create_socket(const SocketDesc& desc);
    void         destroy_socket(SocketHandle handle) noexcept;
    [[nodiscard]] bool socket_valid(SocketHandle handle) const noexcept;
    [[nodiscard]] Mat4 socket_world_transform(SocketHandle handle) const noexcept;

    // -- Transform animator  (§11.6) -----------------------------------

    [[nodiscard]] AnimatorHandle create_transform_animator();
    void play_transform(AnimatorHandle handle,
                        TransClipHandle clip,
                        LoopMode        loop  = LoopMode::Loop,
                        float           speed = 1.0f);
    void stop_transform(AnimatorHandle handle)  noexcept;
    void seek_transform(AnimatorHandle handle, float time_seconds) noexcept;
    [[nodiscard]] AnimatorPhase transform_phase(AnimatorHandle handle) const noexcept;

    // -- Event drain  (§11.5) ------------------------------------------

    // Returns and clears all events fired since the last drain.
    [[nodiscard]] std::vector<AnimEvent> drain_events(AnimatorHandle handle);

    // -- Fixed-step and presentation updates  (§6.3, §11.3) -----------

    // Advance all animators by fixed_dt seconds (called at fixed-tick boundary).
    void update(float fixed_dt);

    // Blend between previous and current fixed poses for rendering.
    // alpha in [0, 1]: 0 = previous tick, 1 = current tick.
    void update_presentation(float alpha);

    struct Impl;
private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace mgl3d
