#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/render.hpp>

using namespace mgl3d;

TEST_CASE("quality_settings_for_preset returns distinct settings for each preset") {
    const auto baseline = quality_settings_for_preset(QualityPreset::PortableBaseline);
    const auto low      = quality_settings_for_preset(QualityPreset::Low);
    const auto standard = quality_settings_for_preset(QualityPreset::Standard);
    const auto high     = quality_settings_for_preset(QualityPreset::High);

    CHECK(baseline.preset == QualityPreset::PortableBaseline);
    CHECK(low.preset      == QualityPreset::Low);
    CHECK(standard.preset == QualityPreset::Standard);
    CHECK(high.preset     == QualityPreset::High);

    // Higher presets should have equal or larger particle capacity
    CHECK(standard.particle_capacity >= low.particle_capacity);
    CHECK(high.particle_capacity     >= standard.particle_capacity);
}

TEST_CASE("RenderSystem request_quality transitions state correctly") {
    RenderSystem renderer;
    // A freshly constructed RenderSystem starts Active with its default preset.
    CHECK(renderer.quality_state() == QualityState::Active);

    (void)renderer.request_quality(QualityPreset::High);
    CHECK(renderer.quality_state() == QualityState::Requested);

    renderer.commit_quality();
    CHECK(renderer.quality_state() == QualityState::Active);
    CHECK(renderer.active_quality().preset == QualityPreset::High);
}

TEST_CASE("RenderSystem quality failure injection rolls back to previous preset") {
    RenderSystem renderer;
    (void)renderer.request_quality(QualityPreset::Standard);
    renderer.commit_quality();
    CHECK(renderer.active_quality().preset == QualityPreset::Standard);

    (void)renderer.request_quality(QualityPreset::High);
    renderer.inject_quality_failure("test failure");
    renderer.commit_quality();
    CHECK(renderer.quality_state() == QualityState::Failed);
    CHECK(renderer.active_quality().preset == QualityPreset::Standard);
    CHECK_FALSE(renderer.quality_failure_reason().empty());
}

TEST_CASE("request_render_scale within valid range succeeds") {
    RenderSystem renderer;
    (void)renderer.request_quality(QualityPreset::Standard);
    renderer.commit_quality();

    const QualityState s = renderer.request_render_scale(0.75f);
    CHECK(s == QualityState::Requested);
    renderer.commit_quality();
    CHECK(renderer.active_quality().render_scale == doctest::Approx(0.75f));
}
