#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/render.hpp>

using namespace mgl3d;

TEST_CASE("directional light defaults") {
    RenderSystem renderer;
    DirectionalLight dl = renderer.directional_light();
    CHECK(dl.intensity == doctest::Approx(1.0f));
    CHECK(dl.direction.y == doctest::Approx(-1.0f));
}

TEST_CASE("set_directional_light round-trips through getter") {
    RenderSystem renderer;
    DirectionalLight dl;
    dl.direction  = {0.577f, -0.577f, 0.577f};
    dl.color      = Color{1.0f, 0.9f, 0.8f, 1.0f};
    dl.intensity  = 2.5f;
    renderer.set_directional_light(dl);

    DirectionalLight got = renderer.directional_light();
    CHECK(got.intensity   == doctest::Approx(2.5f));
    CHECK(got.direction.x == doctest::Approx(0.577f));
    CHECK(got.color.g     == doctest::Approx(0.9f));
}

TEST_CASE("ambient light defaults") {
    RenderSystem renderer;
    AmbientLight al = renderer.ambient_light();
    CHECK(al.intensity == doctest::Approx(0.1f));
}

TEST_CASE("set_ambient_light round-trips through getter") {
    RenderSystem renderer;
    AmbientLight al;
    al.color     = Color{0.2f, 0.3f, 0.4f, 1.0f};
    al.intensity = 0.35f;
    renderer.set_ambient_light(al);

    AmbientLight got = renderer.ambient_light();
    CHECK(got.intensity  == doctest::Approx(0.35f));
    CHECK(got.color.b    == doctest::Approx(0.4f));
}

TEST_CASE("directional light can be updated multiple times") {
    RenderSystem renderer;
    DirectionalLight dl;
    dl.intensity = 1.0f;
    renderer.set_directional_light(dl);
    dl.intensity = 3.0f;
    renderer.set_directional_light(dl);
    CHECK(renderer.directional_light().intensity == doctest::Approx(3.0f));
}

TEST_CASE("active_camera_fov defaults to approximately 60 degrees") {
    RenderSystem renderer;
    const float fov = renderer.active_camera_fov();
    // ~1.047 radians = 60 degrees
    CHECK(fov > 1.0f);
    CHECK(fov < 1.1f);
}

TEST_CASE("set_active_camera_fov round-trips") {
    RenderSystem renderer;
    renderer.set_active_camera_fov(0.7854f);  // 45 degrees
    CHECK(renderer.active_camera_fov() == doctest::Approx(0.7854f));
}

TEST_CASE("set_active_camera_fov ignores zero and negative") {
    RenderSystem renderer;
    const float orig = renderer.active_camera_fov();
    renderer.set_active_camera_fov(0.0f);
    CHECK(renderer.active_camera_fov() == doctest::Approx(orig));
    renderer.set_active_camera_fov(-1.0f);
    CHECK(renderer.active_camera_fov() == doctest::Approx(orig));
}

TEST_CASE("shadow volume settings default disabled") {
    RenderSystem renderer;
    const ShadowVolumeSettings settings = renderer.shadow_volume_settings();
    CHECK(settings.enabled == false);
    CHECK(settings.opacity == doctest::Approx(0.42f));
    CHECK(settings.extrusion_distance == doctest::Approx(50.0f));
    CHECK(settings.max_volume_vertices == 200000u);
    CHECK(settings.max_shadowed_spot_lights == 4u);
}

TEST_CASE("shadow volume settings round-trip") {
    RenderSystem renderer;
    ShadowVolumeSettings settings;
    settings.enabled = true;
    settings.opacity = 0.35f;
    settings.extrusion_distance = 80.0f;
    settings.max_volume_vertices = 4096u;
    settings.max_shadowed_spot_lights = 2u;

    renderer.set_shadow_volume_settings(settings);
    const ShadowVolumeSettings got = renderer.shadow_volume_settings();
    CHECK(got.enabled == true);
    CHECK(got.opacity == doctest::Approx(0.35f));
    CHECK(got.extrusion_distance == doctest::Approx(80.0f));
    CHECK(got.max_volume_vertices == 4096u);
    CHECK(got.max_shadowed_spot_lights == 2u);
}

TEST_CASE("shadow volume settings clamp unsafe values") {
    RenderSystem renderer;
    ShadowVolumeSettings settings;
    settings.opacity = 3.0f;
    settings.extrusion_distance = -4.0f;
    settings.max_volume_vertices = 0u;
    settings.max_shadowed_spot_lights = kMaxSpotLights + 10u;

    renderer.set_shadow_volume_settings(settings);
    const ShadowVolumeSettings got = renderer.shadow_volume_settings();
    CHECK(got.opacity == doctest::Approx(1.0f));
    CHECK(got.extrusion_distance == doctest::Approx(1.0f));
    CHECK(got.max_volume_vertices == 3u);
    CHECK(got.max_shadowed_spot_lights == kMaxSpotLights);
}
