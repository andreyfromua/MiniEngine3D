#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/particle.hpp>
#include <mgl3d/render.hpp>

using namespace mgl3d;

static EmitterResourceDesc fire_preset() {
    EmitterResourceDesc d;
    d.emission_modes   = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate    = 35.0f;
    d.spawn_shape.type = SpawnShape::Circle;
    d.spawn_shape.radius = 0.15f;
    d.lifetime         = {0.8f, 1.6f};
    d.max_particles    = 256;
    d.blend_mode       = ParticleBlend::Additive;
    d.readability      = ReadabilityTier::Decorative;
    return d;
}

static EmitterResourceDesc smoke_preset() {
    EmitterResourceDesc d;
    d.emission_modes   = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate    = 6.0f;
    d.max_particles    = 64;
    d.blend_mode       = ParticleBlend::PremultipliedAlpha;
    d.readability      = ReadabilityTier::Decorative;
    return d;
}

TEST_CASE("fire and smoke presets register and run for 3 seconds") {
    ParticleSystem particles;

    const auto fire_res  = particles.register_emitter_resource(fire_preset());
    const auto smoke_res = particles.register_emitter_resource(smoke_preset());
    CHECK(particles.resource_valid(fire_res));
    CHECK(particles.resource_valid(smoke_res));

    const auto fire_h  = particles.create_emitter(fire_res);
    const auto smoke_h = particles.create_emitter(smoke_res);
    particles.start(fire_h);
    particles.start(smoke_h);

    constexpr float dt    = 1.0f / 60.0f;
    constexpr int   steps = 3 * 60;
    for (int i = 0; i < steps; ++i) { particles.update_fixed(dt); }

    const ParticleDiagnostics d = particles.diagnostics();
    CHECK(d.spawned_total > 0u);
    CHECK(d.active_emitters == 2u);

    particles.destroy_emitter(fire_h);
    particles.destroy_emitter(smoke_h);
    particles.release_emitter_resource(fire_res);
    particles.release_emitter_resource(smoke_res);
    CHECK(particles.diagnostics().active_emitters == 0u);
}

TEST_CASE("density tier cycling changes quality settings") {
    ParticleSystem particles;
    const auto res = particles.register_emitter_resource(fire_preset());
    const auto h   = particles.create_emitter(res);
    particles.start(h);
    particles.update_fixed(0.1f);

    ParticleQualitySettings q;
    q.tier = DensityTier::Reduced;
    q.rate_scale = 0.5f;
    particles.apply_quality(q);
    CHECK(particles.quality().tier == DensityTier::Reduced);
    CHECK(particles.quality().rate_scale == doctest::Approx(0.5f));

    q.tier = DensityTier::Full;
    q.rate_scale = 1.0f;
    particles.apply_quality(q);
    CHECK(particles.quality().tier == DensityTier::Full);

    particles.destroy_emitter(h);
    particles.release_emitter_resource(res);
}

TEST_CASE("particle render data bridges to RenderSystem correctly") {
    ParticleSystem particles;
    RenderSystem   renderer;

    const auto res = particles.register_emitter_resource(fire_preset());
    const auto h   = particles.create_emitter(res);
    particles.start(h);
    for (int i = 0; i < 60; ++i) { particles.update_fixed(1.0f / 60.0f); }

    const EmitterRenderData rd = particles.emitter_render_data(h);
    if (rd.count > 0) {
        static_assert(sizeof(ParticleRenderEntry) == sizeof(ParticleInstance),
            "layout mismatch");
        ParticleBatchDesc batch;
        batch.particles  = reinterpret_cast<const ParticleInstance*>(rd.particles);
        batch.count      = rd.count;
        batch.additive_blend = (rd.blend_mode == ParticleBlend::Additive);
        batch.emitter_world_transform = rd.world_transform;
        renderer.submit_particle_batch(batch);
        CHECK(renderer.counters().particle_batches == 1u);
        CHECK(renderer.counters().particle_instances == rd.count);
    }

    particles.destroy_emitter(h);
    particles.release_emitter_resource(res);
}
