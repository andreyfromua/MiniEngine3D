#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/render.hpp>

using namespace mgl3d;

TEST_CASE("post_profile defaults: tonemap enabled, no bloom or FXAA") {
    RenderSystem renderer;
    PostProcessingProfile p = renderer.post_profile(0);
    CHECK(p.tonemap);
    CHECK_FALSE(p.bloom.enabled);
    CHECK_FALSE(p.fxaa);
    CHECK(p.exposure == doctest::Approx(1.0f));
}

TEST_CASE("set_post_profile round-trips profile 0") {
    RenderSystem renderer;
    PostProcessingProfile p;
    p.tonemap                  = true;
    p.exposure                 = 1.5f;
    p.bloom.enabled            = true;
    p.bloom.intensity          = 0.4f;
    p.bloom.threshold          = 0.75f;
    p.vignette_intensity       = 0.3f;
    p.fxaa                     = true;
    renderer.set_post_profile(0, p);

    PostProcessingProfile got = renderer.post_profile(0);
    CHECK(got.exposure             == doctest::Approx(1.5f));
    CHECK(got.bloom.enabled);
    CHECK(got.bloom.intensity      == doctest::Approx(0.4f));
    CHECK(got.bloom.threshold      == doctest::Approx(0.75f));
    CHECK(got.vignette_intensity   == doctest::Approx(0.3f));
    CHECK(got.fxaa);
}

TEST_CASE("multiple profiles are independent") {
    RenderSystem renderer;
    PostProcessingProfile a;
    a.exposure = 2.0f;
    PostProcessingProfile b;
    b.exposure = 0.5f;
    renderer.set_post_profile(0, a);
    renderer.set_post_profile(1, b);

    CHECK(renderer.post_profile(0).exposure == doctest::Approx(2.0f));
    CHECK(renderer.post_profile(1).exposure == doctest::Approx(0.5f));
}

TEST_CASE("out-of-range profile id returns default") {
    RenderSystem renderer;
    PostProcessingProfile p;
    p.exposure = 5.0f;
    renderer.set_post_profile(0, p);
    // id 8 is out of range — should return default, not profile 0
    PostProcessingProfile out_of_range = renderer.post_profile(8);
    CHECK(out_of_range.exposure == doctest::Approx(1.0f));
    // negative id also returns default
    PostProcessingProfile neg = renderer.post_profile(-1);
    CHECK(neg.exposure == doctest::Approx(1.0f));
}

TEST_CASE("fog settings round-trip") {
    RenderSystem renderer;
    PostProcessingProfile p;
    p.fog.enabled = true;
    p.fog.density = 0.05f;
    p.fog.start   = 5.0f;
    p.fog.end     = 50.0f;
    p.fog.color   = Color{0.8f, 0.85f, 0.9f, 1.0f};
    renderer.set_post_profile(2, p);

    PostProcessingProfile got = renderer.post_profile(2);
    CHECK(got.fog.enabled);
    CHECK(got.fog.density == doctest::Approx(0.05f));
    CHECK(got.fog.start   == doctest::Approx(5.0f));
    CHECK(got.fog.end     == doctest::Approx(50.0f));
}

TEST_CASE("color grading defaults are neutral") {
    RenderSystem renderer;
    PostProcessingProfile p = renderer.post_profile(0);
    CHECK(p.saturation  == doctest::Approx(1.0f));
    CHECK(p.contrast    == doctest::Approx(1.0f));
    CHECK(p.brightness  == doctest::Approx(0.0f));
    CHECK(p.vignette_intensity == doctest::Approx(0.0f));
}
