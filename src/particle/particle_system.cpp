// ============================================================
// particle_system.cpp — ParticleSystem implementation (E5c)
// ============================================================

#include <mgl3d/particle.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace mgl3d {

// ============================================================
// RNG helpers
// ============================================================

namespace {

static std::uint32_t xorshift32(std::uint32_t& state) noexcept {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static float rand_f(std::uint32_t& s) noexcept {
    return static_cast<float>(xorshift32(s) & 0x00FFFFFFu) / 16777215.0f;
}

static float rand_range(std::uint32_t& s, float lo, float hi) noexcept {
    return lo + rand_f(s) * (hi - lo);
}

static float smoothstep01(float value) noexcept {
    const float t = std::clamp(value, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Global counter for nondeterministic seeds
static std::uint32_t g_seed_counter = 1u;

} // namespace

// ============================================================
// ParticlePool — SoA pre-allocated particle storage
// ============================================================

struct ParticlePool {
    std::vector<Vec3>          positions;
    std::vector<Vec3>          velocities;
    std::vector<float>         lifetime_remaining;
    std::vector<float>         lifetime_total;
    std::vector<float>         size;
    std::vector<Color>         color;
    std::vector<float>         opacity;
    std::vector<float>         rotation;
    std::vector<float>         angular_velocity;
    std::vector<std::uint32_t> atlas_frame;
    std::vector<float>         atlas_frame_time;
    std::vector<float>         drag_coefficient;
    std::vector<float>         turbulence_phase;
    std::vector<bool>          alive;
    std::vector<std::uint32_t> free_slots;
    std::vector<std::uint32_t> active_slots;
    std::vector<std::uint32_t> active_slot_positions;
    std::uint32_t capacity{0};
    std::uint32_t live_count{0};

    // Render snapshot
    std::vector<ParticleRenderEntry> render_entries;
    std::uint32_t render_count{0};

    void initialize(std::uint32_t cap) {
        capacity = cap;
        positions.assign(cap, Vec3{});
        velocities.assign(cap, Vec3{});
        lifetime_remaining.assign(cap, 0.0f);
        lifetime_total.assign(cap, 1.0f);
        size.assign(cap, 1.0f);
        color.assign(cap, Color::white());
        opacity.assign(cap, 1.0f);
        rotation.assign(cap, 0.0f);
        angular_velocity.assign(cap, 0.0f);
        atlas_frame.assign(cap, 0u);
        atlas_frame_time.assign(cap, 0.0f);
        drag_coefficient.assign(cap, 0.0f);
        turbulence_phase.assign(cap, 0.0f);
        alive.assign(cap, false);
        active_slots.clear();
        active_slots.reserve(cap);
        active_slot_positions.assign(cap, std::numeric_limits<std::uint32_t>::max());
        render_entries.resize(cap);
        render_count = 0;
        live_count = 0;

        // Fill free_slots in reverse order so slot 0 is the first allocated
        free_slots.resize(cap);
        for (std::uint32_t i = 0; i < cap; ++i) {
            free_slots[i] = cap - 1u - i;
        }
    }

    void clear_all() {
        for (std::uint32_t i : active_slots) {
            alive[i] = false;
            active_slot_positions[i] = std::numeric_limits<std::uint32_t>::max();
            free_slots.push_back(i);
        }
        active_slots.clear();
        live_count = 0;
        render_count = 0;
    }

    // Kill a specific slot and reclaim it
    void kill_slot(std::uint32_t idx) {
        if (!alive[idx]) { return; }
        alive[idx] = false;
        free_slots.push_back(idx);
        if (live_count > 0) { --live_count; }

        const std::uint32_t pos = active_slot_positions[idx];
        if (pos < active_slots.size() && active_slots[pos] == idx) {
            const std::uint32_t last = active_slots.back();
            active_slots[pos] = last;
            active_slot_positions[last] = pos;
            active_slots.pop_back();
        }
        active_slot_positions[idx] = std::numeric_limits<std::uint32_t>::max();
    }
};

// ============================================================
// EmitterInstance
// ============================================================

struct EmitterInstance {
    bool                alive{false};
    bool                playing{false};
    bool                paused{false};
    bool                stop_emission{false};
    bool                enabled{true};
    EmitterResourceHandle resource{};
    Mat4                  world_transform{Mat4::identity()};
    float                 time{0.0f};
    float                 emission_accumulator{0.0f};
    std::uint32_t         rng_state{0};
    std::uint32_t         spawned_total{0};
    std::uint32_t         dropped_total{0};
    std::uint32_t         expired_total{0};
    std::vector<float>    burst_trigger_times; // copy from resource; set to inf when fired
    std::uint32_t         pending_burst_count{0}; // for explicit bursts
    std::uint32_t         submission_count{0};
    ParticlePool          pool;
};

// ============================================================
// Spawn helpers
// ============================================================

namespace {

// Build orthonormal frame around dir (dir should be normalized)
void build_frame(Vec3 dir, Vec3& tangent, Vec3& bitangent) noexcept {
    // Pick a helper vector that is not parallel to dir
    Vec3 helper = (std::abs(dir.y) < 0.9f) ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 0.0f, 0.0f};
    tangent   = normalize(cross(dir, helper));
    bitangent = cross(dir, tangent);
}

Vec3 spawn_position(const SpawnShapeDesc& shape, std::uint32_t& rng) noexcept {
    switch (shape.type) {
        case SpawnShape::Point:
            return shape.center;

        case SpawnShape::Segment: {
            float t = rand_f(rng);
            Vec3 p = {
                shape.seg_a.x + (shape.seg_b.x - shape.seg_a.x) * t,
                shape.seg_a.y + (shape.seg_b.y - shape.seg_a.y) * t,
                shape.seg_a.z + (shape.seg_b.z - shape.seg_a.z) * t
            };
            return p + shape.center;
        }

        case SpawnShape::Box: {
            float rx = rand_range(rng, -shape.half_extents.x, shape.half_extents.x);
            float ry = rand_range(rng, -shape.half_extents.y, shape.half_extents.y);
            float rz = rand_range(rng, -shape.half_extents.z, shape.half_extents.z);
            return {shape.center.x + rx, shape.center.y + ry, shape.center.z + rz};
        }

        case SpawnShape::Circle: {
            float angle = rand_f(rng) * 6.2831853f;
            float r = rand_range(rng, shape.inner_radius, shape.radius);
            return {
                shape.center.x + r * std::cos(angle),
                shape.center.y,
                shape.center.z + r * std::sin(angle)
            };
        }

        case SpawnShape::Sphere: {
            // Uniform spherical distribution
            float theta = std::acos(1.0f - 2.0f * rand_f(rng));
            float phi   = rand_f(rng) * 6.2831853f;
            float r     = rand_range(rng, 0.0f, shape.radius);
            float sin_t = std::sin(theta);
            return {
                shape.center.x + r * sin_t * std::cos(phi),
                shape.center.y + r * std::cos(theta),
                shape.center.z + r * sin_t * std::sin(phi)
            };
        }

        case SpawnShape::Shell: {
            // Surface of sphere at radius
            float theta = std::acos(1.0f - 2.0f * rand_f(rng));
            float phi   = rand_f(rng) * 6.2831853f;
            float sin_t = std::sin(theta);
            float r     = shape.radius;
            return {
                shape.center.x + r * sin_t * std::cos(phi),
                shape.center.y + r * std::cos(theta),
                shape.center.z + r * sin_t * std::sin(phi)
            };
        }
    }
    return shape.center;
}

Vec3 spawn_direction(Vec3 dir, float spread_angle, std::uint32_t& rng) noexcept {
    // Normalize direction
    float len = dir.length();
    if (len < 1e-6f) {
        dir = {0.0f, 1.0f, 0.0f};
    } else {
        dir = dir * (1.0f / len);
    }

    if (spread_angle <= 0.0f) { return dir; }

    float cos_max   = std::cos(spread_angle);
    float cos_theta = 1.0f - rand_f(rng) * (1.0f - cos_max);
    float sin_theta = std::sqrt(std::max(0.0f, 1.0f - cos_theta * cos_theta));
    float phi       = rand_f(rng) * 6.2831853f;

    // Local direction (treating +Y as cone axis)
    Vec3 local_dir = {sin_theta * std::cos(phi), cos_theta, sin_theta * std::sin(phi)};

    // Build frame around dir so that +Y maps to dir
    Vec3 tangent, bitangent;
    build_frame(dir, tangent, bitangent);

    // Rotate: result = local_dir.x * tangent + local_dir.y * dir + local_dir.z * bitangent
    return {
        local_dir.x * tangent.x   + local_dir.y * dir.x   + local_dir.z * bitangent.x,
        local_dir.x * tangent.y   + local_dir.y * dir.y   + local_dir.z * bitangent.y,
        local_dir.x * tangent.z   + local_dir.y * dir.z   + local_dir.z * bitangent.z
    };
}

} // namespace

// ============================================================
// ParticleSystem::Impl
// ============================================================

struct ParticleSystem::Impl {
    HandlePool<EmitterResourceTag> resource_pool;
    std::vector<EmitterResourceDesc> resources;

    HandlePool<EmitterTag> emitter_pool;
    std::vector<EmitterInstance> emitters;

    ParticleQualitySettings quality_settings;

    // Helper: get resource by handle (returns nullptr if invalid)
    const EmitterResourceDesc* get_resource(EmitterResourceHandle h) const noexcept {
        if (!resource_pool.is_valid(h)) { return nullptr; }
        if (h.index >= static_cast<std::uint32_t>(resources.size())) { return nullptr; }
        return &resources[h.index];
    }

    // Helper: get emitter instance by handle
    EmitterInstance* get_emitter(EmitterHandle h) noexcept {
        if (!emitter_pool.is_valid(h)) { return nullptr; }
        if (h.index >= static_cast<std::uint32_t>(emitters.size())) { return nullptr; }
        auto& e = emitters[h.index];
        if (!e.alive) { return nullptr; }
        return &e;
    }

    const EmitterInstance* get_emitter(EmitterHandle h) const noexcept {
        if (!emitter_pool.is_valid(h)) { return nullptr; }
        if (h.index >= static_cast<std::uint32_t>(emitters.size())) { return nullptr; }
        const auto& e = emitters[h.index];
        if (!e.alive) { return nullptr; }
        return &e;
    }

    // Spawn a single particle into pool using resource desc
    void spawn_particle(EmitterInstance& inst, const EmitterResourceDesc& desc) noexcept {
        auto& pool = inst.pool;

        // Overflow check
        if (pool.free_slots.empty()) {
            switch (desc.overflow_policy) {
                case OverflowPolicy::DropNewest:
                case OverflowPolicy::ReduceEmission:
                    ++inst.dropped_total;
                    return;

                case OverflowPolicy::DropOldest: {
                    // Find oldest alive particle (highest normalized age)
                    std::uint32_t oldest_idx = std::numeric_limits<std::uint32_t>::max();
                    float oldest_age = -1.0f;
                    for (std::uint32_t i : pool.active_slots) {
                        float total = pool.lifetime_total[i];
                        float age = (total > 0.0f)
                            ? (1.0f - pool.lifetime_remaining[i] / total)
                            : 1.0f;
                        if (age > oldest_age) {
                            oldest_age = age;
                            oldest_idx = i;
                        }
                    }
                    if (oldest_idx == std::numeric_limits<std::uint32_t>::max()) {
                        ++inst.dropped_total;
                        return;
                    }
                    pool.kill_slot(oldest_idx);
                    ++inst.expired_total; // counts as forced expiry
                    break;
                }
            }
        }

        if (pool.free_slots.empty()) {
            ++inst.dropped_total;
            return;
        }

        std::uint32_t slot = pool.free_slots.back();
        pool.free_slots.pop_back();
        pool.alive[slot] = true;
        pool.active_slot_positions[slot] = static_cast<std::uint32_t>(pool.active_slots.size());
        pool.active_slots.push_back(slot);
        ++pool.live_count;
        ++inst.spawned_total;

        // Lifetime
        float lt = rand_range(inst.rng_state, desc.lifetime.min, desc.lifetime.max);
        if (lt < 0.001f) { lt = 0.001f; }
        pool.lifetime_remaining[slot] = lt;
        pool.lifetime_total[slot]     = lt;

        // Position: local or world
        Vec3 local_pos = spawn_position(desc.spawn_shape, inst.rng_state);
        if (desc.simulation_space == SimulationSpace::World) {
            pool.positions[slot] = transform_point(inst.world_transform, local_pos);
        } else {
            pool.positions[slot] = local_pos;
        }

        // Velocity
        Vec3 dir = spawn_direction(desc.direction, desc.spread_angle, inst.rng_state);
        float spd = rand_range(inst.rng_state, desc.speed.min, desc.speed.max);
        pool.velocities[slot] = dir * spd;

        // Visual initial
        float sz = rand_range(inst.rng_state, desc.initial_size.min, desc.initial_size.max);
        pool.size[slot]    = sz;
        pool.color[slot]   = desc.color_start;
        float op_start = rand_range(inst.rng_state, desc.opacity_start.min, desc.opacity_start.max);
        pool.opacity[slot] = op_start;
        float rot_init = rand_range(inst.rng_state, desc.rotation_initial.min, desc.rotation_initial.max);
        pool.rotation[slot] = rot_init;
        float ang_vel = rand_range(inst.rng_state, desc.angular_velocity.min, desc.angular_velocity.max);
        pool.angular_velocity[slot] = ang_vel;
        pool.drag_coefficient[slot] = rand_range(inst.rng_state, desc.drag.min, desc.drag.max);
        pool.turbulence_phase[slot] = rand_f(inst.rng_state) * 6.2831853f;

        // Atlas
        std::uint32_t total_frames = desc.atlas.cols * desc.atlas.rows;
        if (total_frames == 0) { total_frames = 1; }
        std::uint32_t start = desc.atlas.start_frame % total_frames;
        if (desc.atlas.randomize_start) {
            // Random frame in [0, total_frames)
            std::uint32_t rf = xorshift32(inst.rng_state) % total_frames;
            start = rf;
        }
        pool.atlas_frame[slot]      = start;
        pool.atlas_frame_time[slot] = 0.0f;
    }

    void update_emitter(EmitterInstance& inst, float dt, ParticleTimeDomain domain) noexcept {
        const EmitterResourceDesc* desc_ptr = get_resource(inst.resource);
        if (!desc_ptr) { return; }
        const EmitterResourceDesc& desc = *desc_ptr;
        auto& pool = inst.pool;

        // Check time domain
        if (desc.time_domain != domain) { return; }

        // Quality tier skip
        if (quality_settings.tier == DensityTier::Disabled) {
            pool.clear_all();
            return;
        }
        if (quality_settings.disable_decorative && desc.readability == ReadabilityTier::Decorative) {
            pool.clear_all();
            return;
        }

        if (!inst.enabled) {
            pool.clear_all();
            return;
        }
        if (!inst.playing || inst.paused) { return; }

        inst.time += dt;

        // ---- Timed bursts ----
        if (desc.emission_modes & static_cast<std::uint8_t>(EmissionMode::Burst)) {
            for (std::size_t i = 0; i < desc.bursts.size(); ++i) {
                if (i < inst.burst_trigger_times.size()
                    && inst.burst_trigger_times[i] < std::numeric_limits<float>::max() * 0.5f
                    && inst.time >= desc.bursts[i].time)
                {
                    // Fire burst
                    float scale = quality_settings.burst_count_scale;
                    auto raw_count = static_cast<std::uint32_t>(
                        static_cast<float>(desc.bursts[i].count) * scale + 0.5f);
                    for (std::uint32_t k = 0; k < raw_count; ++k) {
                        if (!inst.stop_emission) {
                            spawn_particle(inst, desc);
                        }
                    }
                    inst.burst_trigger_times[i] = std::numeric_limits<float>::infinity();
                }
            }
        }

        // ---- Continuous emission ----
        if (!inst.stop_emission
            && (desc.emission_modes & static_cast<std::uint8_t>(EmissionMode::Continuous)))
        {
            float rate = desc.emission_rate * quality_settings.rate_scale;
            inst.emission_accumulator += rate * dt;
            while (inst.emission_accumulator >= 1.0f) {
                spawn_particle(inst, desc);
                inst.emission_accumulator -= 1.0f;
            }
        }

        // ---- Explicit burst queue ----
        if (desc.emission_modes & static_cast<std::uint8_t>(EmissionMode::ExplicitBurst)) {
            while (inst.pending_burst_count > 0) {
                spawn_particle(inst, desc);
                --inst.pending_burst_count;
            }
        } else {
            // Still drain the pending burst even if mode bit not set (burst() was called explicitly)
            while (inst.pending_burst_count > 0) {
                spawn_particle(inst, desc);
                --inst.pending_burst_count;
            }
        }

        // ---- Simulate alive particles and build render entries ----
        pool.render_count = 0;
        for (std::size_t live_i = 0; live_i < pool.active_slots.size(); ) {
            const std::uint32_t i = pool.active_slots[live_i];

            float lt_rem   = pool.lifetime_remaining[i];
            float lt_total = pool.lifetime_total[i];

            lt_rem -= dt;
            if (lt_rem <= 0.0f) {
                pool.kill_slot(i);
                ++inst.expired_total;
                continue;
            }

            // Motion
            Vec3 pos = pool.positions[i];
            Vec3 vel = pool.velocities[i];

            const float age_seconds = std::max(0.0f, lt_total - lt_rem);
            const float phase = pool.turbulence_phase[i]
                + std::max(0.0f, desc.turbulence_frequency) * age_seconds;
            const Vec3 turbulence{
                std::sin(phase),
                0.15f * std::sin(phase * 0.73f + 1.7f),
                std::cos(phase * 1.13f + 0.4f)
            };
            const Vec3 frame_acceleration{
                desc.acceleration.x + turbulence.x * desc.turbulence_strength,
                desc.acceleration.y + turbulence.y * desc.turbulence_strength,
                desc.acceleration.z + turbulence.z * desc.turbulence_strength
            };

            pos = {pos.x + vel.x * dt, pos.y + vel.y * dt, pos.z + vel.z * dt};
            vel = {
                vel.x + frame_acceleration.x * dt,
                vel.y + frame_acceleration.y * dt,
                vel.z + frame_acceleration.z * dt
            };

            const float drag_coeff = std::max(0.0f, pool.drag_coefficient[i]);
            float drag_factor = std::max(0.0f, 1.0f - drag_coeff * dt);
            vel = {vel.x * drag_factor, vel.y * drag_factor, vel.z * drag_factor};

            pool.positions[i]  = pos;
            pool.velocities[i] = vel;

            // Normalized lifetime [0=born, 1=dying]
            float t = (lt_total > 0.0f) ? (1.0f - lt_rem / lt_total) : 1.0f;
            t = std::max(0.0f, std::min(1.0f, t));

            // Visual interpolation
            // Size: lerp between initial_size and a "final size" — use initial_size for born,
            // and we want to scale based on t. The spec says RangeF initial_size.
            // Interpret: size_at_birth = rand in [initial_size.min, initial_size.max]
            // and keep it constant (we already set it at spawn). Just use stored size.
            // Actually the spec says "linearly interpolated over lifetime" for color/opacity.
            // For size, the spec only says initial_size, so we keep it constant.
            // Color
            pool.color[i] = lerp(desc.color_start, desc.color_end, t);

            // Opacity: lerp from opacity_start range to opacity_end range (use midpoints for sim)
            float op_s = (desc.opacity_start.min + desc.opacity_start.max) * 0.5f;
            float op_e = (desc.opacity_end.min   + desc.opacity_end.max)   * 0.5f;
            float fade_in = 1.0f;
            if (desc.fade_in_fraction > 0.0f) {
                fade_in = smoothstep01(t / std::min(desc.fade_in_fraction, 0.95f));
            }
            pool.opacity[i] = (op_s + (op_e - op_s) * t) * fade_in;

            // Rotation
            pool.rotation[i] += pool.angular_velocity[i] * dt;

            // Atlas
            std::uint32_t total_frames = desc.atlas.cols * desc.atlas.rows;
            if (total_frames == 0) { total_frames = 1; }
            if (desc.atlas.sequential && total_frames > 1) {
                pool.atlas_frame_time[i] += desc.atlas.frame_rate * dt;
                while (pool.atlas_frame_time[i] >= 1.0f) {
                    pool.atlas_frame_time[i] -= 1.0f;
                    std::uint32_t next = pool.atlas_frame[i] + 1;
                    if (next >= total_frames) {
                        if (desc.atlas.loop) {
                            next = desc.atlas.start_frame % total_frames;
                        } else {
                            next = total_frames - 1;
                        }
                    }
                    pool.atlas_frame[i] = next;
                }
            }

            pool.lifetime_remaining[i] = lt_rem;

            ParticleRenderEntry& entry = pool.render_entries[pool.render_count];

            if (desc.simulation_space == SimulationSpace::World) {
                entry.position = pool.positions[i];
            } else {
                // Transform from local to world
                entry.position = transform_point(inst.world_transform, pool.positions[i]);
            }

            const float total = pool.lifetime_total[i];
            const float age = total > 0.0f
                ? std::clamp(1.0f - pool.lifetime_remaining[i] / total, 0.0f, 1.0f)
                : 1.0f;
            const float size_scale = 1.0f
                + (std::max(0.0f, desc.end_size_scale) - 1.0f) * smoothstep01(age);
            entry.size        = pool.size[i] * size_scale;
            entry.color       = pool.color[i];
            entry.opacity     = pool.opacity[i];
            entry.rotation    = pool.rotation[i];
            entry.atlas_frame = pool.atlas_frame[i];

            ++pool.render_count;
            ++live_i;
        }

        ++inst.submission_count;
    }

    void do_update(float dt, ParticleTimeDomain domain) noexcept {
        for (std::size_t i = 0; i < emitters.size(); ++i) {
            EmitterInstance& inst = emitters[i];
            if (!inst.alive) { continue; }
            update_emitter(inst, dt, domain);
        }
    }
};

// ============================================================
// ParticleSystem public API
// ============================================================

ParticleSystem::ParticleSystem() : impl_(std::make_unique<Impl>()) {}

ParticleSystem::~ParticleSystem() {
    shutdown();
}

void ParticleSystem::shutdown() noexcept {
    if (!impl_) { return; }
    impl_->emitters.clear();
    impl_->emitter_pool.clear();
    impl_->resources.clear();
    impl_->resource_pool.clear();
}

// ---- Resource registration ----

EmitterResourceHandle ParticleSystem::register_emitter_resource(EmitterResourceDesc desc) {
    EmitterResourceHandle h = impl_->resource_pool.acquire();
    // Grow if needed
    if (h.index >= static_cast<std::uint32_t>(impl_->resources.size())) {
        impl_->resources.resize(h.index + 1u);
    }
    desc.end_size_scale = std::max(0.0f, desc.end_size_scale);
    desc.fade_in_fraction = std::clamp(desc.fade_in_fraction, 0.0f, 0.95f);
    desc.turbulence_strength = std::max(0.0f, desc.turbulence_strength);
    desc.turbulence_frequency = std::max(0.0f, desc.turbulence_frequency);
    desc.aspect_ratio = std::clamp(desc.aspect_ratio, 0.05f, 20.0f);
    desc.atlas.cols = std::max(1u, desc.atlas.cols);
    desc.atlas.rows = std::max(1u, desc.atlas.rows);
    impl_->resources[h.index] = std::move(desc);
    return h;
}

void ParticleSystem::release_emitter_resource(EmitterResourceHandle h) noexcept {
    impl_->resource_pool.release(h);
}

bool ParticleSystem::resource_valid(EmitterResourceHandle h) const noexcept {
    return impl_->resource_pool.is_valid(h);
}

// ---- Emitter lifecycle ----

EmitterHandle ParticleSystem::create_emitter(EmitterResourceHandle resource) {
    if (!impl_->resource_pool.is_valid(resource)) {
        return EmitterHandle{};
    }

    const EmitterResourceDesc& desc = impl_->resources[resource.index];

    EmitterHandle h = impl_->emitter_pool.acquire();
    if (h.index >= static_cast<std::uint32_t>(impl_->emitters.size())) {
        impl_->emitters.resize(h.index + 1u);
    }

    EmitterInstance& inst = impl_->emitters[h.index];
    inst = EmitterInstance{};
    inst.alive    = true;
    inst.resource = resource;

    // Seed RNG
    std::uint32_t seed = desc.seed;
    if (seed == 0u) {
        seed = ++g_seed_counter;
    }
    inst.rng_state = seed;

    // Compute effective capacity with quality scaling
    auto eff_cap = static_cast<std::uint32_t>(
        static_cast<float>(desc.max_particles) * impl_->quality_settings.capacity_scale + 0.5f);
    if (eff_cap == 0u) { eff_cap = 1u; }

    inst.pool.initialize(eff_cap);

    // Copy burst trigger times
    inst.burst_trigger_times.resize(desc.bursts.size());
    for (std::size_t i = 0; i < desc.bursts.size(); ++i) {
        inst.burst_trigger_times[i] = desc.bursts[i].time;
    }

    return h;
}

void ParticleSystem::destroy_emitter(EmitterHandle h) noexcept {
    EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return; }
    inst->alive = false;
    inst->pool  = ParticlePool{};
    impl_->emitter_pool.release(h);
}

bool ParticleSystem::emitter_valid(EmitterHandle h) const noexcept {
    return impl_->emitter_pool.is_valid(h);
}

// ---- Transform ----

void ParticleSystem::set_emitter_transform(EmitterHandle h, const Mat4& world_transform) noexcept {
    EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return; }
    inst->world_transform = world_transform;
}

Mat4 ParticleSystem::emitter_transform(EmitterHandle h) const noexcept {
    const EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return Mat4::identity(); }
    return inst->world_transform;
}

// ---- Playback controls ----

void ParticleSystem::start(EmitterHandle h) noexcept {
    EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return; }
    inst->playing = true;
    inst->paused  = false;
    inst->stop_emission = false;
}

void ParticleSystem::stop_emitting(EmitterHandle h) noexcept {
    EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return; }
    inst->stop_emission = true;
}

void ParticleSystem::stop_and_clear(EmitterHandle h) noexcept {
    EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return; }
    inst->playing = false;
    inst->paused  = false;
    inst->stop_emission = true;
    inst->emission_accumulator = 0.0f;
    inst->pool.clear_all();
}

void ParticleSystem::pause(EmitterHandle h) noexcept {
    EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return; }
    if (inst->playing) {
        inst->paused = true;
    }
}

void ParticleSystem::resume(EmitterHandle h) noexcept {
    EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return; }
    inst->paused = false;
}

void ParticleSystem::restart(EmitterHandle h) noexcept {
    EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return; }

    // Re-initialize burst times
    const EmitterResourceDesc* desc = impl_->get_resource(inst->resource);
    if (desc) {
        inst->burst_trigger_times.resize(desc->bursts.size());
        for (std::size_t i = 0; i < desc->bursts.size(); ++i) {
            inst->burst_trigger_times[i] = desc->bursts[i].time;
        }
    }

    inst->time                 = 0.0f;
    inst->emission_accumulator = 0.0f;
    inst->playing              = true;
    inst->paused               = false;
    inst->stop_emission        = false;
    inst->pool.clear_all();
}

void ParticleSystem::seek_to_zero(EmitterHandle h) noexcept {
    EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return; }
    inst->time                 = 0.0f;
    inst->emission_accumulator = 0.0f;

    const EmitterResourceDesc* desc = impl_->get_resource(inst->resource);
    if (desc) {
        inst->burst_trigger_times.resize(desc->bursts.size());
        for (std::size_t i = 0; i < desc->bursts.size(); ++i) {
            inst->burst_trigger_times[i] = desc->bursts[i].time;
        }
    }
}

void ParticleSystem::burst(EmitterHandle h, std::uint32_t count) noexcept {
    EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return; }
    if (count == 0) {
        // Use resource burst default (first burst entry count if any)
        const EmitterResourceDesc* desc = impl_->get_resource(inst->resource);
        if (desc && !desc->bursts.empty()) {
            count = desc->bursts[0].count;
        } else {
            count = 1u;
        }
    }
    inst->pending_burst_count += count;
}

void ParticleSystem::set_enabled(EmitterHandle h, bool enabled) noexcept {
    EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return; }
    inst->enabled = enabled;
}

bool ParticleSystem::is_playing(EmitterHandle h) const noexcept {
    const EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return false; }
    return inst->playing && !inst->paused;
}

bool ParticleSystem::is_paused(EmitterHandle h) const noexcept {
    const EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return false; }
    return inst->paused;
}

// ---- Quality ----

void ParticleSystem::apply_quality(const ParticleQualitySettings& settings) noexcept {
    impl_->quality_settings = settings;
}

ParticleQualitySettings ParticleSystem::quality() const noexcept {
    return impl_->quality_settings;
}

// ---- Update ----

void ParticleSystem::update_fixed(float dt) noexcept {
    impl_->do_update(dt, ParticleTimeDomain::Fixed);
}

void ParticleSystem::update_presentation(float dt) noexcept {
    impl_->do_update(dt, ParticleTimeDomain::Presentation);
}

// ---- Render data ----

EmitterRenderData ParticleSystem::emitter_render_data(EmitterHandle h) const noexcept {
    EmitterRenderData result;
    const EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return result; }

    const EmitterResourceDesc* desc = impl_->get_resource(inst->resource);
    if (desc) {
        result.billboard_mode  = desc->billboard_mode;
        result.blend_mode      = desc->blend_mode;
        result.render_layer    = desc->render_layer;
        result.soft_depth      = impl_->quality_settings.soft_particles;
        result.appearance      = desc->appearance;
        result.aspect_ratio    = desc->aspect_ratio;
        result.atlas_cols      = desc->atlas.cols;
        result.atlas_rows      = desc->atlas.rows;
    }

    result.world_transform = inst->world_transform;
    result.particles       = inst->pool.render_entries.data();
    result.count           = inst->pool.render_count;
    return result;
}

// ---- Diagnostics ----

ParticleDiagnostics ParticleSystem::diagnostics() const noexcept {
    ParticleDiagnostics d;
    for (const auto& inst : impl_->emitters) {
        if (!inst.alive) { continue; }
        d.live_particles     += inst.pool.live_count;
        d.reserved_particles += inst.pool.capacity;
        d.spawned_total      += inst.spawned_total;
        d.dropped_total      += inst.dropped_total;
        d.expired_total      += inst.expired_total;
        d.submission_count   += inst.submission_count;
        if (inst.playing && !inst.paused) {
            ++d.active_emitters;
        } else if (inst.paused) {
            ++d.paused_emitters;
        }
    }
    return d;
}

std::uint32_t ParticleSystem::emitter_live_count(EmitterHandle h) const noexcept {
    const EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return 0; }
    return inst->pool.live_count;
}

std::uint32_t ParticleSystem::emitter_dropped_count(EmitterHandle h) const noexcept {
    const EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return 0; }
    return inst->dropped_total;
}

std::uint32_t ParticleSystem::emitter_expired_count(EmitterHandle h) const noexcept {
    const EmitterInstance* inst = impl_->get_emitter(h);
    if (!inst) { return 0; }
    return inst->expired_total;
}

} // namespace mgl3d
