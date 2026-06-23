#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/ui.hpp>
#include <mgl3d/render.hpp>
#include <mgl3d/particle.hpp>
#include <mgl3d/audio.hpp>

using namespace mgl3d;

TEST_CASE("apply_quality Standard preset succeeds") {
    UiSystem ui;
    RenderSystem renderer;
    ParticleSystem particles;
    AudioSystem audio;

    QualityCoordinationDesc desc;
    desc.preset               = QualityPreset::Standard;
    desc.render_scale         = 1.0f;
    desc.reduced_atmosphere   = false;
    desc.audio_voice_limit    = 32;
    desc.particle_quality     = ParticleQualitySettings{};

    QualityTransitionResult r = ui.apply_quality(desc, renderer, particles, audio);
    CHECK(r.succeeded);
    CHECK(r.failure_reason == nullptr);
}

TEST_CASE("apply_quality Low preset succeeds") {
    UiSystem ui;
    RenderSystem renderer;
    ParticleSystem particles;
    AudioSystem audio;

    QualityCoordinationDesc desc;
    desc.preset             = QualityPreset::Low;
    desc.audio_voice_limit  = 24;

    QualityTransitionResult r = ui.apply_quality(desc, renderer, particles, audio);
    CHECK(r.succeeded);
}

TEST_CASE("apply_quality propagates audio_voice_limit") {
    UiSystem ui;
    RenderSystem renderer;
    ParticleSystem particles;
    AudioSystem audio;

    QualityCoordinationDesc desc;
    desc.preset            = QualityPreset::Standard;
    desc.audio_voice_limit = 16u;

    (void)ui.apply_quality(desc, renderer, particles, audio);
    CHECK(audio.voice_limit() == 16u);
}

TEST_CASE("apply_quality on render failure does not change audio voice limit") {
    UiSystem ui;
    RenderSystem renderer;
    ParticleSystem particles;
    AudioSystem audio;

    // Set a baseline
    audio.set_voice_limit(28u);

    // Inject a render failure
    renderer.inject_quality_failure("simulated GPU OOM");

    QualityCoordinationDesc desc;
    desc.preset            = QualityPreset::High;
    desc.audio_voice_limit = 4u;  // would reduce significantly if applied

    QualityTransitionResult r = ui.apply_quality(desc, renderer, particles, audio);
    CHECK_FALSE(r.succeeded);
    CHECK(r.failure_reason != nullptr);
    // Audio voice limit must be unchanged (rollback guarantee)
    CHECK(audio.voice_limit() == 28u);
}

TEST_CASE("apply_quality on render failure does not change particle quality") {
    UiSystem ui;
    RenderSystem renderer;
    ParticleSystem particles;
    AudioSystem audio;

    // Baseline particle quality
    ParticleQualitySettings baseline;
    baseline.rate_scale = 1.0f;
    particles.apply_quality(baseline);

    renderer.inject_quality_failure("forced failure");

    ParticleQualitySettings low_quality;
    low_quality.rate_scale = 0.25f;

    QualityCoordinationDesc desc;
    desc.preset           = QualityPreset::Low;
    desc.particle_quality = low_quality;

    QualityTransitionResult r = ui.apply_quality(desc, renderer, particles, audio);
    CHECK_FALSE(r.succeeded);
    // Particle rate_scale should NOT have been changed
    CHECK(particles.quality().rate_scale == doctest::Approx(1.0f));
}

TEST_CASE("apply_quality reduced_atmosphere coordinates with render") {
    UiSystem ui;
    RenderSystem renderer;
    ParticleSystem particles;
    AudioSystem audio;

    QualityCoordinationDesc desc;
    desc.preset             = QualityPreset::Standard;
    desc.reduced_atmosphere = true;

    QualityTransitionResult r = ui.apply_quality(desc, renderer, particles, audio);
    CHECK(r.succeeded);
    // RenderSystem state should be Active after successful commit
    CHECK(renderer.quality_state() == QualityState::Active);
}
