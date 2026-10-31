// ============================================================
// animator_system.cpp — Skeletal and transform animation (E4, §11)
// ============================================================

#include <mgl3d/animation.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <vector>

#include <mgl3d/math.hpp>

namespace mgl3d {

// ============================================================
// Inline sampler helpers
// ============================================================

namespace {

// Build a TRS local matrix from translation, rotation, scale.
// Equivalent to T * R * S without three separate multiplies.
Mat4 trs_to_mat4(Vec3 t, Quat r, Vec3 s) noexcept {
    Mat4 m = quat_to_mat4(r);
    m.columns[0] = Vec4{m.columns[0].xyz() * s.x, 0.0f};
    m.columns[1] = Vec4{m.columns[1].xyz() * s.y, 0.0f};
    m.columns[2] = Vec4{m.columns[2].xyz() * s.z, 0.0f};
    m.columns[3] = Vec4{t.x, t.y, t.z, 1.0f};
    return m;
}

// Build a JointPaletteEntry from a skinning matrix (3 affine rows).
JointPaletteEntry palette_entry_from_mat4(const Mat4& m) noexcept {
    JointPaletteEntry e;
    e.row0 = {m.columns[0].x, m.columns[1].x, m.columns[2].x, m.columns[3].x};
    e.row1 = {m.columns[0].y, m.columns[1].y, m.columns[2].y, m.columns[3].y};
    e.row2 = {m.columns[0].z, m.columns[1].z, m.columns[2].z, m.columns[3].z};
    return e;
}

// Find the keyframe interval for time t.  Returns k0 in [0, n-2] and
// the normalized alpha in [0, 1] between keys k0 and k0+1.
// Uses binary search for O(log n) lookup.
bool find_interval(const std::vector<float>& times, float t,
                   std::size_t& k0, float& alpha) {
    const std::size_t n = times.size();
    if (n == 0) { return false; }
    if (n == 1 || t <= times.front()) { k0 = 0; alpha = 0.0f; return true; }
    if (t >= times.back())           { k0 = n - 1; alpha = 0.0f; return true; }

    auto it = std::upper_bound(times.begin(), times.end(), t);
    k0      = static_cast<std::size_t>((it - times.begin()) - 1);
    const float t0 = times[k0];
    const float t1 = times[k0 + 1];
    alpha = (t1 > t0) ? (t - t0) / (t1 - t0) : 0.0f;
    return true;
}

// Sample a VEC3 channel (translation or scale).
Vec3 sample_vec3(const AnimSampler& s, float t) noexcept {
    std::size_t k0 = 0; float alpha = 0.0f;
    if (!find_interval(s.times, t, k0, alpha)) { return {}; }

    const std::size_t n = s.times.size();
    if (s.interpolation == AnimInterpolation::Step || k0 == n - 1) {
        const float* v = s.values.data();
        if (s.interpolation == AnimInterpolation::CubicSpline) { v += 3; }  // skip in-tangent
        return {v[k0 * 3], v[k0 * 3 + 1], v[k0 * 3 + 2]};
    }

    if (s.interpolation == AnimInterpolation::Linear) {
        const float* v0 = s.values.data() + k0 * 3;
        const float* v1 = v0 + 3;
        return {v0[0] + (v1[0] - v0[0]) * alpha,
                v0[1] + (v1[1] - v0[1]) * alpha,
                v0[2] + (v1[2] - v0[2]) * alpha};
    }

    // CUBICSPLINE: layout per key = [in-tang(3), value(3), out-tang(3)] = 9 floats
    const float dt = s.times[k0 + 1] - s.times[k0];
    const float* base0 = s.values.data() + k0 * 9;
    const float* p0    = base0 + 3;      // value at k0
    const float* m0    = base0 + 6;      // out-tangent at k0
    const float* base1 = base0 + 9;
    const float* tin1  = base1;          // in-tangent at k1
    const float* p1    = base1 + 3;      // value at k1
    const float  a = alpha, a2 = a * a, a3 = a2 * a;
    const float  h00 = 2*a3 - 3*a2 + 1, h10 = a3 - 2*a2 + a;
    const float  h01 = -2*a3 + 3*a2,    h11 = a3 - a2;
    Vec3 r;
    for (int i = 0; i < 3; ++i) {
        r[i] = h00*p0[i] + h10*dt*m0[i] + h01*p1[i] + h11*dt*tin1[i];
    }
    return r;
}

// Sample a VEC4 rotation channel using slerp for LINEAR.
Quat sample_quat(const AnimSampler& s, float t) noexcept {
    std::size_t k0 = 0; float alpha = 0.0f;
    if (!find_interval(s.times, t, k0, alpha)) { return Quat::identity(); }

    const std::size_t n = s.times.size();

    // Helper: read packed quat at key index (accounting for CubicSpline layout).
    auto read_q = [&](std::size_t ki, int offset_in_triplet = 1) -> Quat {
        // offset_in_triplet: 0=in-tang, 1=value, 2=out-tang
        const std::size_t stride = (s.interpolation == AnimInterpolation::CubicSpline) ? 12 : 4;
        const float* v = s.values.data() + ki * stride;
        if (s.interpolation == AnimInterpolation::CubicSpline) {
            v += static_cast<std::size_t>(offset_in_triplet) * 4;
        }
        return normalize(Quat{v[0], v[1], v[2], v[3]});
    };

    if (s.interpolation == AnimInterpolation::Step || k0 == n - 1) {
        return read_q(k0, 1);
    }

    if (s.interpolation == AnimInterpolation::Linear) {
        Quat qa = read_q(k0, 1);
        Quat qb = read_q(k0 + 1, 1);
        // Shortest-path: flip qb if dot < 0.
        if (dot(qa, qb) < 0.0f) { qb = Quat{-qb.x, -qb.y, -qb.z, -qb.w}; }
        return normalize(slerp(qa, qb, alpha));
    }

    // CUBICSPLINE rotation: Hermite on 4D vector, then normalize.
    const float dt = s.times[k0 + 1] - s.times[k0];
    const float* base0 = s.values.data() + k0 * 12;
    const float* p0    = base0 + 4;      // value at k0
    const float* m0    = base0 + 8;      // out-tangent
    const float* base1 = base0 + 12;
    const float* tin1  = base1;          // in-tangent at k1
    const float* p1    = base1 + 4;
    const float  a = alpha, a2 = a * a, a3 = a2 * a;
    const float  h00 = 2*a3-3*a2+1, h10 = a3-2*a2+a;
    const float  h01 = -2*a3+3*a2,  h11 = a3-a2;
    Quat r;
    r.x = h00*p0[0] + h10*dt*m0[0] + h01*p1[0] + h11*dt*tin1[0];
    r.y = h00*p0[1] + h10*dt*m0[1] + h01*p1[1] + h11*dt*tin1[1];
    r.z = h00*p0[2] + h10*dt*m0[2] + h01*p1[2] + h11*dt*tin1[2];
    r.w = h00*p0[3] + h10*dt*m0[3] + h01*p1[3] + h11*dt*tin1[3];
    return normalize(r);
}

// Blend two JointTransforms by alpha (0 = a, 1 = b).
JointTransform blend_transforms(const JointTransform& a,
                                 const JointTransform& b,
                                 float alpha) noexcept {
    JointTransform r;
    r.translation = lerp(a.translation, b.translation, alpha);
    r.scale       = lerp(a.scale, b.scale, alpha);
    Quat qa = a.rotation, qb = b.rotation;
    if (dot(qa, qb) < 0.0f) { qb = Quat{-qb.x, -qb.y, -qb.z, -qb.w}; }
    r.rotation = normalize(slerp(qa, qb, alpha));
    return r;
}

}  // namespace

// ============================================================
// Internal data structures
// ============================================================

struct SkeletonData {
    std::vector<ModelJoint> joints;  // copied from ModelSkin
};

struct AnimClipData {
    float                    duration{0.0f};
    std::uint32_t            skin_index{0};  // index into skeleton pool (not ModelResource index)
    std::vector<AnimSampler> samplers;
    std::vector<AnimChannel> channels;
};

struct TransClipData {
    float                       duration{0.0f};
    std::vector<AnimSampler>    samplers;
    std::vector<TransformChannel> channels;
};

enum class AnimatorType : std::uint8_t { Skeletal, Transform };

struct AnimatorData {
    AnimatorType   type{AnimatorType::Skeletal};
    bool           alive{false};
    std::uint32_t  generation{1};

    // Skeletal only
    SkeletonHandle skeleton;

    // Current clip playback
    AnimClipHandle current_clip;
    float          time{0.0f};
    float          prev_time{0.0f};
    float          speed{1.0f};
    LoopMode       loop_mode{LoopMode::Loop};
    AnimatorState  state{AnimatorState::Idle};
    std::uint32_t  loop_count{0};

    // Cross-fade ("from" clip fades out)
    AnimClipHandle fade_clip;
    float          fade_time{0.0f};
    float          fade_speed{1.0f};
    LoopMode       fade_loop_mode{LoopMode::Loop};
    float          fade_alpha{1.0f};   // 1 = fully current_clip
    float          fade_duration{0.0f};

    // Locomotion 1D blend
    bool           has_locomotion{false};
    LocomotionBlend locomotion;
    float          locomotion_speed{0.0f};

    // Root motion
    RootMotionPolicy root_policy{RootMotionPolicy::Ignore};
    std::uint32_t    root_joint_index{0};
    Vec3             prev_root_t{};
    Quat             prev_root_r{Quat::identity()};
    Vec3             root_consumed_t{};
    Quat             root_consumed_r{Quat::identity()};
    RootMotionResult rm_result;
    std::uint32_t    tick_seq{0};
    bool             rm_acked{false};
    Vec3             rm_achieved_t{};
    Quat             rm_achieved_r{Quat::identity()};

    // Event markers and pending fired events
    std::vector<AnimEventMarker> event_markers;
    std::vector<AnimEvent>       pending_events;
    float                        event_cursor{0.0f};

    // Per-joint local poses (current and previous fixed tick)
    std::vector<JointTransform> local_pose;
    std::vector<JointTransform> prev_local_pose;

    // Derived: global joint transforms and palette
    std::vector<Mat4>             global_transforms;
    std::vector<JointPaletteEntry> palette;

    // Transform animator state
    TransClipHandle transform_clip;
    float           transform_time{0.0f};
    float           transform_speed{1.0f};
    LoopMode        transform_loop{LoopMode::Loop};
    AnimatorState   transform_state{AnimatorState::Idle};
};

struct SocketData {
    bool           alive{false};
    std::uint32_t  generation{1};
    AnimatorHandle animator;
    std::uint32_t  joint_index{0};
    Mat4           local_offset{Mat4::identity()};
};

// Pool helpers — same generation-handle pattern as the rest of the engine.
template <typename T>
struct Pool {
    std::vector<T>            items;
    std::vector<std::uint32_t> free_list;

    template <typename H>
    H alloc() {
        std::uint32_t idx;
        if (!free_list.empty()) {
            idx = free_list.back(); free_list.pop_back();
            items[idx].generation++;
            items[idx].alive = true;
        } else {
            idx = static_cast<std::uint32_t>(items.size());
            items.emplace_back();
            items.back().generation = 1;
            items.back().alive      = true;
        }
        return H{idx + 1, items[idx].generation};  // +1: index 0 = null
    }

    template <typename H>
    T* get(H h) {
        if (!h.is_valid()) { return nullptr; }
        const std::uint32_t idx = h.index - 1;
        if (idx >= items.size()) { return nullptr; }
        if (!items[idx].alive) { return nullptr; }
        if (items[idx].generation != h.generation) { return nullptr; }
        return &items[idx];
    }

    template <typename H>
    const T* get(H h) const {
        if (!h.is_valid()) { return nullptr; }
        const std::uint32_t idx = h.index - 1;
        if (idx >= items.size()) { return nullptr; }
        if (!items[idx].alive) { return nullptr; }
        if (items[idx].generation != h.generation) { return nullptr; }
        return &items[idx];
    }

    template <typename H>
    void release(H h) {
        if (!h.is_valid()) { return; }
        const std::uint32_t idx = h.index - 1;
        if (idx >= items.size()) { return; }
        if (items[idx].generation != h.generation) { return; }
        items[idx].alive = false;
        free_list.push_back(idx);
    }
};

// ============================================================
// AnimatorSystem::Impl
// ============================================================

struct AnimatorSystem::Impl {
    std::vector<SkeletonData> skeletons;  // indexed by SkeletonHandle::index()-1
    std::vector<AnimClipData> anim_clips;
    std::vector<TransClipData> trans_clips;

    Pool<AnimatorData> animators;
    Pool<SocketData>   sockets;

    // Resolve a SkeletonHandle → SkeletonData*
    SkeletonData* skeleton_data(SkeletonHandle h) {
        if (!h.is_valid()) { return nullptr; }
        const std::uint32_t idx = h.index - 1;
        return idx < skeletons.size() ? &skeletons[idx] : nullptr;
    }
    const SkeletonData* skeleton_data(SkeletonHandle h) const {
        if (!h.is_valid()) { return nullptr; }
        const std::uint32_t idx = h.index - 1;
        return idx < skeletons.size() ? &skeletons[idx] : nullptr;
    }

    AnimClipData* clip_data(AnimClipHandle h) {
        if (!h.is_valid()) { return nullptr; }
        const std::uint32_t idx = h.index - 1;
        return idx < anim_clips.size() ? &anim_clips[idx] : nullptr;
    }
    const AnimClipData* clip_data(AnimClipHandle h) const {
        if (!h.is_valid()) { return nullptr; }
        const std::uint32_t idx = h.index - 1;
        return idx < anim_clips.size() ? &anim_clips[idx] : nullptr;
    }

    const TransClipData* trans_clip_data(TransClipHandle h) const {
        if (!h.is_valid()) { return nullptr; }
        const std::uint32_t idx = h.index - 1;
        return idx < trans_clips.size() ? &trans_clips[idx] : nullptr;
    }

    // ---- Pose evaluation -------------------------------------------

    // Fill pose with rest (identity TRS) for a skeleton.
    static void fill_rest_pose(const SkeletonData& skel,
                                std::vector<JointTransform>& pose) {
        pose.resize(skel.joints.size());
        for (auto& jt : pose) {
            jt.translation = {};
            jt.rotation    = Quat::identity();
            jt.scale       = {1.0f, 1.0f, 1.0f};
        }
    }

    // Sample one clip at time t into pose (joints not covered keep their current value).
    void sample_clip_into(const AnimClipData& clip, float t,
                          std::vector<JointTransform>& pose) {
        for (const AnimChannel& ch : clip.channels) {
            if (ch.joint_index >= pose.size()) { continue; }
            if (ch.sampler_index >= clip.samplers.size()) { continue; }
            const AnimSampler& s = clip.samplers[ch.sampler_index];
            JointTransform& jt   = pose[ch.joint_index];
            switch (ch.target) {
                case AnimChannelTarget::Translation:
                    jt.translation = sample_vec3(s, t); break;
                case AnimChannelTarget::Rotation:
                    jt.rotation = sample_quat(s, t); break;
                case AnimChannelTarget::Scale:
                    jt.scale = sample_vec3(s, t); break;
            }
        }
    }

    // Advance time for loop/once/pingpong; return adjusted time.
    static float advance_time(float t, float dt, float speed,
                               float duration, LoopMode loop,
                               std::uint32_t& loop_count,
                               float& event_cursor) {
        if (duration <= 0.0f) { return 0.0f; }
        t += dt * speed;
        switch (loop) {
            case LoopMode::Once:
                if (t >= duration) { t = duration; }
                break;
            case LoopMode::Loop:
                while (t >= duration) { t -= duration; loop_count++; event_cursor = 0.0f; }
                break;
            case LoopMode::PingPong: {
                while (t >= duration * 2.0f) { t -= duration * 2.0f; loop_count++; }
                if (t > duration) { t = 2.0f * duration - t; }
                break;
            }
        }
        return t;
    }

    // Propagate hierarchy, build global transforms and palette.
    void compute_palette(AnimatorData& ad) {
        const SkeletonData* skel = skeleton_data(ad.skeleton);
        if (!skel || skel->joints.empty()) { return; }

        const std::size_t jc = skel->joints.size();
        ad.global_transforms.resize(jc);
        ad.palette.resize(jc);

        for (std::size_t ji = 0; ji < jc; ++ji) {
            JointTransform& jt = (ji < ad.local_pose.size())
                ? ad.local_pose[ji]
                : *(new JointTransform{});  // shouldn't happen

            Mat4 local = trs_to_mat4(jt.translation, jt.rotation, jt.scale);
            const std::int32_t parent = skel->joints[ji].parent_joint_index;
            if (parent >= 0 && static_cast<std::size_t>(parent) < jc) {
                ad.global_transforms[ji] =
                    ad.global_transforms[static_cast<std::size_t>(parent)] * local;
            } else {
                ad.global_transforms[ji] = local;
            }

            // Skinning matrix = global * inverse-bind
            Mat4 skin_mat =
                ad.global_transforms[ji] * skel->joints[ji].inverse_bind;
            ad.palette[ji] = palette_entry_from_mat4(skin_mat);
        }
    }

    // Fire event markers that fall in (prev_t, cur_t] (accounting for loop wrap).
    void fire_events(AnimatorData& ad, float prev_t, float cur_t, float duration) {
        for (const AnimEventMarker& m : ad.event_markers) {
            // Normal range
            bool fired = (m.time > prev_t && m.time <= cur_t);
            // Loop-wrap range: if loop wrapped, also check [0, cur_t]
            if (!fired && cur_t < prev_t) {
                fired = (m.time > prev_t && m.time <= duration)
                     || (m.time >= 0.0f && m.time <= cur_t);
            }
            if (fired) {
                AnimEvent ev;
                ev.marker_id  = m.marker_id;
                ev.time       = m.time;
                ev.loop_count = ad.loop_count;
                ad.pending_events.push_back(std::move(ev));
            }
        }
    }

    // Evaluate the locomotion 1D blend for the given speed.
    static float locomotion_alpha(const LocomotionBlend& lb, float speed,
                                   AnimClipHandle& clip_a, AnimClipHandle& clip_b) {
        if (speed <= 0.0f || lb.walk_speed <= 0.0f) {
            clip_a = lb.idle_clip; clip_b = lb.idle_clip; return 0.0f;
        }
        if (speed <= lb.walk_speed) {
            clip_a = lb.idle_clip; clip_b = lb.walk_clip;
            return speed / lb.walk_speed;
        }
        const float span = lb.run_speed - lb.walk_speed;
        if (span <= 0.0f || speed >= lb.run_speed) {
            clip_a = lb.run_clip; clip_b = lb.run_clip; return 0.0f;
        }
        clip_a = lb.walk_clip; clip_b = lb.run_clip;
        return (speed - lb.walk_speed) / span;
    }

    // Update one skeletal animator by fixed_dt.
    void tick_skeletal(AnimatorData& ad, float fixed_dt) {
        if (ad.state == AnimatorState::Idle ||
            ad.state == AnimatorState::Paused) { return; }

        const AnimClipData* clip = clip_data(ad.current_clip);
        if (!clip) { ad.state = AnimatorState::Idle; return; }

        const float duration = clip->duration > 0.0f ? clip->duration : 1.0f;

        // Save previous time for event firing.
        ad.prev_time = ad.time;
        const float prev_t = ad.time;

        // Cross-fade: advance the "from" clip.
        if (ad.state == AnimatorState::CrossFading) {
            const AnimClipData* from = clip_data(ad.fade_clip);
            if (from) {
                const float fd = from->duration > 0.0f ? from->duration : 1.0f;
                std::uint32_t fade_loop_count = 0;
                float fade_event_cursor = 0.0f;
                ad.fade_time = advance_time(
                    ad.fade_time, fixed_dt, ad.fade_speed, fd,
                    ad.fade_loop_mode, fade_loop_count, fade_event_cursor);
            }
            ad.fade_alpha = std::min(1.0f, ad.fade_alpha + fixed_dt / ad.fade_duration);
            if (ad.fade_alpha >= 1.0f) {
                ad.state      = AnimatorState::Playing;
                ad.fade_clip  = {};
                ad.fade_alpha = 1.0f;
            }
        }

        // Advance main time.
        ad.time = advance_time(ad.time, fixed_dt, ad.speed,
                                duration, ad.loop_mode,
                                ad.loop_count, ad.event_cursor);

        // Once mode: stop when end reached.
        if (ad.loop_mode == LoopMode::Once && ad.time >= duration) {
            ad.state = AnimatorState::Idle;
        }

        fire_events(ad, prev_t, ad.time, duration);

        // Prepare previous pose.
        ad.prev_local_pose = ad.local_pose;

        // Build local pose.
        const SkeletonData* skel = skeleton_data(ad.skeleton);
        if (!skel) { return; }
        fill_rest_pose(*skel, ad.local_pose);

        if (ad.has_locomotion) {
            // Locomotion blend: sample two clips and blend.
            AnimClipHandle ca, cb;
            float la = locomotion_alpha(ad.locomotion, ad.locomotion_speed, ca, cb);
            std::vector<JointTransform> pose_a = ad.local_pose;
            std::vector<JointTransform> pose_b = ad.local_pose;
            if (const AnimClipData* cda = clip_data(ca)) { sample_clip_into(*cda, ad.time, pose_a); }
            if (const AnimClipData* cdb = clip_data(cb)) { sample_clip_into(*cdb, ad.time, pose_b); }
            for (std::size_t ji = 0; ji < ad.local_pose.size(); ++ji) {
                if (ji < pose_a.size() && ji < pose_b.size()) {
                    ad.local_pose[ji] = blend_transforms(pose_a[ji], pose_b[ji], la);
                }
            }
        } else {
            sample_clip_into(*clip, ad.time, ad.local_pose);

            // Cross-fade: blend with "from" pose.
            if (ad.state == AnimatorState::CrossFading && ad.fade_clip.is_valid()) {
                if (const AnimClipData* from = clip_data(ad.fade_clip)) {
                    std::vector<JointTransform> from_pose;
                    fill_rest_pose(*skel, from_pose);
                    sample_clip_into(*from, ad.fade_time, from_pose);
                    for (std::size_t ji = 0; ji < ad.local_pose.size(); ++ji) {
                        if (ji < from_pose.size()) {
                            ad.local_pose[ji] = blend_transforms(
                                from_pose[ji], ad.local_pose[ji], ad.fade_alpha);
                        }
                    }
                }
            }
        }

        // Root motion extraction.
        if (ad.root_policy != RootMotionPolicy::Ignore &&
            ad.root_joint_index < ad.local_pose.size())
        {
            JointTransform& root_jt = ad.local_pose[ad.root_joint_index];
            const Vec3 cur_t = root_jt.translation;
            const Quat cur_r = root_jt.rotation;

            if (ad.root_policy == RootMotionPolicy::RequestClamped) {
                // Delta since last tick.
                const Vec3 desired_t = cur_t - ad.prev_root_t;
                const Quat desired_r = cur_r * inverse(ad.prev_root_r);
                ad.tick_seq++;
                ad.rm_result = {};
                ad.rm_result.desired_translation = desired_t;
                ad.rm_result.desired_rotation    = desired_r;
                ad.rm_result.has_request         = true;
                ad.rm_result.tick_sequence       = ad.tick_seq;
                ad.rm_acked                      = false;
                ad.rm_achieved_t                 = {};
                ad.rm_achieved_r                 = Quat::identity();

                // Keep unaccepted root motion in the pose. The gameplay
                // controller acknowledges only what it applied to the actor
                // body, so authored hip/root offsets and lean remain visible
                // while accepted locomotion is compensated out.
                root_jt.translation = cur_t - ad.root_consumed_t;
                root_jt.rotation    = normalize(inverse(ad.root_consumed_r) * cur_r);
            } else if (ad.root_policy == RootMotionPolicy::AnalyzeOnly) {
                // Expose delta without moving anything.
                const Vec3 desired_t = cur_t - ad.prev_root_t;
                const Quat desired_r = cur_r * inverse(ad.prev_root_r);
                ad.rm_result.desired_translation = desired_t;
                ad.rm_result.desired_rotation    = desired_r;
                ad.rm_result.has_request         = false;
            }

            ad.prev_root_t = cur_t;
            ad.prev_root_r = cur_r;
        }

        compute_palette(ad);
    }

    // Update one transform animator by fixed_dt.
    void tick_transform(AnimatorData& ad, float fixed_dt) {
        if (ad.transform_state != AnimatorState::Playing) { return; }
        const TransClipData* clip = trans_clip_data(ad.transform_clip);
        if (!clip) { ad.transform_state = AnimatorState::Idle; return; }

        const float dur = clip->duration > 0.0f ? clip->duration : 1.0f;
        std::uint32_t dummy_lc = 0;
        float dummy_ec = 0.0f;
        ad.transform_time = advance_time(
            ad.transform_time, fixed_dt, ad.transform_speed,
            dur, ad.transform_loop, dummy_lc, dummy_ec);
    }
};

// ============================================================
// AnimatorSystem public implementation
// ============================================================

AnimatorSystem::AnimatorSystem()  : impl_(std::make_unique<Impl>()) {}
AnimatorSystem::~AnimatorSystem() { shutdown(); }

void AnimatorSystem::shutdown() noexcept {
    impl_->skeletons.clear();
    impl_->anim_clips.clear();
    impl_->trans_clips.clear();
    impl_->animators.items.clear();
    impl_->animators.free_list.clear();
    impl_->sockets.items.clear();
    impl_->sockets.free_list.clear();
}

// ---- Registration -------------------------------------------------------

SkeletonHandle AnimatorSystem::register_skeleton(const ModelSkin& skin) {
    const std::uint32_t idx =
        static_cast<std::uint32_t>(impl_->skeletons.size());
    SkeletonData sd;
    sd.joints = skin.joints;
    impl_->skeletons.push_back(std::move(sd));
    return SkeletonHandle{idx + 1, 1};
}

AnimClipHandle AnimatorSystem::register_anim_clip(
    const ModelAnimClip& clip, SkeletonHandle /*skeleton*/)
{
    const std::uint32_t idx =
        static_cast<std::uint32_t>(impl_->anim_clips.size());
    AnimClipData cd;
    cd.duration   = clip.duration;
    cd.skin_index = clip.skin_index;
    cd.samplers   = clip.samplers;
    cd.channels   = clip.channels;
    impl_->anim_clips.push_back(std::move(cd));
    return AnimClipHandle{idx + 1, 1};
}

TransClipHandle AnimatorSystem::register_transform_clip(
    const ModelTransformClip& clip)
{
    const std::uint32_t idx =
        static_cast<std::uint32_t>(impl_->trans_clips.size());
    TransClipData td;
    td.duration = clip.duration;
    td.samplers = clip.samplers;
    td.channels = clip.channels;
    impl_->trans_clips.push_back(std::move(td));
    return TransClipHandle{idx + 1, 1};
}

// ---- Metadata -----------------------------------------------------------

float AnimatorSystem::clip_duration(AnimClipHandle clip) const noexcept {
    const AnimClipData* d = impl_->clip_data(clip);
    return d ? d->duration : 0.0f;
}

float AnimatorSystem::transform_clip_duration(TransClipHandle clip) const noexcept {
    const TransClipData* d = impl_->trans_clip_data(clip);
    return d ? d->duration : 0.0f;
}

std::uint32_t AnimatorSystem::skeleton_joint_count(SkeletonHandle skel) const noexcept {
    const SkeletonData* d = impl_->skeleton_data(skel);
    return d ? static_cast<std::uint32_t>(d->joints.size()) : 0u;
}

std::uint32_t AnimatorSystem::max_joint_palette_size() const noexcept {
    // Spec baseline: 128 joints per skinned draw (§11.3).
    return 128u;
}

// ---- Skeletal animator lifecycle ----------------------------------------

AnimatorHandle AnimatorSystem::create_animator(SkeletonHandle skeleton) {
    AnimatorHandle h = impl_->animators.alloc<AnimatorHandle>();
    AnimatorData* ad = impl_->animators.get(h);
    ad->type     = AnimatorType::Skeletal;
    ad->skeleton = skeleton;
    ad->state    = AnimatorState::Idle;
    ad->time     = 0.0f;
    ad->speed    = 1.0f;

    // Pre-size pose buffers.
    const SkeletonData* skel = impl_->skeleton_data(skeleton);
    if (skel) {
        Impl::fill_rest_pose(*skel, ad->local_pose);
        ad->prev_local_pose = ad->local_pose;
        ad->global_transforms.resize(skel->joints.size(), Mat4::identity());
        ad->palette.resize(skel->joints.size());
    }
    return h;
}

AnimatorHandle AnimatorSystem::create_transform_animator() {
    AnimatorHandle h = impl_->animators.alloc<AnimatorHandle>();
    AnimatorData* ad = impl_->animators.get(h);
    ad->type            = AnimatorType::Transform;
    ad->transform_state = AnimatorState::Idle;
    ad->transform_time  = 0.0f;
    ad->transform_speed = 1.0f;
    return h;
}

void AnimatorSystem::destroy_animator(AnimatorHandle handle) noexcept {
    impl_->animators.release(handle);
}

bool AnimatorSystem::animator_valid(AnimatorHandle handle) const noexcept {
    return impl_->animators.get(handle) != nullptr;
}

// ---- Playback control ---------------------------------------------------

void AnimatorSystem::play(AnimatorHandle handle, const PlaybackRequest& req) {
    AnimatorData* ad = impl_->animators.get(handle);
    if (!ad) { return; }
    ad->current_clip   = req.clip;
    ad->time           = req.start_time;
    ad->prev_time      = req.start_time;
    ad->speed          = req.speed;
    ad->loop_mode      = req.loop_mode;
    ad->loop_count     = 0;
    ad->event_cursor   = req.start_time;
    ad->state          = AnimatorState::Playing;
    ad->fade_clip      = {};
    ad->fade_time      = 0.0f;
    ad->fade_speed     = req.speed;
    ad->fade_loop_mode = req.loop_mode;
    ad->fade_alpha     = 1.0f;
}

void AnimatorSystem::stop(AnimatorHandle handle) noexcept {
    AnimatorData* ad = impl_->animators.get(handle);
    if (!ad) { return; }
    ad->state = AnimatorState::Idle;
    ad->time  = 0.0f;
}

void AnimatorSystem::pause(AnimatorHandle handle) noexcept {
    AnimatorData* ad = impl_->animators.get(handle);
    if (!ad || ad->state == AnimatorState::Idle) { return; }
    ad->state = AnimatorState::Paused;
}

void AnimatorSystem::resume(AnimatorHandle handle) noexcept {
    AnimatorData* ad = impl_->animators.get(handle);
    if (!ad || ad->state != AnimatorState::Paused) { return; }
    ad->state = AnimatorState::Playing;
}

void AnimatorSystem::restart(AnimatorHandle handle) noexcept {
    AnimatorData* ad = impl_->animators.get(handle);
    if (!ad) { return; }
    ad->time         = 0.0f;
    ad->loop_count   = 0;
    ad->event_cursor = 0.0f;
    if (ad->state == AnimatorState::Idle) { ad->state = AnimatorState::Playing; }
}

void AnimatorSystem::seek(AnimatorHandle handle, float time_seconds) noexcept {
    AnimatorData* ad = impl_->animators.get(handle);
    if (!ad) { return; }
    ad->time = time_seconds;
}

void AnimatorSystem::seek_normalized(AnimatorHandle handle, float t) noexcept {
    AnimatorData* ad = impl_->animators.get(handle);
    if (!ad) { return; }
    const AnimClipData* clip = impl_->clip_data(ad->current_clip);
    ad->time = clip ? t * clip->duration : 0.0f;
}

void AnimatorSystem::set_speed(AnimatorHandle handle, float speed) noexcept {
    AnimatorData* ad = impl_->animators.get(handle);
    if (ad) { ad->speed = speed; }
}

void AnimatorSystem::cross_fade(AnimatorHandle handle, const CrossFadeRequest& req) {
    AnimatorData* ad = impl_->animators.get(handle);
    if (!ad || !req.target_clip.is_valid()) { return; }
    ad->fade_clip      = ad->current_clip;
    ad->fade_time      = ad->time;
    ad->fade_speed     = ad->speed;
    ad->fade_loop_mode = ad->loop_mode;
    ad->current_clip   = req.target_clip;
    ad->time           = 0.0f;
    ad->loop_mode      = req.loop_mode;
    ad->speed          = req.speed;
    ad->fade_alpha     = 0.0f;  // start from "from" clip
    ad->fade_duration  = req.fade_duration > 0.0f ? req.fade_duration : 0.001f;
    ad->state          = AnimatorState::CrossFading;
}

// ---- Locomotion blend ---------------------------------------------------

void AnimatorSystem::set_locomotion_blend(AnimatorHandle handle,
                                           const LocomotionBlend& blend)
{
    AnimatorData* ad = impl_->animators.get(handle);
    if (!ad) { return; }
    ad->locomotion     = blend;
    ad->has_locomotion = true;
    if (!ad->current_clip.is_valid()) { ad->current_clip = blend.idle_clip; }
}

void AnimatorSystem::set_locomotion_speed(AnimatorHandle handle,
                                           float units_per_second) noexcept
{
    AnimatorData* ad = impl_->animators.get(handle);
    if (ad) { ad->locomotion_speed = units_per_second; }
}

// ---- State queries ------------------------------------------------------

AnimatorState AnimatorSystem::state(AnimatorHandle handle) const noexcept {
    const AnimatorData* ad = impl_->animators.get(handle);
    return ad ? ad->state : AnimatorState::Idle;
}

AnimatorPhase AnimatorSystem::phase(AnimatorHandle handle) const noexcept {
    const AnimatorData* ad = impl_->animators.get(handle);
    if (!ad) { return {}; }
    AnimatorPhase p;
    p.time       = ad->time;
    p.loop_count = ad->loop_count;
    const AnimClipData* clip = impl_->clip_data(ad->current_clip);
    if (clip && clip->duration > 0.0f) {
        p.normalized = ad->time / clip->duration;
    }
    return p;
}

AnimClipHandle AnimatorSystem::current_clip(AnimatorHandle handle) const noexcept {
    const AnimatorData* ad = impl_->animators.get(handle);
    return ad ? ad->current_clip : AnimClipHandle{};
}

// ---- Root motion --------------------------------------------------------

void AnimatorSystem::set_root_motion_policy(AnimatorHandle handle,
                                             RootMotionPolicy policy,
                                             std::uint32_t root_joint_index) noexcept {
    AnimatorData* ad = impl_->animators.get(handle);
    if (!ad) { return; }

    ad->root_policy = policy;
    ad->root_joint_index = root_joint_index;
    ad->rm_result = {};
    ad->tick_seq = 0;
    ad->root_consumed_t = {};
    ad->root_consumed_r = Quat::identity();
    ad->rm_acked = false;
    ad->rm_achieved_t = {};
    ad->rm_achieved_r = Quat::identity();
    if (root_joint_index < ad->local_pose.size()) {
        ad->prev_root_t = ad->local_pose[root_joint_index].translation;
        ad->prev_root_r = ad->local_pose[root_joint_index].rotation;
    } else {
        ad->prev_root_t = {};
        ad->prev_root_r = Quat::identity();
    }
}

void AnimatorSystem::acknowledge_root_motion(const RootMotionAck& ack) noexcept {
    AnimatorData* ad = impl_->animators.get(ack.animator);
    if (!ad) { return; }
    if (!ad->rm_result.has_request
            || ad->rm_acked
            || ad->rm_result.tick_sequence != ack.tick_sequence) {
        return;
    }
    ad->rm_acked = true;
    ad->rm_achieved_t = ack.achieved_translation;
    ad->rm_achieved_r = ack.achieved_rotation;
    ad->rm_result.achieved_translation = ack.achieved_translation;
    ad->rm_result.achieved_rotation    = ack.achieved_rotation;
    const Vec3 da = ack.achieved_translation;
    const Vec3 dd = ad->rm_result.desired_translation;
    ad->rm_result.rejected_translation = {dd.x - da.x, dd.y - da.y, dd.z - da.z};
    ad->root_consumed_t += da;
    ad->root_consumed_r = normalize(ack.achieved_rotation * ad->root_consumed_r);
    // Rejected rotation = desired * inverse(achieved)
    ad->rm_result.rejected_rotation =
        normalize(ad->rm_result.desired_rotation * inverse(ack.achieved_rotation));
    ad->rm_result.has_request = false;

    if (ad->root_policy == RootMotionPolicy::RequestClamped
            && ad->root_joint_index < ad->local_pose.size()) {
        JointTransform& root_jt = ad->local_pose[ad->root_joint_index];
        root_jt.translation = ad->prev_root_t - ad->root_consumed_t;
        root_jt.rotation = normalize(inverse(ad->root_consumed_r) * ad->prev_root_r);
        impl_->compute_palette(*ad);
    }
}

RootMotionResult AnimatorSystem::root_motion(AnimatorHandle handle) const noexcept {
    const AnimatorData* ad = impl_->animators.get(handle);
    return ad ? ad->rm_result : RootMotionResult{};
}

// ---- Joint queries and sockets ------------------------------------------

std::uint32_t AnimatorSystem::joint_count(AnimatorHandle handle) const noexcept {
    const AnimatorData* ad = impl_->animators.get(handle);
    if (!ad) { return 0u; }
    const SkeletonData* skel = impl_->skeleton_data(ad->skeleton);
    return skel ? static_cast<std::uint32_t>(skel->joints.size()) : 0u;
}

bool AnimatorSystem::find_joint(AnimatorHandle handle,
                                 std::string_view name,
                                 std::uint32_t& out_index) const noexcept
{
    const AnimatorData* ad = impl_->animators.get(handle);
    if (!ad) { return false; }
    const SkeletonData* skel = impl_->skeleton_data(ad->skeleton);
    if (!skel) { return false; }
    for (std::size_t i = 0; i < skel->joints.size(); ++i) {
        if (skel->joints[i].id.source_name == name) {
            out_index = static_cast<std::uint32_t>(i);
            return true;
        }
    }
    return false;
}

JointTransform AnimatorSystem::joint_local_transform(
    AnimatorHandle handle, std::uint32_t joint_index) const noexcept
{
    const AnimatorData* ad = impl_->animators.get(handle);
    if (!ad || joint_index >= ad->local_pose.size()) { return {}; }
    return ad->local_pose[joint_index];
}

JointTransform AnimatorSystem::joint_world_transform(
    AnimatorHandle handle, std::uint32_t joint_index) const noexcept
{
    const AnimatorData* ad = impl_->animators.get(handle);
    if (!ad || joint_index >= ad->global_transforms.size()) { return {}; }
    const Mat4& m = ad->global_transforms[joint_index];
    JointTransform jt;
    jt.translation = {m.columns[3].x, m.columns[3].y, m.columns[3].z};
    // Extract scale from column lengths.
    jt.scale.x = Vec3{m.columns[0].x, m.columns[0].y, m.columns[0].z}.length();
    jt.scale.y = Vec3{m.columns[1].x, m.columns[1].y, m.columns[1].z}.length();
    jt.scale.z = Vec3{m.columns[2].x, m.columns[2].y, m.columns[2].z}.length();
    // Extract rotation from normalized columns.
    if (jt.scale.x > 0.0f && jt.scale.y > 0.0f && jt.scale.z > 0.0f) {
        Mat3 rot{
            Vec3{m.columns[0].x / jt.scale.x, m.columns[0].y / jt.scale.x, m.columns[0].z / jt.scale.x},
            Vec3{m.columns[1].x / jt.scale.y, m.columns[1].y / jt.scale.y, m.columns[1].z / jt.scale.y},
            Vec3{m.columns[2].x / jt.scale.z, m.columns[2].y / jt.scale.z, m.columns[2].z / jt.scale.z},
        };
        jt.rotation = quat_from_mat3(rot);
    }
    return jt;
}

// ---- Palette ------------------------------------------------------------

const JointPaletteEntry* AnimatorSystem::joint_palette(AnimatorHandle handle) const noexcept {
    const AnimatorData* ad = impl_->animators.get(handle);
    if (!ad || ad->palette.empty()) { return nullptr; }
    return ad->palette.data();
}

std::uint32_t AnimatorSystem::joint_palette_count(AnimatorHandle handle) const noexcept {
    const AnimatorData* ad = impl_->animators.get(handle);
    return ad ? static_cast<std::uint32_t>(ad->palette.size()) : 0u;
}

// ---- Socket attachments -------------------------------------------------

SocketHandle AnimatorSystem::create_socket(const SocketDesc& desc) {
    SocketHandle h = impl_->sockets.alloc<SocketHandle>();
    SocketData* sd = impl_->sockets.get(h);
    sd->animator     = desc.animator;
    sd->joint_index  = desc.joint_index;
    sd->local_offset = desc.local_offset;
    return h;
}

void AnimatorSystem::destroy_socket(SocketHandle handle) noexcept {
    impl_->sockets.release(handle);
}

bool AnimatorSystem::socket_valid(SocketHandle handle) const noexcept {
    return impl_->sockets.get(handle) != nullptr;
}

Mat4 AnimatorSystem::socket_world_transform(SocketHandle handle) const noexcept {
    const SocketData* sd = impl_->sockets.get(handle);
    if (!sd) { return Mat4::identity(); }
    const AnimatorData* ad = impl_->animators.get(sd->animator);
    if (!ad || sd->joint_index >= ad->global_transforms.size()) {
        return sd->local_offset;
    }
    return ad->global_transforms[sd->joint_index] * sd->local_offset;
}

// ---- Transform animator -------------------------------------------------

void AnimatorSystem::play_transform(AnimatorHandle handle, TransClipHandle clip,
                                     LoopMode loop, float speed)
{
    AnimatorData* ad = impl_->animators.get(handle);
    if (!ad) { return; }
    ad->transform_clip  = clip;
    ad->transform_time  = 0.0f;
    ad->transform_loop  = loop;
    ad->transform_speed = speed;
    ad->transform_state = AnimatorState::Playing;
}

void AnimatorSystem::stop_transform(AnimatorHandle handle) noexcept {
    AnimatorData* ad = impl_->animators.get(handle);
    if (ad) { ad->transform_state = AnimatorState::Idle; }
}

void AnimatorSystem::seek_transform(AnimatorHandle handle, float time_seconds) noexcept {
    AnimatorData* ad = impl_->animators.get(handle);
    if (ad) { ad->transform_time = time_seconds; }
}

AnimatorPhase AnimatorSystem::transform_phase(AnimatorHandle handle) const noexcept {
    const AnimatorData* ad = impl_->animators.get(handle);
    if (!ad) { return {}; }
    AnimatorPhase p;
    p.time = ad->transform_time;
    const TransClipData* clip = impl_->trans_clip_data(ad->transform_clip);
    if (clip && clip->duration > 0.0f) {
        p.normalized = ad->transform_time / clip->duration;
    }
    return p;
}

// ---- Events -------------------------------------------------------------

std::vector<AnimEvent> AnimatorSystem::drain_events(AnimatorHandle handle) {
    AnimatorData* ad = impl_->animators.get(handle);
    if (!ad) { return {}; }
    std::vector<AnimEvent> out = std::move(ad->pending_events);
    ad->pending_events.clear();
    return out;
}

// ---- Update loop --------------------------------------------------------

void AnimatorSystem::update(float fixed_dt) {
    for (AnimatorData& ad : impl_->animators.items) {
        if (!ad.alive) { continue; }
        if (ad.type == AnimatorType::Skeletal) {
            impl_->tick_skeletal(ad, fixed_dt);
        } else {
            impl_->tick_transform(ad, fixed_dt);
        }
    }
}

void AnimatorSystem::update_presentation(float alpha) {
    // Blend prev and current local poses → recompute palette for rendering.
    for (AnimatorData& ad : impl_->animators.items) {
        if (!ad.alive || ad.type != AnimatorType::Skeletal) { continue; }
        if (ad.local_pose.empty() || ad.prev_local_pose.size() != ad.local_pose.size()) { continue; }

        // Temporarily blend into local_pose for palette recompute.
        std::vector<JointTransform> blended = ad.local_pose;
        for (std::size_t ji = 0; ji < blended.size(); ++ji) {
            blended[ji] = blend_transforms(
                ad.prev_local_pose[ji], ad.local_pose[ji], alpha);
        }
        // Propagate and rebuild palette from blended pose.
        const SkeletonData* skel = impl_->skeleton_data(ad.skeleton);
        if (!skel) { continue; }
        for (std::size_t ji = 0; ji < skel->joints.size(); ++ji) {
            Mat4 local = trs_to_mat4(
                blended[ji].translation, blended[ji].rotation, blended[ji].scale);
            const std::int32_t parent = skel->joints[ji].parent_joint_index;
            if (parent >= 0 && static_cast<std::size_t>(parent) < ad.global_transforms.size()) {
                ad.global_transforms[ji] =
                    ad.global_transforms[static_cast<std::size_t>(parent)] * local;
            } else {
                ad.global_transforms[ji] = local;
            }
            ad.palette[ji] = palette_entry_from_mat4(
                ad.global_transforms[ji] * skel->joints[ji].inverse_bind);
        }
    }
}

}  // namespace mgl3d
