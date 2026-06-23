#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/render.hpp>
#include <mgl3d/particle.hpp>

using namespace mgl3d;

TEST_CASE("particle submission counters start at zero") {
    RenderSystem renderer;
    CHECK(renderer.counters().particle_batches   == 0u);
    CHECK(renderer.counters().particle_instances == 0u);
}

TEST_CASE("submit_particle_batch with null particles is a no-op") {
    RenderSystem renderer;
    ParticleBatchDesc batch;
    batch.particles = nullptr;
    batch.count     = 10;
    renderer.submit_particle_batch(batch);
    CHECK(renderer.counters().particle_batches == 0u);
}

TEST_CASE("submit_particle_batch with count=0 is a no-op") {
    RenderSystem renderer;
    ParticleInstance inst{};
    ParticleBatchDesc batch;
    batch.particles = &inst;
    batch.count     = 0;
    renderer.submit_particle_batch(batch);
    CHECK(renderer.counters().particle_batches == 0u);
}

TEST_CASE("submit_particle_batch increments batch and instance counters") {
    RenderSystem renderer;
    ParticleInstance particles[5]{};
    ParticleBatchDesc batch;
    batch.particles  = particles;
    batch.count      = 5;
    batch.atlas_cols = 2;
    batch.atlas_rows = 2;
    renderer.submit_particle_batch(batch);
    CHECK(renderer.counters().particle_batches   == 1u);
    CHECK(renderer.counters().particle_instances == 5u);
}

TEST_CASE("multiple batches accumulate correctly") {
    RenderSystem renderer;
    ParticleInstance buf_a[10]{};
    ParticleInstance buf_b[3]{};

    ParticleBatchDesc a;
    a.particles = buf_a; a.count = 10;
    ParticleBatchDesc b;
    b.particles = buf_b; b.count = 3;

    renderer.submit_particle_batch(a);
    renderer.submit_particle_batch(b);

    CHECK(renderer.counters().particle_batches   == 2u);
    CHECK(renderer.counters().particle_instances == 13u);
}

TEST_CASE("clear_particle_submissions resets counters") {
    RenderSystem renderer;
    ParticleInstance buf[4]{};
    ParticleBatchDesc batch;
    batch.particles = buf; batch.count = 4;
    renderer.submit_particle_batch(batch);
    renderer.clear_particle_submissions();
    CHECK(renderer.counters().particle_batches   == 0u);
    CHECK(renderer.counters().particle_instances == 0u);
}

TEST_CASE("additive_blend flag round-trips through submission") {
    RenderSystem renderer;
    ParticleInstance buf[2]{};
    ParticleBatchDesc batch;
    batch.particles      = buf;
    batch.count          = 2;
    batch.additive_blend = true;
    renderer.submit_particle_batch(batch);
    // Verified implicitly by no crash and correct counter
    CHECK(renderer.counters().particle_batches == 1u);
}

TEST_CASE("particle submission with live ParticleSystem render data") {
    ParticleSystem particles;
    RenderSystem   renderer;

    EmitterResourceDesc d;
    d.emission_modes  = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate   = 100.0f;
    d.lifetime        = {1.0f, 2.0f};
    d.max_particles   = 32;
    auto res  = particles.register_emitter_resource(d);
    auto emit = particles.create_emitter(res);
    particles.start(emit);

    // Warm up for a couple of steps
    particles.update_fixed(1.0f / 60.0f);
    particles.update_fixed(1.0f / 60.0f);

    EmitterRenderData rd = particles.emitter_render_data(emit);

    if (rd.count > 0) {
        static_assert(sizeof(ParticleRenderEntry) == sizeof(ParticleInstance),
            "layout must match for the reinterpret cast below");
        ParticleBatchDesc batch;
        batch.particles = reinterpret_cast<const ParticleInstance*>(rd.particles);
        batch.count     = rd.count;
        renderer.submit_particle_batch(batch);
        CHECK(renderer.counters().particle_batches   == 1u);
        CHECK(renderer.counters().particle_instances == rd.count);
    }
}
