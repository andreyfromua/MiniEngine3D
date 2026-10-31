#include "hero_controller.hpp"

#include "actor_bounds.hpp"

#include <algorithm>
#include <cmath>

using namespace mgl3d;

namespace {

constexpr float k_throw_release_frame = 25.0f;
constexpr float k_throw_authored_fps = 30.0f;
constexpr float k_throw_release_time_seconds = k_throw_release_frame / k_throw_authored_fps;
constexpr float k_throw_collision_extra_half_x = 0.22f;
constexpr float k_throw_animated_bounds_broadphase_extra_half_x = 1.20f;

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

[[nodiscard]] int root_joint_node_index(const ModelResource& res,
                                        std::size_t skin_index = 0U) noexcept;

[[nodiscard]] int root_joint_parent_node_index(const ModelResource& res,
                                               std::size_t skin_index = 0U) noexcept {
    const int root_node_index = root_joint_node_index(res, skin_index);
    if (root_node_index < 0) { return -1; }
    return res.nodes[static_cast<std::size_t>(root_node_index)].parent_index;
}

[[nodiscard]] int root_joint_node_index(const ModelResource& res,
                                        std::size_t skin_index) noexcept {
    if (res.skins.empty()) { return -1; }
    skin_index = std::min(skin_index, res.skins.size() - 1U);
    if (res.skins[skin_index].joints.empty()) { return -1; }

    const std::uint32_t root_source_index =
        res.skins[skin_index].joints[0].id.source_index;
    for (std::size_t i = 0; i < res.nodes.size(); ++i) {
        if (res.nodes[i].id.source_index == root_source_index) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

[[nodiscard]] Mat4 root_motion_parent_model_transform(
    const ModelResource& res,
    const ModelAnimClip& clip) noexcept {
    const std::size_t skin_index = clip.skin_index < res.skins.size()
        ? static_cast<std::size_t>(clip.skin_index)
        : 0U;
    if (res.skins.empty() || res.skins[skin_index].joints.empty()) {
        return Mat4::identity();
    }

    return node_model_matrix(res, root_joint_parent_node_index(res, skin_index));
}

[[nodiscard]] Vec3 matrix_translation(const Mat4& m) noexcept {
    return {m.columns[3].x, m.columns[3].y, m.columns[3].z};
}

[[nodiscard]] Vec3 horizontal_forward(const LocalTransform& actor,
                                      bool prefer_x_axis) noexcept {
    Vec3 forward = rotate(actor.rotation, Vec3::forward());
    forward.y = 0.0f;
    if (prefer_x_axis && std::abs(forward.x) < 0.25f) {
        forward = Vec3::right();
    }
    if (forward.length() <= 1e-5f) { return Vec3::right(); }
    return normalize(forward);
}

[[nodiscard]] Vec3 sampler_vec3_value(const AnimSampler& sampler,
                                      std::size_t key_index) noexcept {
    const std::size_t key_count = sampler.times.size();
    if (key_index >= key_count) { return {}; }

    const std::size_t base = sampler.interpolation == AnimInterpolation::CubicSpline
        ? (key_index * 3U + 1U) * 3U
        : key_index * 3U;
    if (base + 2U >= sampler.values.size()) { return {}; }
    return {
        sampler.values[base + 0U],
        sampler.values[base + 1U],
        sampler.values[base + 2U],
    };
}

[[nodiscard]] float authored_vertical_drop_height(const ModelResource& res,
                                                  int clip_index) noexcept {
    if (clip_index < 0 || static_cast<std::size_t>(clip_index) >= res.anim_clips.size()) {
        return 0.0f;
    }

    const ModelAnimClip& clip = res.anim_clips[static_cast<std::size_t>(clip_index)];
    const AnimChannel* translation_channel = nullptr;
    for (const AnimChannel& channel : clip.channels) {
        if (channel.joint_index == 0U
                && channel.target == AnimChannelTarget::Translation
                && channel.sampler_index < clip.samplers.size()) {
            translation_channel = &channel;
            break;
        }
    }
    if (!translation_channel) { return 0.0f; }

    const AnimSampler& sampler =
        clip.samplers[static_cast<std::size_t>(translation_channel->sampler_index)];
    if (sampler.times.size() < 2U) { return 0.0f; }

    const Mat4 parent_to_model = root_motion_parent_model_transform(res, clip);
    float previous_y = transform_point(parent_to_model, sampler_vec3_value(sampler, 0U)).y;
    float downward = 0.0f;
    for (std::size_t i = 1; i < sampler.times.size(); ++i) {
        const float y = transform_point(parent_to_model, sampler_vec3_value(sampler, i)).y;
        const float delta = y - previous_y;
        if (delta < 0.0f) {
            downward += -delta;
        }
        previous_y = y;
    }
    return downward;
}

}  // namespace

int HeroController::clip_index_by_name(std::string_view name) const {
    for (std::size_t i = 0; i < anim_clip_names_.size(); ++i) {
        if (anim_clip_names_[i] == name) { return static_cast<int>(i); }
    }
    return -1;
}

void HeroController::setup(SceneManifest& manifest, EngineServices& services) {
    primary_entity_idx_    = -1;
    controlled_entity_idx_ = -1;
    int first_skinned_idx  = -1;
    for (std::size_t i = 0; i < manifest.entities.size(); ++i) {
        const auto& e = manifest.entities[i];
        if (first_skinned_idx < 0 && e.has_skin) {
            first_skinned_idx = static_cast<int>(i);
        }
        if (controlled_entity_idx_ < 0 && e.player_controlled) {
            controlled_entity_idx_ = static_cast<int>(i);
        }
    }

    if (controlled_entity_idx_ >= 0
            && manifest.entities[static_cast<std::size_t>(controlled_entity_idx_)].has_skin) {
        primary_entity_idx_ = controlled_entity_idx_;
    } else {
        primary_entity_idx_ = first_skinned_idx;
    }

    model_has_skin_ = false;
    animator_ = {};
    anim_clips_.clear();
    anim_clip_names_.clear();
    anim_playing_ = false;
    active_clip_index_ = 0;
    has_socket_ = false;
    socket_ = {};
    has_right_hand_socket_ = false;
    has_left_hand_socket_ = false;
    right_hand_socket_ = {};
    left_hand_socket_ = {};
    next_throw_left_ = false;
    active_throw_from_left_ = false;
    throw_release_pending_ = false;
    pending_throw_valid_ = false;
    pending_throw_ = {};
    hero_anim_state_ = AnimState::Idle;
    run_clip_index_ = -1;
    jump_clip_index_ = -1;
    running_jump_clip_index_ = -1;
    running_flip_clip_index_ = -1;
    jump_down_clip_index_ = -1;
    idle_clip_index_ = -1;
    frisbee_throw_right_clip_index_ = -1;
    frisbee_throw_left_clip_index_ = -1;
    active_throw_clip_index_ = -1;
    root_parent_node_index_ = -1;
    jump_flip_active_ = false;

    if (primary_entity_idx_ < 0) {
        locomotion_.set_controlled_entity(controlled_entity_idx_, services, animator_);
        return;
    }

    auto& inst = manifest.entities[static_cast<std::size_t>(primary_entity_idx_)];
    model_has_skin_ = inst.has_skin;
    animator_ = inst.animator;
    anim_clips_ = inst.anim_clips;
    anim_clip_names_ = inst.anim_clip_names;
    anim_playing_ = inst.anim_playing;

    run_clip_index_ = clip_index_by_name("Run");
    jump_clip_index_ = clip_index_by_name("Jump_High");
    running_jump_clip_index_ = clip_index_by_name("RunningJump");
    running_flip_clip_index_ = clip_index_by_name("RunningFlip");
    jump_down_clip_index_ = clip_index_by_name("JumpDown");
    idle_clip_index_ = clip_index_by_name("Idle");
    frisbee_throw_right_clip_index_ = clip_index_by_name("FrisbeeThrowRight");
    frisbee_throw_left_clip_index_ = clip_index_by_name("FrisbeeThrowLeft");
    if (jump_down_clip_index_ >= 0 && services.animators().animator_valid(animator_)) {
        const float duration = services.animators().clip_duration(
            anim_clips_[static_cast<std::size_t>(jump_down_clip_index_)]);
        float authored_height = 0.0f;
        if (const ModelResource* res = services.assets().model(inst.model_handle)) {
            authored_height = authored_vertical_drop_height(*res, jump_down_clip_index_);
            root_parent_node_index_ = root_joint_parent_node_index(*res);
        }
        locomotion_.set_drop_profile(duration, authored_height);
    } else if (const ModelResource* res = services.assets().model(inst.model_handle)) {
        root_parent_node_index_ = root_joint_parent_node_index(*res);
    }

    if (idle_clip_index_ >= 0 && services.animators().animator_valid(animator_)) {
        PlaybackRequest req;
        req.clip = anim_clips_[static_cast<std::size_t>(idle_clip_index_)];
        req.loop_mode = LoopMode::Loop;
        req.speed = anim_speed_;
        services.animators().play(animator_, req);
        anim_playing_ = true;
        active_clip_index_ = idle_clip_index_;
        hero_anim_state_ = AnimState::Idle;
    }

    if (services.animators().joint_count(animator_) > 0) {
        SocketDesc sd;
        sd.animator = animator_;
        sd.joint_index = 0;
        sd.semantic_id = "spark_attach";
        socket_ = services.animators().create_socket(sd);
        has_socket_ = services.animators().socket_valid(socket_);

        std::uint32_t right_hand = 0;
        if (services.animators().find_joint(animator_, "mixamorig:RightHand", right_hand)) {
            SocketDesc hand_sd;
            hand_sd.animator = animator_;
            hand_sd.joint_index = right_hand;
            hand_sd.semantic_id = "shuriken_right_hand";
            right_hand_socket_ = services.animators().create_socket(hand_sd);
            has_right_hand_socket_ = services.animators().socket_valid(right_hand_socket_);
        }

        std::uint32_t left_hand = 0;
        if (services.animators().find_joint(animator_, "mixamorig:LeftHand", left_hand)) {
            SocketDesc hand_sd;
            hand_sd.animator = animator_;
            hand_sd.joint_index = left_hand;
            hand_sd.semantic_id = "shuriken_left_hand";
            left_hand_socket_ = services.animators().create_socket(hand_sd);
            has_left_hand_socket_ = services.animators().socket_valid(left_hand_socket_);
        }
    }

    locomotion_.set_controlled_entity(controlled_entity_idx_, services, animator_);
}

void HeroController::teardown(EngineServices& services) noexcept {
    locomotion_.shutdown(services, animator_);
    auto& anim = services.animators();
    active_throw_clip_index_ = -1;
    active_throw_from_left_ = false;
    throw_release_pending_ = false;
    pending_throw_valid_ = false;

    if (has_right_hand_socket_ && anim.socket_valid(right_hand_socket_)) {
        anim.destroy_socket(right_hand_socket_);
    }
    right_hand_socket_ = {};
    has_right_hand_socket_ = false;

    if (has_left_hand_socket_ && anim.socket_valid(left_hand_socket_)) {
        anim.destroy_socket(left_hand_socket_);
    }
    left_hand_socket_ = {};
    has_left_hand_socket_ = false;

    if (!has_socket_) { return; }
    if (anim.socket_valid(socket_)) {
        anim.destroy_socket(socket_);
    }
    socket_ = {};
    has_socket_ = false;
}

void HeroController::reset_motion(CrateObstacleSystem& crates) noexcept {
    locomotion_.reset(crates);
    jump_flip_active_ = false;
}

void HeroController::update_motion(const FixedUpdateContext& ctx,
                                   const InputSnapshot& snap,
                                   SceneManifest& manifest,
                                   EngineServices& services,
                                   CrateObstacleSystem& crates,
                                   OrbitCamera& camera) {
    HeroLocomotionController::UpdateContext lctx{
        ctx, snap, manifest, services, crates, camera, animator_
    };
    (void)locomotion_.update(lctx);
    if (hero_anim_state_ == AnimState::Throwing) {
        (void)apply_throw_collision_guard(manifest, services, crates, false);
    }
}

void HeroController::fade_to_clip(int idx, LoopMode loop, float duration, EngineServices& services) {
    if (idx < 0 || idx >= static_cast<int>(anim_clips_.size())) { return; }
    CrossFadeRequest cfr;
    cfr.target_clip = anim_clips_[static_cast<std::size_t>(idx)];
    cfr.fade_duration = duration;
    cfr.loop_mode = loop;
    cfr.speed = anim_speed_;
    services.animators().cross_fade(animator_, cfr);
    anim_playing_ = true;
    active_clip_index_ = idx;
}

void HeroController::update_animation_state(const FixedUpdateContext& ctx,
                                            const InputSnapshot& snap,
                                            SceneManifest& manifest,
                                            EngineServices& services,
                                            const CrateObstacleSystem& crates) {
    if (controlled_entity_idx_ < 0 || !model_has_skin_
            || !services.animators().animator_valid(animator_)
            || run_clip_index_ < 0 || idle_clip_index_ < 0) {
        return;
    }

    const bool move_fwd = snap.key_held(KeyCode::Right);
    const bool move_bwd = snap.key_held(KeyCode::Left);
    const HeroLocomotionTelemetry motion = locomotion_.last_telemetry();
    const bool is_moving = motion.moving || ((move_fwd || move_bwd) && !crates.blocked());

    constexpr float k_locomotion_fade = 0.18f;
    constexpr float k_jump_in_fade = 0.08f;
    constexpr float k_jump_out_fade = 0.22f;
    constexpr float k_flip_in_fade = 0.08f;
    constexpr float k_flip_out_fade = 0.30f;
    constexpr float k_drop_in_fade = 0.08f;
    constexpr float k_drop_out_fade = 0.25f;
    constexpr float k_throw_out_fade = 0.16f;

    const int jump_variant = (is_moving && running_jump_clip_index_ >= 0)
        ? running_jump_clip_index_ : jump_clip_index_;
    auto set_runtime_speed = [&](float speed) {
        anim_speed_ = clamp(speed, 0.1f, 4.0f);
        services.animators().set_speed(animator_, anim_speed_);
    };
    auto start_air_flip = [&]() {
        if (jump_flip_active_ || running_flip_clip_index_ < 0) { return false; }

        const float duration = services.animators().clip_duration(
            anim_clips_[static_cast<std::size_t>(running_flip_clip_index_)]);
        const float remaining =
            std::max(0.12f, motion.jump_flight_time - motion.jump_elapsed);
        if (duration > 0.0f) {
            set_runtime_speed(duration / remaining);
        } else {
            set_runtime_speed(1.0f);
        }
        fade_to_clip(running_flip_clip_index_, LoopMode::Once, k_flip_in_fade, services);
        hero_anim_state_ = AnimState::Jumping;
        jump_flip_active_ = true;
        return true;
    };

    if (motion.drop_started && jump_down_clip_index_ >= 0
            && hero_anim_state_ != AnimState::Dropping) {
        const float duration = services.animators().clip_duration(
            anim_clips_[static_cast<std::size_t>(jump_down_clip_index_)]);
        if (duration > 0.0f && motion.drop_duration > 0.0f) {
            set_runtime_speed(duration / motion.drop_duration);
        } else {
            set_runtime_speed(1.0f);
        }
        fade_to_clip(jump_down_clip_index_, LoopMode::Once, k_drop_in_fade, services);
        hero_anim_state_ = AnimState::Dropping;
        jump_flip_active_ = false;
    } else if (hero_anim_state_ == AnimState::Dropping) {
        const bool drop_done =
            !motion.drop_active && motion.grounded && motion.drop_elapsed > 0.05f;
        if (drop_done) {
            set_runtime_speed(is_moving ? motion.animation_speed_scale : 1.0f);
            fade_to_clip(is_moving ? run_clip_index_ : idle_clip_index_,
                LoopMode::Loop, k_drop_out_fade, services);
            hero_anim_state_ = is_moving ? AnimState::Running : AnimState::Idle;
        }
    } else if (motion.jump_started && jump_variant >= 0
            && hero_anim_state_ != AnimState::Jumping) {
        const float duration = services.animators().clip_duration(
            anim_clips_[static_cast<std::size_t>(jump_variant)]);
        if (locomotion_.mode() == HeroLocomotionSyncMode::PathRunRootJump) {
            set_runtime_speed(1.0f);
        } else if (duration > 0.0f && motion.jump_flight_time > 0.0f) {
            set_runtime_speed(duration / motion.jump_flight_time);
        }
        fade_to_clip(jump_variant, LoopMode::Once, k_jump_in_fade, services);
        hero_anim_state_ = AnimState::Jumping;
        jump_flip_active_ = false;
    } else if (motion.air_bounce_started && motion.jump_active && start_air_flip()) {
    } else if (hero_anim_state_ == AnimState::Jumping) {
        (void)ctx;
        auto& anim = services.animators();
        if (motion.air_bounce_started
                && motion.jump_active
                && start_air_flip()) {}

        const AnimatorState st = anim.state(animator_);
        const AnimatorPhase phase = anim.phase(animator_);
        const bool clip_done = st != AnimatorState::CrossFading
            && ((st != AnimatorState::Playing)
                || phase.normalized >= 0.999f);
        const bool landed = !motion.jump_active && motion.grounded && motion.jump_elapsed > 0.12f;
        const bool jump_done = landed || (!jump_flip_active_ && clip_done);
        if (jump_done) {
            const bool flip_landed = jump_flip_active_ && landed;
            set_runtime_speed(flip_landed
                ? 1.0f
                : (is_moving ? motion.animation_speed_scale : 1.0f));
            const int target_clip = flip_landed
                ? idle_clip_index_
                : (is_moving ? run_clip_index_ : idle_clip_index_);
            if (active_clip_index_ != target_clip) {
                const float fade = flip_landed ? k_flip_out_fade : k_jump_out_fade;
                fade_to_clip(target_clip, LoopMode::Loop, fade, services);
            }
            hero_anim_state_ =
                target_clip == run_clip_index_ ? AnimState::Running : AnimState::Idle;
            jump_flip_active_ = false;
        }
    } else if (hero_anim_state_ == AnimState::Throwing) {
        auto& anim = services.animators();
        const AnimatorState st = anim.state(animator_);
        const AnimatorPhase phase = anim.phase(animator_);
        if (throw_release_pending_ && phase.time >= k_throw_release_time_seconds) {
            ShurikenThrowRequest request;
            if (build_shuriken_throw_request(
                    active_throw_from_left_, manifest, services, request)) {
                pending_throw_ = request;
                pending_throw_valid_ = true;
            }
            throw_release_pending_ = false;
        }
        const bool clip_done = st != AnimatorState::CrossFading
            && ((st != AnimatorState::Playing)
                || phase.normalized >= 0.96f);
        if (clip_done) {
            if (throw_release_pending_) {
                ShurikenThrowRequest request;
                if (build_shuriken_throw_request(
                        active_throw_from_left_, manifest, services, request)) {
                    pending_throw_ = request;
                    pending_throw_valid_ = true;
                }
                throw_release_pending_ = false;
            }
            set_runtime_speed(is_moving ? motion.animation_speed_scale : 1.0f);
            fade_to_clip(is_moving ? run_clip_index_ : idle_clip_index_,
                LoopMode::Loop, k_throw_out_fade, services);
            hero_anim_state_ = is_moving ? AnimState::Running : AnimState::Idle;
            active_throw_clip_index_ = -1;
            jump_flip_active_ = false;
        }
    } else if (is_moving) {
        set_runtime_speed(motion.animation_speed_scale);
        if (hero_anim_state_ != AnimState::Running) {
            fade_to_clip(run_clip_index_, LoopMode::Loop, k_locomotion_fade, services);
            hero_anim_state_ = AnimState::Running;
            jump_flip_active_ = false;
        }
    } else if (hero_anim_state_ != AnimState::Idle) {
        set_runtime_speed(1.0f);
        fade_to_clip(idle_clip_index_, LoopMode::Loop, k_locomotion_fade, services);
        hero_anim_state_ = AnimState::Idle;
        jump_flip_active_ = false;
    }
}

bool HeroController::build_shuriken_throw_request(bool from_left_hand,
                                                  SceneManifest& manifest,
                                                  EngineServices& services,
                                                  ShurikenThrowRequest& out) const {
    if (controlled_entity_idx_ < 0
            || static_cast<std::size_t>(controlled_entity_idx_) >= manifest.entities.size()) {
        return false;
    }

    const SceneEntityInstance& inst =
        manifest.entities[static_cast<std::size_t>(controlled_entity_idx_)];
    if (!services.scene().entity_valid(inst.entity_root)) { return false; }

    const LocalTransform actor = services.scene().local_transform(inst.entity_root);
    const Vec3 forward = horizontal_forward(actor, inst.move_along_x);
    const Vec3 side = normalize(cross(forward, Vec3::up()));
    Vec3 position = actor.translation
        + forward * 0.55f
        + side * (from_left_hand ? -0.18f : 0.18f)
        + Vec3{0.0f, 1.25f, 0.0f};

    const SocketHandle socket = from_left_hand ? left_hand_socket_ : right_hand_socket_;
    const bool socket_valid = from_left_hand ? has_left_hand_socket_ : has_right_hand_socket_;
    if (socket_valid && services.animators().socket_valid(socket)) {
        Mat4 actor_model = local_transform_matrix(actor.translation, actor.rotation, actor.scale);
        Mat4 root_parent = Mat4::identity();
        if (const ModelResource* res = services.assets().model(inst.model_handle)) {
            const int parent_index = root_parent_node_index_ >= 0
                ? root_parent_node_index_
                : root_joint_parent_node_index(*res);
            root_parent = node_model_matrix(*res, parent_index);
        }
        const Mat4 hand_world =
            actor_model * root_parent * services.animators().socket_world_transform(socket);
        position = matrix_translation(hand_world) + forward * 0.20f + Vec3{0.0f, 0.05f, 0.0f};
    }

    out.position = position;
    out.direction = forward;
    out.from_left_hand = from_left_hand;
    return true;
}

bool HeroController::apply_throw_collision_guard(SceneManifest& manifest,
                                                 EngineServices& services,
                                                 CrateObstacleSystem& crates,
                                                 bool include_animated_bounds) {
    if (controlled_entity_idx_ < 0
            || static_cast<std::size_t>(controlled_entity_idx_) >= manifest.entities.size()) {
        return false;
    }

    SceneEntityInstance& inst =
        manifest.entities[static_cast<std::size_t>(controlled_entity_idx_)];
    auto& scene = services.scene();
    if (!scene.entity_valid(inst.entity_root)) { return false; }

    LocalTransform lt = scene.local_transform(inst.entity_root);
    const Vec3 forward = horizontal_forward(lt, inst.move_along_x);
    const int facing_direction = forward.x < 0.0f ? -1 : 1;
    bool corrected = false;
    bool blocked = false;

    const CrateObstacleSystem::ActorCollisionCorrection body_correction =
        crates.resolve_actor_blocking_x(
            lt.translation.x,
            lt.translation.y,
            facing_direction,
            k_throw_collision_extra_half_x);
    if (body_correction.corrected) {
        lt.translation.x = body_correction.x;
        corrected = true;
        blocked = blocked || body_correction.blocked;
    }

    Aabb visual_bounds;
    const bool near_crate_for_animated_bounds = include_animated_bounds
        && crates.resolve_actor_blocking_x(
            lt.translation.x,
            lt.translation.y,
            facing_direction,
            k_throw_animated_bounds_broadphase_extra_half_x).corrected;
    if (near_crate_for_animated_bounds
            && compute_animated_actor_bounds(inst, services, visual_bounds)) {
        const CrateObstacleSystem::ActorCollisionCorrection visual_correction =
            crates.resolve_actor_bounds_x(
                visual_bounds,
                lt.translation.x,
                lt.translation.y,
                facing_direction);
        if (visual_correction.corrected) {
            lt.translation.x = visual_correction.x;
            corrected = true;
            blocked = blocked || visual_correction.blocked;
        }
    }

    if (!corrected) { return false; }

    if (inst.move_along_x) { lt.translation.z = 0.0f; }
    scene.set_local_transform(inst.entity_root, lt);
    locomotion_.sync_follow_anchor(lt.translation);
    if (blocked) {
        crates.set_blocked(true);
    }
    return true;
}

void HeroController::update_post_animation_throw_collision(SceneManifest& manifest,
                                                           EngineServices& services,
                                                           CrateObstacleSystem& crates) {
    if (hero_anim_state_ != AnimState::Throwing) { return; }

    if (apply_throw_collision_guard(manifest, services, crates, true)) {
        services.scene().propagate_transforms();
    }
}

bool HeroController::start_shuriken_throw(SceneManifest& manifest,
                                          EngineServices& services) {
    (void)manifest;
    if (controlled_entity_idx_ < 0 || !model_has_skin_
            || !services.animators().animator_valid(animator_)
            || hero_anim_state_ == AnimState::Throwing) {
        return false;
    }

    const HeroLocomotionTelemetry motion = locomotion_.last_telemetry();
    if (motion.jump_active || motion.drop_active || hero_anim_state_ == AnimState::Jumping
            || hero_anim_state_ == AnimState::Dropping) {
        return false;
    }

    bool use_left = next_throw_left_;
    int clip_index = use_left ? frisbee_throw_left_clip_index_ : frisbee_throw_right_clip_index_;
    if (clip_index < 0) {
        use_left = !use_left;
        clip_index = use_left ? frisbee_throw_left_clip_index_ : frisbee_throw_right_clip_index_;
    }
    if (clip_index < 0) { return false; }

    constexpr float k_throw_in_fade = 0.08f;
    anim_speed_ = 1.0f;
    services.animators().set_speed(animator_, anim_speed_);
    fade_to_clip(clip_index, LoopMode::Once, k_throw_in_fade, services);
    hero_anim_state_ = AnimState::Throwing;
    active_throw_clip_index_ = clip_index;
    active_throw_from_left_ = use_left;
    throw_release_pending_ = true;
    pending_throw_valid_ = false;
    next_throw_left_ = !use_left;
    return true;
}

void HeroController::update_animation_shortcuts(const InputSnapshot& snap,
                                                SceneManifest& manifest,
                                                EngineServices& services,
                                                CrateObstacleSystem& crates) {
    if (!model_has_skin_ || !services.animators().animator_valid(animator_)) { return; }

    auto& anim = services.animators();
    const bool controlled_hero_active = controlled_entity_idx_ >= 0;
    if (snap.key_pressed(KeyCode::Space) && controlled_hero_active) {
        if (start_shuriken_throw(manifest, services)) {
            (void)apply_throw_collision_guard(manifest, services, crates, false);
        }
    } else if (snap.key_pressed(KeyCode::Space) && !controlled_hero_active) {
        if (anim_playing_) {
            anim.pause(animator_);
            anim_playing_ = false;
        } else {
            anim.resume(animator_);
            anim_playing_ = true;
        }
    }

    if (controlled_entity_idx_ < 0) {
        if (snap.key_pressed(KeyCode::Left)) {
            anim.seek(animator_, anim.phase(animator_).time - 1.0f);
        }
        if (snap.key_pressed(KeyCode::Right)) {
            anim.seek(animator_, anim.phase(animator_).time + 1.0f);
        }
        if (snap.key_pressed(KeyCode::Up)) {
            anim_speed_ = clamp(anim_speed_ + 0.25f, 0.1f, 4.0f);
            anim.set_speed(animator_, anim_speed_);
        }
        if (snap.key_pressed(KeyCode::Down)) {
            anim_speed_ = clamp(anim_speed_ - 0.25f, 0.1f, 4.0f);
            anim.set_speed(animator_, anim_speed_);
        }
    }

    if (snap.key_pressed(KeyCode::L)) {
        anim_loop_ = (anim_loop_ == LoopMode::Loop) ? LoopMode::Once : LoopMode::Loop;
        if (!anim_clips_.empty()) {
            PlaybackRequest req;
            req.clip = anim_clips_[static_cast<std::size_t>(active_clip_index_)];
            req.loop_mode = anim_loop_;
            req.speed = anim_speed_;
            req.start_time = anim.phase(animator_).time;
            anim.play(animator_, req);
        }
    }

    auto switch_clip = [&](int delta) {
        if (anim_clips_.empty()) { return; }
        active_clip_index_ = (active_clip_index_ + delta + static_cast<int>(anim_clips_.size()))
            % static_cast<int>(anim_clips_.size());
        PlaybackRequest req;
        req.clip = anim_clips_[static_cast<std::size_t>(active_clip_index_)];
        req.loop_mode = anim_loop_;
        req.speed = anim_speed_;
        anim.play(animator_, req);
        anim_playing_ = true;
    };
    if (snap.key_pressed(KeyCode::N)) { switch_clip(+1); }
    if (snap.key_pressed(KeyCode::P)) { switch_clip(-1); }
}

bool HeroController::consume_shuriken_throw(ShurikenThrowRequest& out) noexcept {
    if (!pending_throw_valid_) { return false; }
    out = pending_throw_;
    pending_throw_valid_ = false;
    return true;
}

void HeroController::update_socket_particle(ParticleFxController& particles,
                                            EngineServices& services) const {
    if (!has_socket_) { return; }
    particles.set_spark_transform(
        services.animators().socket_world_transform(socket_), services);
}

bool HeroController::animation_panel_available(EngineServices& services) const {
    return model_has_skin_
        && !anim_clips_.empty()
        && services.animators().animator_valid(animator_);
}

HeroController::AnimationPanelState
HeroController::animation_panel_state(EngineServices& services) const {
    AnimationPanelState state;
    state.available = animation_panel_available(services);
    if (!state.available) { return state; }

    auto& anim = services.animators();
    const AnimatorPhase phase = anim.phase(animator_);
    state.active_clip_index = active_clip_index_;
    state.clip_count = anim_clips_.size();
    state.phase_time = phase.time;
    state.normalized_time = phase.normalized;
    state.loop_count = phase.loop_count;
    state.duration = anim.clip_duration(anim_clips_[static_cast<std::size_t>(active_clip_index_)]);
    state.playing = anim_playing_;
    state.loop_mode = anim_loop_;
    state.speed = anim_speed_;
    return state;
}

void HeroController::select_animation_clip(int clip_index, EngineServices& services) {
    if (clip_index < 0 || clip_index >= static_cast<int>(anim_clips_.size())) { return; }
    if (!services.animators().animator_valid(animator_)) { return; }

    active_clip_index_ = clip_index;
    PlaybackRequest req;
    req.clip = anim_clips_[static_cast<std::size_t>(clip_index)];
    req.loop_mode = anim_loop_;
    req.speed = anim_speed_;
    services.animators().play(animator_, req);
    anim_playing_ = true;
}

void HeroController::seek_animation(float time, EngineServices& services) {
    if (!services.animators().animator_valid(animator_)) { return; }
    services.animators().seek(animator_, time);
}

void HeroController::toggle_animation_playback(EngineServices& services) {
    if (!services.animators().animator_valid(animator_)) { return; }
    auto& anim = services.animators();
    if (anim_playing_) {
        anim.pause(animator_);
        anim_playing_ = false;
    } else {
        anim.resume(animator_);
        anim_playing_ = true;
    }
}

void HeroController::restart_animation(EngineServices& services) {
    if (!services.animators().animator_valid(animator_)) { return; }
    services.animators().restart(animator_);
    anim_playing_ = true;
}

void HeroController::set_animation_speed(float speed, EngineServices& services) {
    anim_speed_ = clamp(speed, 0.1f, 4.0f);
    if (services.animators().animator_valid(animator_)) {
        services.animators().set_speed(animator_, anim_speed_);
    }
}

void HeroController::set_animation_loop_mode(LoopMode loop, EngineServices& services) {
    if (active_clip_index_ < 0 || active_clip_index_ >= static_cast<int>(anim_clips_.size())) { return; }
    if (!services.animators().animator_valid(animator_)) { return; }

    auto& anim = services.animators();
    const AnimatorPhase phase = anim.phase(animator_);
    anim_loop_ = loop;

    PlaybackRequest req;
    req.clip = anim_clips_[static_cast<std::size_t>(active_clip_index_)];
    req.loop_mode = anim_loop_;
    req.speed = anim_speed_;
    req.start_time = phase.time;
    anim.play(animator_, req);
}

void HeroController::cross_fade_to_next_animation(EngineServices& services) {
    if (anim_clips_.size() <= 1 || !services.animators().animator_valid(animator_)) { return; }

    const int next = (active_clip_index_ + 1) % static_cast<int>(anim_clips_.size());
    CrossFadeRequest cfr;
    cfr.target_clip = anim_clips_[static_cast<std::size_t>(next)];
    cfr.fade_duration = 0.4f;
    cfr.loop_mode = anim_loop_;
    cfr.speed = anim_speed_;
    services.animators().cross_fade(animator_, cfr);
    active_clip_index_ = next;
    anim_playing_ = true;
}

HeroLocomotionSyncMode HeroController::locomotion_sync_mode() const noexcept {
    return locomotion_.mode();
}

std::string_view HeroController::locomotion_sync_mode_name() const noexcept {
    return locomotion_.mode_name();
}

HeroLocomotionTelemetry HeroController::locomotion_telemetry() const noexcept {
    return locomotion_.last_telemetry();
}

void HeroController::set_locomotion_sync_mode(HeroLocomotionSyncMode mode,
                                              EngineServices& services) {
    locomotion_.set_mode(mode, services, animator_);
}
