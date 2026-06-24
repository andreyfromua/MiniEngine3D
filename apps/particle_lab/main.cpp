// ============================================================
// particle_lab — interactive particle system laboratory (E5f)
//
// Exercises the particle system public API: emitter resources,
// instance lifecycle, quality tiers, burst scheduling, render
// data extraction, and per-frame diagnostics.  Runs headlessly
// (no GPU/windowing) so it is CI-safe and serves as living
// documentation of the particle API contract.
// ============================================================

#include <mgl3d/particle.hpp>
#include <mgl3d/render.hpp>
#include <mgl3d/ui.hpp>

#include <cassert>
#include <cstdio>
#include <cstring>

using namespace mgl3d;

// ---- Emitter resource presets -------------------------------------------

static EmitterResourceDesc make_fire_emitter() {
    EmitterResourceDesc d;
    d.emission_modes   = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate    = 40.0f;
    d.spawn_shape.type = SpawnShape::Circle;
    d.spawn_shape.radius = 0.2f;
    d.lifetime         = {0.8f, 1.5f};
    d.speed            = {1.5f, 3.0f};
    d.direction        = {0.0f, 1.0f, 0.0f};
    d.spread_angle     = 0.35f;
    d.acceleration     = {0.0f, 0.5f, 0.0f};
    d.turbulence_strength = 0.8f;
    d.turbulence_frequency = 7.0f;
    d.initial_size     = {0.1f, 0.25f};
    d.end_size_scale   = 0.3f;
    d.fade_in_fraction = 0.08f;
    d.color_start      = Color{1.0f, 0.6f, 0.1f, 1.0f};
    d.color_end        = Color{0.8f, 0.1f, 0.0f, 0.0f};
    d.opacity_start    = {0.9f, 1.0f};
    d.opacity_end      = {0.0f, 0.0f};
    d.max_particles    = 128;
    d.blend_mode       = ParticleBlend::Additive;
    d.appearance       = ParticleAppearance::Flame;
    d.aspect_ratio     = 0.62f;
    d.readability      = ReadabilityTier::Decorative;
    return d;
}

static EmitterResourceDesc make_smoke_emitter() {
    EmitterResourceDesc d;
    d.emission_modes   = static_cast<std::uint8_t>(EmissionMode::Continuous);
    d.emission_rate    = 8.0f;
    d.spawn_shape.type = SpawnShape::Sphere;
    d.spawn_shape.radius = 0.05f;
    d.lifetime         = {3.0f, 5.0f};
    d.speed            = {0.3f, 0.8f};
    d.direction        = {0.0f, 1.0f, 0.0f};
    d.spread_angle     = 0.6f;
    d.acceleration     = {0.1f, 0.2f, 0.0f};
    d.turbulence_strength = 0.22f;
    d.turbulence_frequency = 1.7f;
    d.initial_size     = {0.3f, 0.5f};
    d.end_size_scale   = 3.0f;
    d.fade_in_fraction = 0.16f;
    d.color_start      = Color{0.4f, 0.4f, 0.4f, 1.0f};
    d.color_end        = Color{0.7f, 0.7f, 0.7f, 1.0f};
    d.opacity_start    = {0.5f, 0.7f};
    d.opacity_end      = {0.0f, 0.0f};
    d.max_particles    = 64;
    d.blend_mode       = ParticleBlend::PremultipliedAlpha;
    d.appearance       = ParticleAppearance::Smoke;
    d.readability      = ReadabilityTier::Decorative;
    return d;
}

static EmitterResourceDesc make_spark_emitter() {
    EmitterResourceDesc d;
    d.emission_modes   = static_cast<std::uint8_t>(EmissionMode::Burst);
    d.bursts           = {{0.0f, 32}};
    d.spawn_shape.type = SpawnShape::Shell;
    d.spawn_shape.radius = 0.1f;
    d.spawn_shape.inner_radius = 0.05f;
    d.lifetime         = {0.4f, 0.9f};
    d.speed            = {3.0f, 8.0f};
    d.direction        = {0.0f, 1.0f, 0.0f};
    d.spread_angle     = 1.5707963f;  // 90 degrees
    d.acceleration     = {0.0f, -9.8f, 0.0f};
    d.drag             = {0.5f, 1.0f};
    d.initial_size     = {0.03f, 0.06f};
    d.color_start      = Color{1.0f, 0.9f, 0.3f, 1.0f};
    d.color_end        = Color{1.0f, 0.4f, 0.0f, 0.0f};
    d.opacity_start    = {1.0f, 1.0f};
    d.opacity_end      = {0.0f, 0.0f};
    d.max_particles    = 64;
    d.blend_mode       = ParticleBlend::Additive;
    d.appearance       = ParticleAppearance::SoftDisc;
    d.aspect_ratio     = 0.28f;
    d.readability      = ReadabilityTier::Essential;
    return d;
}

// ---- Print helpers ------------------------------------------------------

static void print_diagnostics(const char* label, const ParticleDiagnostics& d) {
    std::printf("[%s] live=%u  active_emitters=%u  spawned=%u  dropped=%u  expired=%u\n",
        label,
        d.live_particles,
        d.active_emitters,
        d.spawned_total,
        d.dropped_total,
        d.expired_total);
}

// ---- Main ---------------------------------------------------------------

int main() {
    std::printf("=== MGL3D Particle Laboratory ===\n\n");

    // ---- System construction ---
    ParticleSystem particles;
    RenderSystem   renderer;
    UiSystem       ui;

    // ---- Register emitter resources ---
    EmitterResourceHandle fire_res  = particles.register_emitter_resource(make_fire_emitter());
    EmitterResourceHandle smoke_res = particles.register_emitter_resource(make_smoke_emitter());
    EmitterResourceHandle spark_res = particles.register_emitter_resource(make_spark_emitter());

    assert(particles.resource_valid(fire_res));
    assert(particles.resource_valid(smoke_res));
    assert(particles.resource_valid(spark_res));
    std::printf("[setup] 3 emitter resources registered\n");

    // ---- Create emitter instances ---
    EmitterHandle fire_h  = particles.create_emitter(fire_res);
    EmitterHandle smoke_h = particles.create_emitter(smoke_res);
    EmitterHandle spark_h = particles.create_emitter(spark_res);

    // Position: fire + smoke co-located; sparks 1m to the right
    particles.set_emitter_transform(fire_h,  Mat4::identity());
    particles.set_emitter_transform(smoke_h, Mat4::identity());
    {
        Mat4 offset = Mat4::identity();
        offset.columns[3].x = 1.0f;  // translate X+1
        particles.set_emitter_transform(spark_h, offset);
    }

    // ---- Start playback ---
    particles.start(fire_h);
    particles.start(smoke_h);
    particles.start(spark_h);
    std::printf("[playback] fire, smoke, and spark emitters started\n\n");

    // ---- Simulate: 3 seconds at 60 Hz ---
    constexpr float k_dt    = 1.0f / 60.0f;
    constexpr int   k_steps = 3 * 60;

    for (int step = 0; step < k_steps; ++step) {
        particles.update_fixed(k_dt);

        // Print diagnostics at 0s, 1s, 2s, and 3s
        if (step == 0 || step == 60 || step == 120 || step == k_steps - 1) {
            std::printf("t=%.2fs  ", static_cast<float>(step) * k_dt);
            print_diagnostics("particles", particles.diagnostics());
        }

        // At 1.5s, pause smoke, reduce quality to Decorative=disabled
        if (step == 90) {
            particles.pause(smoke_h);
            ParticleQualitySettings q;
            q.tier              = DensityTier::Reduced;
            q.rate_scale        = 0.5f;
            q.disable_decorative = true;
            particles.apply_quality(q);
            std::printf("[t=1.5s] smoke paused, quality → Reduced+Decorative disabled\n");
        }

        // At 2s, resume smoke and restore Full quality
        if (step == 120) {
            particles.resume(smoke_h);
            ParticleQualitySettings q;
            q.tier = DensityTier::Full;
            particles.apply_quality(q);
            std::printf("[t=2.0s] smoke resumed, quality → Full\n");
        }
    }

    // ---- Render data extraction and particle batch bridging ---
    std::printf("\n[render] bridging emitter render data to RenderSystem...\n");
    const auto bridge_emitter = [&](EmitterHandle h, const char* name) {
        EmitterRenderData rd = particles.emitter_render_data(h);
        if (rd.count == 0) { return; }

        ParticleBatchDesc batch;
        // Reinterpret ParticleRenderEntry as ParticleInstance (same layout).
        static_assert(sizeof(ParticleRenderEntry) == sizeof(ParticleInstance),
            "ParticleRenderEntry and ParticleInstance must have the same layout");
        batch.particles  = reinterpret_cast<const ParticleInstance*>(rd.particles);
        batch.count      = rd.count;
        batch.atlas_cols = rd.atlas_cols;
        batch.atlas_rows = rd.atlas_rows;
        batch.blend_mode = rd.blend_mode;
        batch.appearance = rd.appearance;
        batch.aspect_ratio = rd.aspect_ratio;
        batch.soft_depth = rd.soft_depth;
        batch.emitter_world_transform = rd.world_transform;

        renderer.submit_particle_batch(batch);
        std::printf("  %-8s: %u particles submitted to renderer\n", name, rd.count);
    };

    bridge_emitter(fire_h,  "fire");
    bridge_emitter(smoke_h, "smoke");
    bridge_emitter(spark_h, "sparks");

    const RenderCounters& rc = renderer.counters();
    std::printf("[render] total: %u batches, %u instances\n\n",
        rc.particle_batches, rc.particle_instances);

    // ---- Quality coordination via UiSystem ---
    std::printf("[quality] applying High preset via UiSystem::apply_quality...\n");
    AudioSystem audio;
    QualityCoordinationDesc qd;
    qd.preset = QualityPreset::High;
    qd.audio_voice_limit = 32;
    qd.particle_quality.tier = DensityTier::Full;
    QualityTransitionResult qr = ui.apply_quality(qd, renderer, particles, audio);
    std::printf("[quality] result: %s\n", qr.succeeded ? "success" : "failed");

    // ---- UI diagnostic overlay snapshot ---
    ui.populate_particle_health(particles);
    std::printf("[diagnostics] subsystems=%u  residency entries=%u\n",
        ui.subsystem_count(), ui.residency_count());

    // ---- Emitter destroy ---
    particles.destroy_emitter(fire_h);
    particles.destroy_emitter(smoke_h);
    particles.destroy_emitter(spark_h);
    particles.release_emitter_resource(fire_res);
    particles.release_emitter_resource(smoke_res);
    particles.release_emitter_resource(spark_res);

    const ParticleDiagnostics final_d = particles.diagnostics();
    assert(final_d.active_emitters == 0);
    std::printf("\n[teardown] active_emitters=%u (expected 0)\n", final_d.active_emitters);
    std::printf("\n=== Particle Lab complete ===\n");
    return 0;
}
