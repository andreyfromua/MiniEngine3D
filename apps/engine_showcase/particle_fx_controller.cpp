#include "particle_fx_controller.hpp"

#include <algorithm>
#include <cstdio>

namespace {

// Global emission/particle-count scale applied to source emitters.
// Scenes place many torch sources, so each torch must stay deliberately cheap.
constexpr float k_fire_particle_budget = 0.42f;
constexpr float k_smoke_particle_budget = 0.32f;
constexpr int k_fire_layers_per_source = 4;
constexpr int k_smoke_layers_per_source = 2;

Mat4 translation_matrix(const Vec3& p) {
    Mat4 m = Mat4::identity();
    m.columns[3] = Vec4{p.x, p.y, p.z, 1.0f};
    return m;
}

EmitterResourceDesc scale_budget(EmitterResourceDesc d, float budget) {
    d.emission_rate *= budget;
    d.max_particles  = std::max<std::uint32_t>(
        1u, static_cast<std::uint32_t>(static_cast<float>(d.max_particles) * budget));
    return d;
}

EmitterResourceDesc make_fire_core_preset(float intensity) {
    EmitterResourceDesc d;
    d.emission_modes       = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate        = 80.0f * intensity;
    d.spawn_shape.type     = SpawnShape::Circle;
    d.spawn_shape.radius   = 0.06f;
    d.lifetime             = {0.18f, 0.35f};
    d.speed                = {1.4f, 2.2f};
    d.direction            = {0.0f, 1.0f, 0.0f};
    d.spread_angle         = 0.25f;
    d.acceleration         = {0.0f, 1.5f, 0.0f};
    d.turbulence_strength  = 0.4f;
    d.turbulence_frequency = 12.0f;
    d.initial_size         = {0.06f, 0.14f};
    d.end_size_scale       = 0.10f;
    d.fade_in_fraction     = 0.05f;
    d.color_start          = Color{1.0f, 0.98f, 0.85f, 1.0f};
    d.color_end            = Color{1.0f, 0.82f, 0.08f, 0.0f};
    d.opacity_start        = {0.90f, 1.00f};
    d.opacity_end          = {0.0f, 0.0f};
    d.rotation_initial     = {-0.5f, 0.5f};
    d.angular_velocity     = {-2.0f, 2.0f};
    d.max_particles        = 64;
    d.blend_mode           = ParticleBlend::Additive;
    d.appearance           = ParticleAppearance::Flame;
    d.aspect_ratio         = 0.52f;
    d.readability          = ReadabilityTier::Decorative;
    return d;
}

EmitterResourceDesc make_fire_body_preset(float intensity) {
    EmitterResourceDesc d;
    d.emission_modes       = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate        = 55.0f * intensity;
    d.spawn_shape.type     = SpawnShape::Circle;
    d.spawn_shape.radius   = 0.10f;
    d.lifetime             = {0.40f, 0.85f};
    d.speed                = {0.9f, 1.7f};
    d.direction            = {0.0f, 1.0f, 0.0f};
    d.spread_angle         = 0.30f;
    d.acceleration         = {0.0f, 0.8f, 0.0f};
    d.turbulence_strength  = 0.75f;
    d.turbulence_frequency = 8.0f;
    d.initial_size         = {0.14f, 0.28f};
    d.end_size_scale       = 0.18f;
    d.fade_in_fraction     = 0.08f;
    d.color_start          = Color{1.0f, 0.72f, 0.05f, 1.0f};
    d.color_end            = Color{0.90f, 0.14f, 0.00f, 0.0f};
    d.opacity_start        = {0.80f, 1.00f};
    d.opacity_end          = {0.0f, 0.0f};
    d.rotation_initial     = {-0.4f, 0.4f};
    d.angular_velocity     = {-1.5f, 1.5f};
    d.max_particles        = 160;
    d.blend_mode           = ParticleBlend::Additive;
    d.appearance           = ParticleAppearance::Flame;
    d.aspect_ratio         = 0.60f;
    d.readability          = ReadabilityTier::Decorative;
    return d;
}

EmitterResourceDesc make_fire_outer_preset(float intensity) {
    EmitterResourceDesc d;
    d.emission_modes       = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate        = 28.0f * intensity;
    d.spawn_shape.type     = SpawnShape::Circle;
    d.spawn_shape.radius   = 0.15f;
    d.lifetime             = {0.50f, 1.10f};
    d.speed                = {0.5f, 1.0f};
    d.direction            = {0.0f, 1.0f, 0.0f};
    d.spread_angle         = 0.45f;
    d.acceleration         = {0.0f, 0.4f, 0.0f};
    d.turbulence_strength  = 1.15f;
    d.turbulence_frequency = 5.0f;
    d.initial_size         = {0.22f, 0.44f};
    d.end_size_scale       = 0.07f;
    d.fade_in_fraction     = 0.12f;
    d.color_start          = Color{0.85f, 0.20f, 0.02f, 1.0f};
    d.color_end            = Color{0.38f, 0.02f, 0.00f, 0.0f};
    d.opacity_start        = {0.55f, 0.75f};
    d.opacity_end          = {0.0f, 0.0f};
    d.rotation_initial     = {-0.8f, 0.8f};
    d.angular_velocity     = {-1.0f, 1.0f};
    d.max_particles        = 96;
    d.blend_mode           = ParticleBlend::Additive;
    d.appearance           = ParticleAppearance::Flame;
    d.aspect_ratio         = 0.65f;
    d.readability          = ReadabilityTier::Decorative;
    return d;
}

EmitterResourceDesc make_fire_embers_preset(float intensity) {
    EmitterResourceDesc d;
    d.emission_modes       = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate        = 18.0f * intensity;
    d.spawn_shape.type     = SpawnShape::Circle;
    d.spawn_shape.radius   = 0.08f;
    d.lifetime             = {1.0f, 2.5f};
    d.speed                = {0.8f, 2.5f};
    d.direction            = {0.0f, 1.0f, 0.0f};
    d.spread_angle         = 0.60f;
    d.acceleration         = {0.0f, -1.2f, 0.0f};
    d.drag                 = {0.10f, 0.30f};
    d.turbulence_strength  = 1.5f;
    d.turbulence_frequency = 3.5f;
    d.initial_size         = {0.018f, 0.042f};
    d.end_size_scale       = 0.50f;
    d.color_start          = Color{1.0f, 0.92f, 0.30f, 1.0f};
    d.color_end            = Color{1.0f, 0.28f, 0.00f, 0.0f};
    d.opacity_start        = {1.0f, 1.0f};
    d.opacity_end          = {0.0f, 0.0f};
    d.max_particles        = 80;
    d.blend_mode           = ParticleBlend::Additive;
    d.appearance           = ParticleAppearance::SoftDisc;
    d.aspect_ratio         = 1.0f;
    d.readability          = ReadabilityTier::Decorative;
    return d;
}

EmitterResourceDesc make_smoke_dark_preset(float density) {
    EmitterResourceDesc d;
    d.emission_modes         = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate          = 4.0f * density;
    d.spawn_shape.type       = SpawnShape::Circle;
    d.spawn_shape.center     = {0.0f, 0.55f, 0.0f};
    d.spawn_shape.radius     = 0.10f;
    d.lifetime               = {1.0f, 1.8f};
    d.speed                  = {0.20f, 0.45f};
    d.direction              = {0.0f, 1.0f, 0.0f};
    d.spread_angle           = 0.40f;
    d.acceleration           = {0.0f, 0.05f, 0.0f};
    d.drag                   = {0.12f, 0.25f};
    d.turbulence_strength    = 0.30f;
    d.turbulence_frequency   = 1.8f;
    d.initial_size           = {0.14f, 0.24f};
    d.end_size_scale         = 2.0f;
    d.fade_in_fraction       = 0.20f;
    d.color_start            = Color{0.12f, 0.10f, 0.08f, 1.0f};
    d.color_end              = Color{0.30f, 0.28f, 0.25f, 1.0f};
    d.opacity_start          = {0.40f, 0.55f};
    d.opacity_end            = {0.0f, 0.0f};
    d.rotation_initial       = {0.0f, 6.28318f};
    d.angular_velocity       = {-0.25f, 0.25f};
    d.max_particles          = 28;
    d.blend_mode             = ParticleBlend::PremultipliedAlpha;
    d.appearance             = ParticleAppearance::Smoke;
    d.readability            = ReadabilityTier::Decorative;
    return d;
}

EmitterResourceDesc make_smoke_rise_preset(float density) {
    EmitterResourceDesc d;
    d.emission_modes         = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate          = 5.0f * density;
    d.spawn_shape.type       = SpawnShape::Sphere;
    d.spawn_shape.center     = {0.0f, 0.80f, 0.0f};
    d.spawn_shape.radius     = 0.12f;
    d.lifetime               = {2.0f, 3.4f};
    d.speed                  = {0.22f, 0.55f};
    d.direction              = {0.0f, 1.0f, 0.0f};
    d.spread_angle           = 0.50f;
    d.acceleration           = {0.0f, 0.08f, 0.0f};
    d.drag                   = {0.08f, 0.20f};
    d.turbulence_strength    = 0.20f;
    d.turbulence_frequency   = 1.5f;
    d.initial_size           = {0.20f, 0.34f};
    d.end_size_scale         = 2.8f;
    d.fade_in_fraction       = 0.18f;
    d.color_start            = Color{0.35f, 0.33f, 0.30f, 1.0f};
    d.color_end              = Color{0.55f, 0.55f, 0.55f, 1.0f};
    d.opacity_start          = {0.28f, 0.42f};
    d.opacity_end            = {0.0f, 0.0f};
    d.rotation_initial       = {0.0f, 6.28318f};
    d.angular_velocity       = {-0.30f, 0.30f};
    d.max_particles          = 48;
    d.blend_mode             = ParticleBlend::PremultipliedAlpha;
    d.appearance             = ParticleAppearance::Smoke;
    d.readability            = ReadabilityTier::Decorative;
    return d;
}

EmitterResourceDesc make_spark_burst_preset() {
    EmitterResourceDesc d;
    d.emission_modes   = static_cast<std::uint8_t>(EmissionMode::Burst);
    d.bursts           = {{0.0f, 48}};
    d.spawn_shape.type = SpawnShape::Shell;
    d.spawn_shape.radius = 0.08f;
    d.spawn_shape.inner_radius = 0.02f;
    d.lifetime         = {0.5f, 1.0f};
    d.speed            = {4.0f, 9.0f};
    d.direction        = {0.0f, 1.0f, 0.0f};
    d.spread_angle     = k_half_pi;
    d.acceleration     = {0.0f, -9.8f, 0.0f};
    d.drag             = {0.4f, 0.8f};
    d.initial_size     = {0.025f, 0.05f};
    d.color_start      = Color{1.0f, 0.9f, 0.3f, 1.0f};
    d.color_end        = Color{1.0f, 0.4f, 0.0f, 0.0f};
    d.opacity_start    = {1.0f, 1.0f};
    d.opacity_end      = {0.0f, 0.0f};
    d.max_particles    = 96;
    d.blend_mode       = ParticleBlend::Additive;
    d.appearance       = ParticleAppearance::SoftDisc;
    d.aspect_ratio     = 0.28f;
    d.readability      = ReadabilityTier::Essential;
    return d;
}

}  // namespace

void ParticleFxController::initialize(EngineServices& services) {
    auto& particles = services.particles();
    spark_res_ = particles.register_emitter_resource(make_spark_burst_preset());
    spark_emitter_ = particles.create_emitter(spark_res_);

    Mat4 offset = Mat4::identity();
    offset.columns[3].x = 0.5f;
    particles.set_emitter_transform(spark_emitter_, offset);
}

void ParticleFxController::shutdown(EngineServices& services) noexcept {
    auto& particles = services.particles();
    destroy_stack(fire_emitters_, fire_resources_, particles);
    destroy_stack(smoke_emitters_, smoke_resources_, particles);

    if (particles.emitter_valid(spark_emitter_)) {
        particles.destroy_emitter(spark_emitter_);
        spark_emitter_ = {};
    }
    if (particles.resource_valid(spark_res_)) {
        particles.release_emitter_resource(spark_res_);
        spark_res_ = {};
    }
    particle_source_positions_.clear();
    source_active_.clear();
}

void ParticleFxController::place_sources(const ParticleSourcesConfig& cfg,
                                         const std::vector<SpotLight>& spot_lights,
                                         EngineServices& services) {
    src_emit_fire_ = cfg.fire;
    src_emit_smoke_ = cfg.smoke;

    particle_source_positions_.clear();
    if (cfg.at_spot_lights) {
        for (const SpotLight& sl : spot_lights) {
            if (sl.outer_cone >= k_pi - 0.01f) { continue; }
            particle_source_positions_.push_back(sl.position);
        }
    }

    rebuild_fire_emitters(services);
    rebuild_smoke_emitters(services);
    source_active_.assign(particle_source_positions_.size(), 1);

    std::fprintf(stdout,
        "[ShowcaseApp] Particle sources: %zu anchor(s), fire=%s smoke=%s\n",
        particle_source_positions_.size(),
        src_emit_fire_ ? "on" : "off",
        src_emit_smoke_ ? "on" : "off");
}

void ParticleFxController::rebuild_pending(EngineServices& services) {
    if (fire_needs_rebuild_) {
        rebuild_fire_emitters(services);
        fire_needs_rebuild_ = false;
    }
    if (smoke_needs_rebuild_) {
        rebuild_smoke_emitters(services);
        smoke_needs_rebuild_ = false;
    }
}

void ParticleFxController::cull_distant_sources(Vec3 focus, EngineServices& services) {
    if (particle_source_positions_.empty()) { return; }
    auto& particles = services.particles();

    constexpr float k_near = 12.0f;
    constexpr float k_far = 16.0f;
    const float near2 = k_near * k_near;
    const float far2 = k_far * k_far;

    if (source_active_.size() != particle_source_positions_.size()) {
        source_active_.assign(particle_source_positions_.size(), 1);
    }

    for (std::size_t i = 0; i < particle_source_positions_.size(); ++i) {
        const Vec3 d = particle_source_positions_[i] - focus;
        const float dsq = d.length_squared();
        const bool was_active = source_active_[i] != 0;
        bool active = was_active;
        if (was_active && dsq > far2) { active = false; }
        else if (!was_active && dsq < near2) { active = true; }
        if (active == was_active) { continue; }

        source_active_[i] = active ? 1 : 0;
        auto toggle = [&](EmitterHandle e) {
            if (!particles.emitter_valid(e)) { return; }
            if (active) { particles.start(e); }
            else { particles.stop_and_clear(e); }
        };
        for (int l = 0; l < k_fire_layers_per_source; ++l) {
            const std::size_t idx = i * k_fire_layers_per_source + static_cast<std::size_t>(l);
            if (idx < fire_emitters_.size()) { toggle(fire_emitters_[idx]); }
        }
        for (int l = 0; l < k_smoke_layers_per_source; ++l) {
            const std::size_t idx = i * k_smoke_layers_per_source + static_cast<std::size_t>(l);
            if (idx < smoke_emitters_.size()) { toggle(smoke_emitters_[idx]); }
        }
    }
}

void ParticleFxController::bridge_to_renderer(EngineServices& services) {
    auto& renderer = services.render();
    auto& particles = services.particles();
    renderer.clear_particle_submissions();

    auto bridge = [&](EmitterHandle h) {
        EmitterRenderData rd = particles.emitter_render_data(h);
        if (rd.count == 0) { return; }
        static_assert(sizeof(ParticleRenderEntry) == sizeof(ParticleInstance),
            "ParticleRenderEntry and ParticleInstance must have the same layout");
        ParticleBatchDesc batch;
        batch.particles = reinterpret_cast<const ParticleInstance*>(rd.particles);
        batch.count = rd.count;
        batch.blend_mode = rd.blend_mode;
        batch.appearance = rd.appearance;
        batch.aspect_ratio = rd.aspect_ratio;
        batch.atlas_cols = rd.atlas_cols;
        batch.atlas_rows = rd.atlas_rows;
        batch.soft_depth = rd.soft_depth;
        batch.emitter_world_transform = rd.world_transform;
        renderer.submit_particle_batch(batch);
    };

    auto bridge_source_emitters = [&](const std::vector<EmitterHandle>& emitters, int layers_per_source) {
        if (source_active_.size() == particle_source_positions_.size()
                && !particle_source_positions_.empty()) {
            for (std::size_t i = 0; i < particle_source_positions_.size(); ++i) {
                if (source_active_[i] == 0) { continue; }
                for (int l = 0; l < layers_per_source; ++l) {
                    const std::size_t idx = i * static_cast<std::size_t>(layers_per_source)
                                          + static_cast<std::size_t>(l);
                    if (idx < emitters.size()) { bridge(emitters[idx]); }
                }
            }
            return;
        }
        for (const auto& e : emitters) { bridge(e); }
    };

    bridge_source_emitters(fire_emitters_, k_fire_layers_per_source);
    bridge_source_emitters(smoke_emitters_, k_smoke_layers_per_source);
    bridge(spark_emitter_);
}

void ParticleFxController::set_spark_transform(const Mat4& transform, EngineServices& services) {
    services.particles().set_emitter_transform(spark_emitter_, transform);
}

void ParticleFxController::burst_sparks(std::uint32_t count, EngineServices& services) {
    auto& particles = services.particles();
    particles.burst(spark_emitter_, count);
    if (!particles.is_playing(spark_emitter_)) {
        particles.start(spark_emitter_);
    }
}

void ParticleFxController::cycle_density(int delta, EngineServices& services) {
    density_tier_index_ = std::clamp(density_tier_index_ + delta, 0, 2);
    apply_density_index(services);
}

void ParticleFxController::apply_density_index(EngineServices& services) {
    ParticleQualitySettings q;
    switch (density_tier_index_) {
        case 0:
            q.tier = DensityTier::Full;
            break;
        case 1:
            q.tier = DensityTier::Reduced;
            q.rate_scale = 0.45f;
            q.burst_count_scale = 0.65f;
            q.capacity_scale = 0.65f;
            q.soft_particles = false;
            break;
        default:
            q.tier = DensityTier::Disabled;
            q.rate_scale = 0.0f;
            q.burst_count_scale = 0.0f;
            q.capacity_scale = 0.0f;
            q.disable_decorative = true;
            q.soft_particles = false;
            break;
    }
    services.particles().apply_quality(q);
}

unsigned ParticleFxController::fire_live_count(const ParticleSystem& particles) const {
    unsigned live = 0;
    for (const auto& e : fire_emitters_) { live += particles.emitter_live_count(e); }
    return live;
}

unsigned ParticleFxController::smoke_live_count(const ParticleSystem& particles) const {
    unsigned live = 0;
    for (const auto& e : smoke_emitters_) { live += particles.emitter_live_count(e); }
    return live;
}

void ParticleFxController::rebuild_fire_emitters(EngineServices& services) {
    auto& particles = services.particles();
    destroy_stack(fire_emitters_, fire_resources_, particles);
    if (!src_emit_fire_ || fire_intensity_ <= 0.0f) { return; }

    const float s = fire_intensity_;
    for (const Vec3& pos : particle_source_positions_) {
        const Mat4 xf = translation_matrix(pos);
        const EmitterResourceDesc presets[] = {
            make_fire_core_preset(s), make_fire_body_preset(s),
            make_fire_outer_preset(s), make_fire_embers_preset(s),
        };
        for (const auto& base : presets) {
            const EmitterResourceDesc desc = scale_budget(base, k_fire_particle_budget);
            const EmitterResourceHandle r = particles.register_emitter_resource(desc);
            const EmitterHandle e = particles.create_emitter(r);
            particles.set_emitter_transform(e, xf);
            particles.start(e);
            fire_resources_.push_back(r);
            fire_emitters_.push_back(e);
        }
    }
}

void ParticleFxController::rebuild_smoke_emitters(EngineServices& services) {
    auto& particles = services.particles();
    destroy_stack(smoke_emitters_, smoke_resources_, particles);
    if (!src_emit_smoke_ || smoke_density_ <= 0.0f) { return; }

    const float d = smoke_density_;
    for (const Vec3& pos : particle_source_positions_) {
        const Mat4 xf = translation_matrix(pos);
        const EmitterResourceDesc presets[] = {
            make_smoke_dark_preset(d), make_smoke_rise_preset(d),
        };
        for (const auto& base : presets) {
            const EmitterResourceDesc desc = scale_budget(base, k_smoke_particle_budget);
            const EmitterResourceHandle r = particles.register_emitter_resource(desc);
            const EmitterHandle e = particles.create_emitter(r);
            particles.set_emitter_transform(e, xf);
            particles.start(e);
            smoke_resources_.push_back(r);
            smoke_emitters_.push_back(e);
        }
    }
}

void ParticleFxController::destroy_stack(std::vector<EmitterHandle>& emitters,
                                         std::vector<EmitterResourceHandle>& resources,
                                         ParticleSystem& particles) noexcept {
    for (auto& e : emitters) {
        if (particles.emitter_valid(e)) { particles.destroy_emitter(e); }
    }
    for (auto& r : resources) {
        if (particles.resource_valid(r)) { particles.release_emitter_resource(r); }
    }
    emitters.clear();
    resources.clear();
}
