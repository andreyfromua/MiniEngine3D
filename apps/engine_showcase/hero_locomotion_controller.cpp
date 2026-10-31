#include "hero_locomotion_controller.hpp"

#include <algorithm>
#include <cmath>

using namespace mgl3d;

namespace {

constexpr float k_yaw_plus_x = k_half_pi;
constexpr float k_yaw_minus_x = -k_half_pi;

struct LocomotionTuning final {
    static constexpr float move_speed = 6.0f;
    static constexpr float authored_run_speed = 6.0f;
    static constexpr float gravity = 16.0f;
    static constexpr float jump_impulse = 6.0f;
    static constexpr float air_bounce_impulse = jump_impulse * 1.25f;
    static constexpr float air_bounce_max_velocity = jump_impulse * 1.75f;
    static constexpr float root_standing_jump_takeoff_delay = 0.375f;
    static constexpr float root_running_jump_takeoff_delay = 0.16f;
    static constexpr float ledge_drop_min_height = 0.05f;
    static constexpr float drop_landing_epsilon = 0.01f;
    static constexpr float min_authored_drop_height = 0.001f;
    static constexpr float motion_ack_epsilon = 1e-5f;

    [[nodiscard]] static float jump_flight_time(float upward_velocity) noexcept {
        return (2.0f * std::max(0.0f, upward_velocity)) / gravity;
    }

    [[nodiscard]] static float jump_flight_time() noexcept {
        return jump_flight_time(jump_impulse);
    }

    [[nodiscard]] static float root_jump_takeoff_delay(int input_direction) noexcept {
        return input_direction == 0
            ? root_standing_jump_takeoff_delay
            : root_running_jump_takeoff_delay;
    }

    [[nodiscard]] static float jump_gameplay_speed(float speed, int direction) noexcept {
        return direction == 0 ? 0.0f : speed;
    }
};

[[nodiscard]] Mat4 local_transform_matrix(Vec3 t, Quat r, Vec3 s) noexcept {
    Mat4 m = quat_to_mat4(r);
    m.columns[0] = Vec4{m.columns[0].xyz() * s.x, 0.0f};
    m.columns[1] = Vec4{m.columns[1].xyz() * s.y, 0.0f};
    m.columns[2] = Vec4{m.columns[2].xyz() * s.z, 0.0f};
    m.columns[3] = Vec4{t.x, t.y, t.z, 1.0f};
    return m;
}

[[nodiscard]] Mat4 node_local_matrix(const ModelNode& node) noexcept {
    return local_transform_matrix(node.translation, node.rotation, node.scale);
}

[[nodiscard]] Mat4 node_model_matrix(const ModelResource& res, int node_index) noexcept {
    if (node_index < 0 || static_cast<std::size_t>(node_index) >= res.nodes.size()) {
        return Mat4::identity();
    }
    const ModelNode& node = res.nodes[static_cast<std::size_t>(node_index)];
    return node_model_matrix(res, node.parent_index) * node_local_matrix(node);
}

[[nodiscard]] Mat4 root_motion_parent_model_transform(
    const SceneEntityInstance& inst,
    EngineServices& services) noexcept
{
    const ModelResource* res = services.assets().model(inst.model_handle);
    if (!res || res->skins.empty() || res->skins[0].joints.empty()) {
        return Mat4::identity();
    }

    const std::uint32_t root_source_index = res->skins[0].joints[0].id.source_index;
    int root_node_index = -1;
    for (std::size_t i = 0; i < res->nodes.size(); ++i) {
        if (res->nodes[i].id.source_index == root_source_index) {
            root_node_index = static_cast<int>(i);
            break;
        }
    }
    if (root_node_index < 0) { return Mat4::identity(); }

    const int parent = res->nodes[static_cast<std::size_t>(root_node_index)].parent_index;
    return node_model_matrix(*res, parent);
}

[[nodiscard]] Vec3 actor_world_direction(const LocalTransform& actor,
                                         Vec3 model_direction) noexcept {
    return rotate(actor.rotation, model_direction * actor.scale);
}

[[nodiscard]] Vec3 actor_model_direction(const LocalTransform& actor,
                                         Vec3 world_direction) noexcept {
    Vec3 model = rotate(inverse(actor.rotation), world_direction);
    if (std::abs(actor.scale.x) > 1e-6f) { model.x /= actor.scale.x; }
    if (std::abs(actor.scale.y) > 1e-6f) { model.y /= actor.scale.y; }
    if (std::abs(actor.scale.z) > 1e-6f) { model.z /= actor.scale.z; }
    return model;
}

[[nodiscard]] float same_direction_component(float desired, float accepted) noexcept {
    if (std::abs(desired) <= LocomotionTuning::motion_ack_epsilon
            || std::abs(accepted) <= LocomotionTuning::motion_ack_epsilon
            || desired * accepted <= 0.0f) {
        return 0.0f;
    }
    return std::copysign(std::min(std::abs(desired), std::abs(accepted)), desired);
}

[[nodiscard]] Vec3 same_direction_components(Vec3 desired, Vec3 accepted) noexcept {
    return {
        same_direction_component(desired.x, accepted.x),
        same_direction_component(desired.y, accepted.y),
        same_direction_component(desired.z, accepted.z),
    };
}

[[nodiscard]] Vec3 root_translation_accepted_by_actor(
    const SceneEntityInstance& inst,
    EngineServices& services,
    const LocalTransform& actor,
    Vec3 accepted_world_delta,
    Vec3 desired_root_translation) noexcept {
    const Mat4 parent_to_model = root_motion_parent_model_transform(inst, services);
    const Vec3 desired_model =
        transform_direction(parent_to_model, desired_root_translation);
    const Vec3 accepted_model =
        actor_model_direction(actor, accepted_world_delta);
    const Vec3 acknowledged_model =
        same_direction_components(desired_model, accepted_model);
    return transform_direction(inverse(parent_to_model), acknowledged_model);
}

[[nodiscard]] int input_direction(const InputSnapshot& snap) noexcept {
    const int fwd = snap.key_held(KeyCode::Right) ? 1 : 0;
    const int bwd = snap.key_held(KeyCode::Left) ? 1 : 0;
    return fwd - bwd;
}

[[nodiscard]] float horizontal_distance(Vec3 a, Vec3 b) noexcept {
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

[[nodiscard]] float animation_speed_for(float actual_horizontal_speed) noexcept {
    if (actual_horizontal_speed <= 0.01f) { return 1.0f; }
    return clamp(actual_horizontal_speed / LocomotionTuning::authored_run_speed, 0.25f, 2.0f);
}

[[nodiscard]] float clamped_distance(PathSystem& paths, PathHandle path, float distance) noexcept {
    const float length = paths.path_length(path);
    if (length <= 0.0f) { return 0.0f; }
    return clamp(distance, 0.0f, length);
}

void pause_follower_if_needed(PathSystem& paths, FollowerHandle follower) noexcept {
    if (paths.follower_valid(follower) && paths.follower_playing(follower)) {
        paths.pause_follower(follower);
    }
}

class RootMotionCoordinator final {
public:
    struct DropMotionStep {
        bool root_motion_requested{false};
    };

    struct RootJumpRequest {
        RootMotionResult motion{};
        bool visual_active{false};
        bool animator_valid{false};
    };

    static void set_active(HeroLocomotionController::Runtime& runtime,
                           EngineServices& services,
                           AnimatorHandle animator,
                           bool active) noexcept;
    [[nodiscard]] static RootJumpRequest prepare_jump(
        HeroLocomotionController::Runtime& runtime,
        const HeroLocomotionController::UpdateContext& ctx,
        bool jump_started,
        HeroLocomotionTelemetry& out) noexcept;
    static void acknowledge_jump(
        const HeroLocomotionController::Runtime& runtime,
        const HeroLocomotionController::UpdateContext& ctx,
        const SceneEntityInstance& inst,
        const LocalTransform& actor,
        Vec3 old_position,
        const RootJumpRequest& request) noexcept;
    [[nodiscard]] static DropMotionStep apply_drop_motion(
        HeroLocomotionController::Runtime& runtime,
        const HeroLocomotionController::UpdateContext& ctx,
        const SceneEntityInstance& inst,
        LocalTransform& lt,
        float dt) noexcept;
};

void RootMotionCoordinator::set_active(HeroLocomotionController::Runtime& runtime,
                                       EngineServices& services,
                                       AnimatorHandle animator,
                                       bool active) noexcept {
    if (runtime.root_motion_active == active) { return; }

    auto& animators = services.animators();
    if (animators.animator_valid(animator)) {
        animators.set_root_motion_policy(
            animator, active ? RootMotionPolicy::RequestClamped : RootMotionPolicy::Ignore, 0);
        runtime.root_motion_active = active;
    } else {
        runtime.root_motion_active = false;
    }
}

class JumpPhysicsModel final {
public:
    static bool begin_jump_if_requested(HeroLocomotionController::Runtime& runtime,
                                        const InputSnapshot& snap,
                                        float path_distance,
                                        float path_speed,
                                        int direction,
                                        float takeoff_delay,
                                        float ground_base,
                                        HeroLocomotionTelemetry& out) noexcept;
    static bool apply_air_bounce_if_requested(HeroLocomotionController::Runtime& runtime,
                                              const InputSnapshot& snap,
                                              float path_distance,
                                              HeroLocomotionTelemetry& out) noexcept;
    static bool begin_drop_from_ledge(HeroLocomotionController::Runtime& runtime,
                                      float start_y,
                                      float target_ground,
                                      HeroLocomotionTelemetry& out) noexcept;
    static void integrate_vertical(HeroLocomotionController::Runtime& runtime,
                                   float dt) noexcept;
    static void land_on_ground(HeroLocomotionController::Runtime& runtime,
                               float ground) noexcept;
    [[nodiscard]] static float accelerated_drop_y(
        const HeroLocomotionController::Runtime& runtime) noexcept;
};

bool JumpPhysicsModel::begin_jump_if_requested(
    HeroLocomotionController::Runtime& runtime,
    const InputSnapshot& snap,
    float path_distance,
    float path_speed,
    int direction,
    float takeoff_delay,
    float ground_base,
    HeroLocomotionTelemetry& out) noexcept {
    if (!snap.key_pressed(KeyCode::Up) || !runtime.grounded || runtime.jump_active
            || runtime.drop_active) {
        return false;
    }

    runtime.jump_takeoff_delay_remaining = std::max(0.0f, takeoff_delay);
    runtime.vertical_velocity = runtime.jump_takeoff_delay_remaining > 0.0f
        ? 0.0f
        : LocomotionTuning::jump_impulse;
    runtime.vertical_offset = std::max(runtime.vertical_offset, 0.0f);
    runtime.grounded = false;
    runtime.jump_active = true;
    runtime.air_bounce_used = false;
    runtime.jump_elapsed = 0.0f;
    runtime.jump_flight_duration =
        LocomotionTuning::jump_flight_time(LocomotionTuning::jump_impulse);
    runtime.jump_path_start_distance = path_distance;
    runtime.jump_path_speed = path_speed;
    runtime.jump_ground_base = ground_base;
    runtime.jump_direction = direction != 0 ? direction : runtime.last_move_direction;
    if (runtime.jump_direction == 0) { runtime.jump_direction = 1; }
    out.jump_started = true;
    return true;
}

bool JumpPhysicsModel::apply_air_bounce_if_requested(
    HeroLocomotionController::Runtime& runtime,
    const InputSnapshot& snap,
    float path_distance,
    HeroLocomotionTelemetry& out) noexcept {
    if (!snap.key_pressed(KeyCode::Up)
            || !runtime.jump_active
            || runtime.grounded
            || runtime.drop_active
            || runtime.air_bounce_used
            || runtime.jump_takeoff_delay_remaining > 0.0f) {
        return false;
    }
    if (runtime.vertical_offset <= 0.02f && runtime.vertical_velocity <= 0.0f) {
        return false;
    }

    const float upward_velocity =
        std::max(runtime.vertical_velocity, 0.0f) + LocomotionTuning::air_bounce_impulse;
    runtime.vertical_velocity =
        std::min(upward_velocity, LocomotionTuning::air_bounce_max_velocity);
    runtime.vertical_offset = std::max(runtime.vertical_offset, 0.0f);
    runtime.jump_elapsed = 0.0f;
    runtime.jump_flight_duration =
        LocomotionTuning::jump_flight_time(runtime.vertical_velocity);
    runtime.jump_path_start_distance = path_distance;
    runtime.air_bounce_used = true;
    runtime.grounded = false;
    out.air_bounce_started = true;
    return true;
}

bool JumpPhysicsModel::begin_drop_from_ledge(
    HeroLocomotionController::Runtime& runtime,
    float start_y,
    float target_ground,
    HeroLocomotionTelemetry& out) noexcept {
    if (runtime.drop_active || runtime.jump_active || !runtime.grounded) {
        return false;
    }
    if (start_y <= target_ground + LocomotionTuning::ledge_drop_min_height) {
        return false;
    }

    runtime.drop_active = true;
    runtime.drop_landed = false;
    runtime.drop_elapsed = 0.0f;
    runtime.drop_start_y = start_y;
    runtime.drop_target_ground = target_ground;
    runtime.drop_height = start_y - target_ground;
    runtime.drop_motion_scale =
        runtime.drop_authored_height > LocomotionTuning::min_authored_drop_height
        ? runtime.drop_height / runtime.drop_authored_height
        : 1.0f;
    runtime.drop_motion_scale = std::max(runtime.drop_motion_scale, 0.0f);
    const float duration_scale = std::sqrt(std::max(runtime.drop_motion_scale, 0.05f));
    runtime.drop_duration = clamp(runtime.drop_base_duration * duration_scale, 0.2f, 3.0f);
    runtime.vertical_offset = 0.0f;
    runtime.vertical_velocity = 0.0f;
    runtime.jump_active = false;
    runtime.jump_elapsed = 0.0f;
    runtime.jump_takeoff_delay_remaining = 0.0f;
    runtime.jump_ground_base = target_ground;
    runtime.grounded = false;
    out.drop_started = true;
    return true;
}

void JumpPhysicsModel::integrate_vertical(HeroLocomotionController::Runtime& runtime,
                                          float dt) noexcept {
    if (!runtime.jump_active && runtime.grounded && runtime.vertical_offset <= 0.0f) {
        runtime.vertical_offset = 0.0f;
        runtime.vertical_velocity = 0.0f;
        runtime.jump_takeoff_delay_remaining = 0.0f;
        return;
    }

    if (runtime.jump_takeoff_delay_remaining > 0.0f) {
        const float held_dt = std::min(runtime.jump_takeoff_delay_remaining, dt);
        runtime.jump_takeoff_delay_remaining -= held_dt;
        runtime.jump_elapsed += held_dt;
        runtime.grounded = false;
        runtime.vertical_offset = std::max(runtime.vertical_offset, 0.0f);
        runtime.vertical_velocity = 0.0f;

        dt -= held_dt;
        if (runtime.jump_takeoff_delay_remaining > 0.0f || dt <= 0.0f) {
            return;
        }
        runtime.vertical_velocity = LocomotionTuning::jump_impulse;
    }

    runtime.vertical_velocity -= LocomotionTuning::gravity * dt;
    runtime.vertical_offset += runtime.vertical_velocity * dt;
    runtime.jump_elapsed += dt;
    runtime.grounded = false;

    if (runtime.vertical_offset <= 0.0f) {
        runtime.vertical_offset = 0.0f;
        runtime.vertical_velocity = 0.0f;
        runtime.jump_takeoff_delay_remaining = 0.0f;
        runtime.grounded = true;
        runtime.jump_active = false;
        runtime.air_bounce_used = false;
        runtime.jump_flight_duration = LocomotionTuning::jump_flight_time();
    }
}

void JumpPhysicsModel::land_on_ground(HeroLocomotionController::Runtime& runtime,
                                      float ground) noexcept {
    runtime.vertical_offset = 0.0f;
    runtime.vertical_velocity = 0.0f;
    runtime.jump_takeoff_delay_remaining = 0.0f;
    runtime.jump_ground_base = ground;
    runtime.drop_active = false;
    runtime.drop_landed = true;
    runtime.drop_start_y = ground;
    runtime.drop_target_ground = ground;
    runtime.drop_height = 0.0f;
    runtime.drop_motion_scale = 1.0f;
    runtime.grounded = true;
    runtime.jump_active = false;
    runtime.air_bounce_used = false;
    runtime.jump_flight_duration = LocomotionTuning::jump_flight_time();
}

float JumpPhysicsModel::accelerated_drop_y(
    const HeroLocomotionController::Runtime& runtime) noexcept {
    const float height = std::max(0.0f, runtime.drop_start_y - runtime.drop_target_ground);
    if (height <= LocomotionTuning::min_authored_drop_height) {
        return runtime.drop_target_ground;
    }

    const float duration = std::max(runtime.drop_duration, 0.1f);
    const float elapsed = clamp(runtime.drop_elapsed, 0.0f, duration);
    const float acceleration = (2.0f * height) / (duration * duration);
    const float y = runtime.drop_start_y - 0.5f * acceleration * elapsed * elapsed;
    return std::max(y, runtime.drop_target_ground);
}

RootMotionCoordinator::RootJumpRequest RootMotionCoordinator::prepare_jump(
    HeroLocomotionController::Runtime& runtime,
    const HeroLocomotionController::UpdateContext& ctx,
    bool jump_started,
    HeroLocomotionTelemetry& out) noexcept {
    if (jump_started || (runtime.jump_active && !runtime.root_motion_active)) {
        set_active(runtime, ctx.services, ctx.animator, true);
    }

    RootJumpRequest request;
    request.visual_active = runtime.root_motion_active
        && (runtime.jump_active || jump_started);
    auto& anim = ctx.services.animators();
    request.animator_valid = anim.animator_valid(ctx.animator);
    if (request.visual_active && request.animator_valid) {
        request.motion = anim.root_motion(ctx.animator);
        out.root_motion_requested = request.motion.has_request;
    }
    return request;
}

void RootMotionCoordinator::acknowledge_jump(
    const HeroLocomotionController::Runtime& runtime,
    const HeroLocomotionController::UpdateContext& ctx,
    const SceneEntityInstance& inst,
    const LocalTransform& actor,
    Vec3 old_position,
    const RootJumpRequest& request) noexcept {
    if (!request.visual_active || !request.motion.has_request || !request.animator_valid) {
        return;
    }

    RootMotionAck ack;
    ack.animator = ctx.animator;
    ack.tick_sequence = request.motion.tick_sequence;
    // The actor/collision body owns world movement. Normal root jumps keep
    // unaccepted authored offsets visible. The air-bounce flip is
    // physics-driven for translation, but its authored root rotation remains
    // visible so the character can flip forward.
    ack.achieved_translation = runtime.air_bounce_used
        ? request.motion.desired_translation
        : root_translation_accepted_by_actor(
            inst, ctx.services, actor, actor.translation - old_position,
            request.motion.desired_translation);
    ack.achieved_rotation = Quat::identity();
    ctx.services.animators().acknowledge_root_motion(ack);
}

RootMotionCoordinator::DropMotionStep RootMotionCoordinator::apply_drop_motion(
    HeroLocomotionController::Runtime& runtime,
    const HeroLocomotionController::UpdateContext& ctx,
    const SceneEntityInstance& inst,
    LocalTransform& lt,
    float dt) noexcept {
    DropMotionStep step;
    if (!runtime.drop_active) { return step; }

    runtime.drop_elapsed += dt;

    auto& anim = ctx.services.animators();
    const bool animator_valid = anim.animator_valid(ctx.animator);
    if (animator_valid) {
        if (!runtime.root_motion_active) {
            set_active(runtime, ctx.services, ctx.animator, true);
        } else {
            const RootMotionResult rm = anim.root_motion(ctx.animator);
            step.root_motion_requested = rm.has_request;
            if (rm.has_request) {
                const Mat4 parent_to_model =
                    root_motion_parent_model_transform(inst, ctx.services);
                const Vec3 model_delta =
                    transform_direction(parent_to_model, rm.desired_translation);
                const Vec3 world_delta = actor_world_direction(lt, model_delta);
                const float requested_y =
                    model_delta.y < 0.0f && !runtime.drop_landed
                        ? world_delta.y * runtime.drop_motion_scale
                        : 0.0f;
                Vec3 accepted_world_delta{world_delta.x, requested_y, 0.0f};
                if (requested_y < 0.0f) {
                    const float achieved_y = std::max(
                        requested_y, runtime.drop_target_ground - lt.translation.y);
                    accepted_world_delta.y = achieved_y;
                }
                lt.translation += accepted_world_delta;
                if (inst.move_along_x) { lt.translation.z = 0.0f; }

                RootMotionAck ack;
                ack.animator = ctx.animator;
                ack.tick_sequence = rm.tick_sequence;
                // Drop height is controlled by actor movement scaling. Consume
                // the full authored root channel so the rendered model ends
                // where the gameplay body has been moved, without a fade-out
                // correction.
                ack.achieved_translation = rm.desired_translation;
                ack.achieved_rotation = Quat::identity();
                anim.acknowledge_root_motion(ack);
            }
        }
    }

    const float physics_y = JumpPhysicsModel::accelerated_drop_y(runtime);
    if (physics_y < lt.translation.y) {
        lt.translation.y = physics_y;
    }

    if (lt.translation.y
            <= runtime.drop_target_ground + LocomotionTuning::drop_landing_epsilon) {
        lt.translation.y = runtime.drop_target_ground;
        runtime.drop_landed = true;
        runtime.grounded = true;
    } else {
        runtime.grounded = false;
    }

    if (runtime.drop_elapsed >= std::max(0.2f, runtime.drop_duration)) {
        JumpPhysicsModel::land_on_ground(runtime, runtime.drop_target_ground);
        lt.translation.y = runtime.drop_target_ground;
        set_active(runtime, ctx.services, ctx.animator, false);
    }
    return step;
}

class CameraFollowController final {
public:
    static void sync(HeroLocomotionController::Runtime& runtime,
                     OrbitCamera& camera,
                     Vec3 hero_pos) noexcept;
};

void CameraFollowController::sync(HeroLocomotionController::Runtime& runtime,
                                  OrbitCamera& camera,
                                  Vec3 hero_pos) noexcept {
    if (runtime.follow_valid) {
        camera.target = camera.target + (hero_pos - runtime.follow_prev);
    }
    runtime.follow_prev = hero_pos;
    runtime.follow_valid = true;
}

class TelemetryReporter final {
public:
    static void fill_common(HeroLocomotionController::Runtime& runtime,
                            HeroLocomotionTelemetry& out,
                            Vec3 old_pos,
                            Vec3 new_pos,
                            float dt) noexcept;
};

void TelemetryReporter::fill_common(HeroLocomotionController::Runtime& runtime,
                                    HeroLocomotionTelemetry& out,
                                    Vec3 old_pos,
                                    Vec3 new_pos,
                                    float dt) noexcept {
    out.valid = true;
    out.grounded = runtime.grounded;
    out.jump_active = runtime.jump_active;
    out.drop_active = runtime.drop_active;
    out.jump_elapsed = runtime.jump_elapsed;
    out.jump_flight_time = runtime.jump_flight_duration > 0.0f
        ? runtime.jump_flight_duration
        : LocomotionTuning::jump_flight_time();
    out.drop_elapsed = runtime.drop_elapsed;
    out.drop_duration = runtime.drop_duration;
    out.drop_height = runtime.drop_height;
    out.drop_motion_scale = runtime.drop_motion_scale;
    out.position = new_pos;
    const int probe_direction = runtime.jump_active
        ? runtime.jump_direction
        : runtime.last_move_direction;
    out.obstacle_probe_direction = probe_direction < 0 ? -1 : 1;
    out.actual_horizontal_speed = dt > 0.0f
        ? horizontal_distance(old_pos, new_pos) / dt
        : 0.0f;
    out.moving = out.actual_horizontal_speed > 0.01f && !out.blocked;
    out.animation_speed_scale = animation_speed_for(out.actual_horizontal_speed);
}

struct ControlledActorFrame final {
    SceneEntityInstance* inst{nullptr};
    LocalTransform transform{};
    Vec3 old_position{};
    bool has_follower{false};

    [[nodiscard]] bool valid() const noexcept { return inst != nullptr; }
};

class ControlledActorAccess final {
public:
    [[nodiscard]] static ControlledActorFrame load(
        HeroLocomotionController::Runtime& runtime,
        const HeroLocomotionController::UpdateContext& ctx) noexcept;
    static void commit_transform(HeroLocomotionController::Runtime& runtime,
                                 const HeroLocomotionController::UpdateContext& ctx,
                                 const ControlledActorFrame& actor) noexcept;
};

ControlledActorFrame ControlledActorAccess::load(
    HeroLocomotionController::Runtime& runtime,
    const HeroLocomotionController::UpdateContext& ctx) noexcept {
    ControlledActorFrame actor;
    if (runtime.controlled_entity_idx < 0) { return actor; }

    auto& scene = ctx.services.scene();
    auto& paths = ctx.services.paths();
    auto& inst = ctx.manifest.entities[static_cast<std::size_t>(runtime.controlled_entity_idx)];
    if (!scene.entity_valid(inst.entity_root)) { return actor; }

    actor.inst = &inst;
    actor.transform = scene.local_transform(inst.entity_root);
    actor.old_position = actor.transform.translation;
    actor.has_follower = paths.follower_valid(inst.follower)
        && paths.path_valid(inst.follower_path);
    return actor;
}

void ControlledActorAccess::commit_transform(
    HeroLocomotionController::Runtime& runtime,
    const HeroLocomotionController::UpdateContext& ctx,
    const ControlledActorFrame& actor) noexcept {
    if (!actor.valid()) { return; }
    ctx.services.scene().set_local_transform(actor.inst->entity_root, actor.transform);
    CameraFollowController::sync(runtime, ctx.camera, actor.transform.translation);
}

}  // namespace

void HeroLocomotionController::SyncStrategy::on_enter(Runtime&,
                                                      EngineServices&,
                                                      AnimatorHandle) {}

void HeroLocomotionController::SyncStrategy::on_exit(Runtime&,
                                                     EngineServices&,
                                                     AnimatorHandle) {}

class HeroLocomotionController::PathDrivenSyncStrategy final
    : public HeroLocomotionController::SyncStrategy {
public:
    [[nodiscard]] HeroLocomotionSyncMode mode() const noexcept override {
        return HeroLocomotionSyncMode::PathDriven;
    }

    [[nodiscard]] std::string_view name() const noexcept override {
        return "Path-driven";
    }

    void on_enter(Runtime& runtime, EngineServices& services, AnimatorHandle animator) override {
        RootMotionCoordinator::set_active(runtime, services, animator, false);
    }

    [[nodiscard]] HeroLocomotionTelemetry update(Runtime& runtime,
                                                 const UpdateContext& ctx) override {
        HeroLocomotionTelemetry out;

        auto& paths = ctx.services.paths();
        ControlledActorFrame actor = ControlledActorAccess::load(runtime, ctx);
        if (!actor.valid()) { return out; }
        auto& inst = *actor.inst;
        LocalTransform& lt = actor.transform;
        const Vec3 old_pos = actor.old_position;
        const bool has_follower = actor.has_follower;

        const float dt = static_cast<float>(ctx.fixed.delta_seconds);
        const int direction = input_direction(ctx.input);
        if (direction != 0) { runtime.last_move_direction = direction; }

        float current_world_y = lt.translation.y;

        if (has_follower) {
            pause_follower_if_needed(paths, inst.follower);
            const float current_distance = paths.follower_distance(inst.follower);
            const PathSample current_sample =
                paths.sample_by_distance(inst.follower_path, current_distance);
            const float current_ground = std::max(current_sample.position.y, 0.0f);
            const bool was_jump_active = runtime.jump_active;
            (void)JumpPhysicsModel::apply_air_bounce_if_requested(
                runtime, ctx.input, current_distance, out);
            JumpPhysicsModel::begin_jump_if_requested(
                runtime, ctx.input, current_distance, inst.follower_speed,
                direction, 0.0f, current_ground, out);
            JumpPhysicsModel::integrate_vertical(runtime, dt);

            float next_distance = current_distance;
            if (was_jump_active || out.jump_started || runtime.jump_active) {
                const float phase_time =
                    std::min(runtime.jump_elapsed, runtime.jump_flight_duration);
                next_distance = runtime.jump_path_start_distance
                    + static_cast<float>(runtime.jump_direction)
                    * runtime.jump_path_speed
                    * phase_time;
            } else if (direction != 0) {
                next_distance = current_distance
                    + static_cast<float>(direction) * inst.follower_speed * dt;
            }
            next_distance = clamped_distance(paths, inst.follower_path, next_distance);
            paths.seek_follower(inst.follower, next_distance);

            const PathSample sample = paths.sample_by_distance(inst.follower_path, next_distance);
            const float base_ground = std::max(sample.position.y, 0.0f);
            lt.translation = sample.position;
            lt.translation.y = base_ground + runtime.vertical_offset;
            current_world_y = lt.translation.y;
        } else if (inst.move_along_x) {
            ctx.crates.set_blocked(false);
            const int probe_direction = direction != 0
                ? direction
                : (runtime.last_move_direction != 0 ? runtime.last_move_direction : 1);
            const CrateObstacleSystem::GroundProbeSet current_probes =
                ctx.crates.ground_probes_at(lt.translation.x, probe_direction, current_world_y);
            const float current_ground = current_probes.support_ground;
            (void)JumpPhysicsModel::apply_air_bounce_if_requested(
                runtime, ctx.input, 0.0f, out);
            JumpPhysicsModel::begin_jump_if_requested(
                runtime, ctx.input, 0.0f, LocomotionTuning::move_speed,
                direction, 0.0f, current_ground, out);

            if (direction != 0) {
                const float step =
                    static_cast<float>(direction) * LocomotionTuning::move_speed * dt;
                const float new_x = lt.translation.x + step;
                if (ctx.crates.blocks_at(new_x, current_world_y)) {
                    ctx.crates.set_blocked(true);
                    out.blocked = true;
                } else {
                    lt.translation.x = new_x;
                }
                lt.rotation = quat_from_axis_angle(Vec3{0.0f, 1.0f, 0.0f},
                    direction > 0 ? k_yaw_plus_x : k_yaw_minus_x);
            }
            lt.translation.z = 0.0f;

            const CrateObstacleSystem::GroundProbeSet next_probes =
                ctx.crates.ground_probes_at(lt.translation.x, probe_direction, current_world_y);
            const float next_support_ground = next_probes.support_ground;
            const float next_leading_ground = next_probes.leading_ground;
            const float next_ground = runtime.jump_active
                ? runtime.jump_ground_base
                : next_support_ground;
            if (!runtime.jump_active && !runtime.drop_active && runtime.grounded
                    && current_ground
                        > next_leading_ground + LocomotionTuning::ledge_drop_min_height) {
                (void)JumpPhysicsModel::begin_drop_from_ledge(
                    runtime, current_world_y, next_leading_ground, out);
            }

            if (runtime.drop_active) {
                const RootMotionCoordinator::DropMotionStep drop =
                    RootMotionCoordinator::apply_drop_motion(runtime, ctx, inst, lt, dt);
                out.root_motion_requested =
                    out.root_motion_requested || drop.root_motion_requested;
            } else {
                const float ground = runtime.jump_active
                    ? runtime.jump_ground_base
                    : next_ground;
                JumpPhysicsModel::integrate_vertical(runtime, dt);
                lt.translation.y = ground + runtime.vertical_offset;

                const float landing_ground = ctx.crates.landing_ground_at(
                    lt.translation.x, current_world_y, lt.translation.y);
                if (landing_ground > ground) {
                    JumpPhysicsModel::land_on_ground(runtime, landing_ground);
                    lt.translation.y = landing_ground;
                }
            }
        } else {
            pause_follower_if_needed(paths, inst.follower);
            (void)JumpPhysicsModel::apply_air_bounce_if_requested(
                runtime, ctx.input, 0.0f, out);
            JumpPhysicsModel::begin_jump_if_requested(
                runtime, ctx.input, 0.0f, 0.0f,
                direction, 0.0f, std::max(0.0f, lt.translation.y), out);
            JumpPhysicsModel::integrate_vertical(runtime, dt);
            lt.translation.y = std::max(0.0f, lt.translation.y) + runtime.vertical_offset;
        }

        ControlledActorAccess::commit_transform(runtime, ctx, actor);
        TelemetryReporter::fill_common(runtime, out, old_pos, lt.translation, dt);
        out.blocked = out.blocked || ctx.crates.blocked();
        out.moving = out.actual_horizontal_speed > 0.01f && !out.blocked;
        return out;
    }
};

class HeroLocomotionController::PathRunRootJumpSyncStrategy final
    : public HeroLocomotionController::SyncStrategy {
public:
    [[nodiscard]] HeroLocomotionSyncMode mode() const noexcept override {
        return HeroLocomotionSyncMode::PathRunRootJump;
    }

    [[nodiscard]] std::string_view name() const noexcept override {
        return "Path run + root jump";
    }

    void on_enter(Runtime& runtime, EngineServices& services, AnimatorHandle animator) override {
        RootMotionCoordinator::set_active(runtime, services, animator, false);
    }

    void on_exit(Runtime& runtime, EngineServices& services, AnimatorHandle animator) override {
        RootMotionCoordinator::set_active(runtime, services, animator, false);
    }

    [[nodiscard]] HeroLocomotionTelemetry update(Runtime& runtime,
                                                 const UpdateContext& ctx) override {
        HeroLocomotionTelemetry out;

        auto& paths = ctx.services.paths();
        ControlledActorFrame actor = ControlledActorAccess::load(runtime, ctx);
        if (!actor.valid()) { return out; }
        auto& inst = *actor.inst;
        LocalTransform& lt = actor.transform;
        const Vec3 old_pos = actor.old_position;
        const bool has_follower = actor.has_follower;

        const float dt = static_cast<float>(ctx.fixed.delta_seconds);
        const int direction = input_direction(ctx.input);
        if (direction != 0) { runtime.last_move_direction = direction; }
        const int intended_direction = direction != 0
            ? direction
            : (runtime.last_move_direction != 0 ? runtime.last_move_direction : 1);

        RootMotionCoordinator::RootJumpRequest root_jump;
        float current_world_y = lt.translation.y;
        bool landed_after_root_jump = false;

        if (has_follower) {
            pause_follower_if_needed(paths, inst.follower);
            const float current_distance = paths.follower_distance(inst.follower);
            const PathSample current_sample =
                paths.sample_by_distance(inst.follower_path, current_distance);
            const float current_ground = std::max(current_sample.position.y, 0.0f);
            const bool was_jump_active = runtime.jump_active;
            (void)JumpPhysicsModel::apply_air_bounce_if_requested(
                runtime, ctx.input, current_distance, out);
            const bool jump_started = JumpPhysicsModel::begin_jump_if_requested(
                runtime, ctx.input, current_distance,
                LocomotionTuning::jump_gameplay_speed(inst.follower_speed, direction),
                intended_direction, LocomotionTuning::root_jump_takeoff_delay(direction),
                current_ground, out);
            root_jump = RootMotionCoordinator::prepare_jump(runtime, ctx, jump_started, out);
            JumpPhysicsModel::integrate_vertical(runtime, dt);

            float next_distance = current_distance;
            if (runtime.jump_active && runtime.jump_path_speed > 0.0f) {
                next_distance += static_cast<float>(runtime.jump_direction)
                    * runtime.jump_path_speed * dt;
            } else if (direction != 0) {
                next_distance += static_cast<float>(direction) * inst.follower_speed * dt;
            }
            next_distance = clamped_distance(paths, inst.follower_path, next_distance);
            paths.seek_follower(inst.follower, next_distance);

            const PathSample sample = paths.sample_by_distance(inst.follower_path, next_distance);
            const float base_ground = std::max(sample.position.y, 0.0f);
            lt.translation = sample.position;
            lt.translation.y = base_ground + runtime.vertical_offset;

            landed_after_root_jump = was_jump_active && !runtime.jump_active && runtime.grounded;
        } else if (inst.move_along_x) {
            ctx.crates.set_blocked(false);
            const CrateObstacleSystem::GroundProbeSet current_probes =
                ctx.crates.ground_probes_at(lt.translation.x, intended_direction, current_world_y);
            const float current_ground = current_probes.support_ground;
            const bool was_jump_active = runtime.jump_active;
            (void)JumpPhysicsModel::apply_air_bounce_if_requested(
                runtime, ctx.input, 0.0f, out);
            const bool jump_started = JumpPhysicsModel::begin_jump_if_requested(
                runtime, ctx.input, 0.0f,
                LocomotionTuning::jump_gameplay_speed(LocomotionTuning::move_speed, direction),
                intended_direction, LocomotionTuning::root_jump_takeoff_delay(direction),
                current_ground, out);
            root_jump = RootMotionCoordinator::prepare_jump(runtime, ctx, jump_started, out);

            const int gameplay_direction =
                runtime.jump_active && runtime.jump_path_speed > 0.0f
                    ? runtime.jump_direction
                    : direction;
            const float gameplay_speed =
                runtime.jump_active && runtime.jump_path_speed > 0.0f
                    ? runtime.jump_path_speed
                    : LocomotionTuning::move_speed;

            if (gameplay_direction != 0) {
                const float signed_step =
                    gameplay_speed * dt * static_cast<float>(gameplay_direction);
                const float new_x = lt.translation.x + signed_step;
                if (ctx.crates.blocks_at(new_x, current_world_y)) {
                    ctx.crates.set_blocked(true);
                    out.blocked = true;
                } else {
                    lt.translation.x = new_x;
                }
                lt.rotation = quat_from_axis_angle(Vec3{0.0f, 1.0f, 0.0f},
                    gameplay_direction > 0 ? k_yaw_plus_x : k_yaw_minus_x);
            }
            lt.translation.z = 0.0f;

            const int probe_direction = gameplay_direction != 0
                ? gameplay_direction
                : intended_direction;
            const CrateObstacleSystem::GroundProbeSet next_probes =
                ctx.crates.ground_probes_at(lt.translation.x, probe_direction, current_world_y);
            const float next_support_ground = next_probes.support_ground;
            const float next_leading_ground = next_probes.leading_ground;
            const float next_ground = runtime.jump_active
                ? runtime.jump_ground_base
                : next_support_ground;
            if (!runtime.jump_active && !runtime.drop_active && runtime.grounded
                    && current_ground
                        > next_leading_ground + LocomotionTuning::ledge_drop_min_height) {
                (void)JumpPhysicsModel::begin_drop_from_ledge(
                    runtime, current_world_y, next_leading_ground, out);
            }

            if (runtime.drop_active) {
                const RootMotionCoordinator::DropMotionStep drop =
                    RootMotionCoordinator::apply_drop_motion(runtime, ctx, inst, lt, dt);
                out.root_motion_requested =
                    out.root_motion_requested || drop.root_motion_requested;
            } else {
                const float ground = runtime.jump_active
                    ? runtime.jump_ground_base
                    : next_ground;
                JumpPhysicsModel::integrate_vertical(runtime, dt);
                lt.translation.y = ground + runtime.vertical_offset;

                const float landing_ground = ctx.crates.landing_ground_at(
                    lt.translation.x, current_world_y, lt.translation.y);
                if (landing_ground > ground) {
                    JumpPhysicsModel::land_on_ground(runtime, landing_ground);
                    lt.translation.y = landing_ground;
                }
            }

            landed_after_root_jump = was_jump_active && !runtime.jump_active && runtime.grounded;
        } else {
            pause_follower_if_needed(paths, inst.follower);
            const bool was_jump_active = runtime.jump_active;
            (void)JumpPhysicsModel::apply_air_bounce_if_requested(
                runtime, ctx.input, 0.0f, out);
            const bool jump_started = JumpPhysicsModel::begin_jump_if_requested(
                runtime, ctx.input, 0.0f, 0.0f,
                intended_direction, LocomotionTuning::root_jump_takeoff_delay(direction),
                std::max(0.0f, lt.translation.y), out);
            root_jump = RootMotionCoordinator::prepare_jump(runtime, ctx, jump_started, out);
            JumpPhysicsModel::integrate_vertical(runtime, dt);
            lt.translation.y = std::max(0.0f, lt.translation.y) + runtime.vertical_offset;

            landed_after_root_jump = was_jump_active && !runtime.jump_active && runtime.grounded;
        }

        ControlledActorAccess::commit_transform(runtime, ctx, actor);
        RootMotionCoordinator::acknowledge_jump(runtime, ctx, inst, lt, old_pos, root_jump);
        if (landed_after_root_jump) {
            RootMotionCoordinator::set_active(runtime, ctx.services, ctx.animator, false);
        }
        TelemetryReporter::fill_common(runtime, out, old_pos, lt.translation, dt);
        if (root_jump.visual_active) {
            out.root_motion_requested = out.root_motion_requested && root_jump.visual_active;
        }
        out.blocked = out.blocked || ctx.crates.blocked();
        out.moving = out.actual_horizontal_speed > 0.01f && !out.blocked;
        if (root_jump.visual_active || out.jump_started) {
            out.animation_speed_scale = 1.0f;
        }
        return out;
    }
};

HeroLocomotionController::HeroLocomotionController()
    : path_driven_(std::make_unique<PathDrivenSyncStrategy>())
    , path_run_root_jump_(std::make_unique<PathRunRootJumpSyncStrategy>()) {}

HeroLocomotionController::~HeroLocomotionController() = default;

void HeroLocomotionController::set_controlled_entity(int entity_index,
                                                     EngineServices& services,
                                                     AnimatorHandle animator) {
    runtime_.controlled_entity_idx = entity_index;
    active_strategy().on_enter(runtime_, services, animator);
}

void HeroLocomotionController::reset(CrateObstacleSystem& crates) noexcept {
    runtime_.follow_valid = false;
    runtime_.vertical_offset = 0.0f;
    runtime_.vertical_velocity = 0.0f;
    runtime_.grounded = true;
    runtime_.jump_active = false;
    runtime_.air_bounce_used = false;
    runtime_.jump_elapsed = 0.0f;
    runtime_.jump_flight_duration = LocomotionTuning::jump_flight_time();
    runtime_.jump_takeoff_delay_remaining = 0.0f;
    runtime_.jump_ground_base = 0.0f;
    runtime_.jump_path_start_distance = 0.0f;
    runtime_.jump_path_speed = 0.0f;
    runtime_.jump_direction = 1;
    runtime_.last_move_direction = 1;
    runtime_.drop_active = false;
    runtime_.drop_landed = false;
    runtime_.drop_elapsed = 0.0f;
    runtime_.drop_duration = runtime_.drop_base_duration;
    runtime_.drop_height = 0.0f;
    runtime_.drop_motion_scale = 1.0f;
    runtime_.drop_start_y = 0.0f;
    runtime_.drop_target_ground = 0.0f;
    runtime_.root_motion_active = false;
    last_ = {};
    crates.set_blocked(false);
}

void HeroLocomotionController::shutdown(EngineServices& services,
                                        AnimatorHandle animator) noexcept {
    active_strategy().on_exit(runtime_, services, animator);
}

void HeroLocomotionController::set_mode(HeroLocomotionSyncMode mode,
                                        EngineServices& services,
                                        AnimatorHandle animator) {
    if (mode_ == mode) { return; }
    active_strategy().on_exit(runtime_, services, animator);
    mode_ = mode;
    active_strategy().on_enter(runtime_, services, animator);
}

void HeroLocomotionController::set_drop_profile(float seconds, float authored_height) noexcept {
    runtime_.drop_base_duration = clamp(seconds, 0.2f, 3.0f);
    runtime_.drop_duration = runtime_.drop_base_duration;
    runtime_.drop_authored_height = authored_height > LocomotionTuning::min_authored_drop_height
        ? authored_height
        : runtime_.drop_authored_height;
}

void HeroLocomotionController::sync_follow_anchor(Vec3 hero_position) noexcept {
    runtime_.follow_prev = hero_position;
    runtime_.follow_valid = true;
}

std::string_view HeroLocomotionController::mode_name() const noexcept {
    return active_strategy().name();
}

HeroLocomotionTelemetry HeroLocomotionController::update(const UpdateContext& ctx) {
    last_ = active_strategy().update(runtime_, ctx);
    return last_;
}

HeroLocomotionController::SyncStrategy&
HeroLocomotionController::active_strategy() noexcept {
    return mode_ == HeroLocomotionSyncMode::PathRunRootJump
        ? *path_run_root_jump_
        : *path_driven_;
}

const HeroLocomotionController::SyncStrategy&
HeroLocomotionController::active_strategy() const noexcept {
    return mode_ == HeroLocomotionSyncMode::PathRunRootJump
        ? *path_run_root_jump_
        : *path_driven_;
}
