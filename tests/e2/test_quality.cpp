#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/render.hpp>

using namespace mgl3d;

TEST_CASE("Preset settings match the Portable Baseline table") {
    const QualitySettings baseline = quality_settings_for_preset(QualityPreset::PortableBaseline);
    CHECK(baseline.render_scale == doctest::Approx(1.0f));
    CHECK(baseline.shadow_map_size == 1024);
    CHECK(baseline.particle_capacity == 2000);
    CHECK(baseline.audio_voices == 32);

    const QualitySettings low = quality_settings_for_preset(QualityPreset::Low);
    CHECK(low.render_scale == doctest::Approx(0.75f));
    CHECK(low.shadow == ShadowQuality::Off);
    CHECK(low.particle_capacity == 1000);
    CHECK(low.audio_voices == 24);

    const QualitySettings high = quality_settings_for_preset(QualityPreset::High);
    CHECK(high.shadow_map_size == 2048);
    CHECK(high.height_mapping == HeightMappingQuality::Standard);
    CHECK(high.particle_capacity == 4000);
}

TEST_CASE("Quality requests apply only at commit boundary") {
    RenderSystem render;
    // Default active quality is Standard.
    CHECK(render.active_quality().preset == QualityPreset::Standard);

    const QualityState state = render.request_quality(QualityPreset::Low);
    CHECK(state == QualityState::Requested);
    // Active settings unchanged until commit.
    CHECK(render.active_quality().preset == QualityPreset::Standard);
    CHECK(render.pending_quality().preset == QualityPreset::Low);

    render.commit_quality();
    CHECK(render.quality_state() == QualityState::Active);
    CHECK(render.active_quality().preset == QualityPreset::Low);
    CHECK(render.active_quality().render_scale == doctest::Approx(0.75f));
}

TEST_CASE("Invalid render scale fails with a reason") {
    RenderSystem render;
    const QualityState state = render.request_render_scale(0.5f);
    CHECK(state == QualityState::Failed);
    CHECK_FALSE(render.quality_failure_reason().empty());

    CHECK(render.request_render_scale(0.875f) == QualityState::Requested);
    render.commit_quality();
    CHECK(render.active_quality().render_scale == doctest::Approx(0.875f));
}

TEST_CASE("Quality-transition failure retains the previous active configuration") {
    RenderSystem render;
    render.commit_quality();  // active = Standard
    const QualitySettings previous = render.active_quality();

    CHECK(render.request_quality(QualityPreset::High) == QualityState::Requested);
    render.inject_quality_failure("simulated device failure");
    render.commit_quality();

    CHECK(render.quality_state() == QualityState::Failed);
    CHECK_FALSE(render.quality_failure_reason().empty());
    // Rolled back: still the previous valid configuration.
    CHECK(render.active_quality().preset == previous.preset);
    CHECK(render.active_quality().shadow_map_size == previous.shadow_map_size);

    // A subsequent good commit succeeds again.
    CHECK(render.request_quality(QualityPreset::High) == QualityState::Requested);
    render.commit_quality();
    CHECK(render.quality_state() == QualityState::Active);
    CHECK(render.active_quality().preset == QualityPreset::High);
}

TEST_CASE("Anisotropy clamps to detected capability") {
    RenderSystem render;
    CapabilityReport report;
    report.anisotropy = false;
    render.set_capability_report(report);

    (void)render.request_quality(QualityPreset::High);
    render.commit_quality();
    CHECK(render.active_quality().anisotropy == doctest::Approx(1.0f));
}
