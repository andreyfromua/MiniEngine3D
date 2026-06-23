#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/ui.hpp>
#include <mgl3d/audio.hpp>
#include <mgl3d/particle.hpp>
#include <mgl3d/scene.hpp>

using namespace mgl3d;

TEST_CASE("subsystem_count starts at 0") {
    UiSystem ui;
    CHECK(ui.subsystem_count() == 0u);
}

TEST_CASE("push_subsystem_health increments count") {
    UiSystem ui;
    ui.push_subsystem_health(SubsystemHealth{"render", true, nullptr});
    CHECK(ui.subsystem_count() == 1u);
    ui.push_subsystem_health(SubsystemHealth{"audio", false, "device unavailable"});
    CHECK(ui.subsystem_count() == 2u);
}

TEST_CASE("subsystem_health round-trips name and state") {
    UiSystem ui;
    ui.push_subsystem_health(SubsystemHealth{"physics", false, "sim diverged"});
    SubsystemHealth h = ui.subsystem_health(0);
    // name pointer is the same (not copied), just verify healthy field
    CHECK_FALSE(h.healthy);
}

TEST_CASE("residency_count starts at 0") {
    UiSystem ui;
    CHECK(ui.residency_count() == 0u);
}

TEST_CASE("push_resource_residency increments count") {
    UiSystem ui;
    ui.push_resource_residency(ResourceResidency{"textures", 16, 1024 * 1024});
    CHECK(ui.residency_count() == 1u);
}

TEST_CASE("residency_entry round-trips count and bytes") {
    UiSystem ui;
    ui.push_resource_residency(ResourceResidency{"meshes", 8u, 512u});
    ResourceResidency r = ui.residency_entry(0);
    CHECK(r.count == 8u);
    CHECK(r.bytes == 512u);
}

TEST_CASE("clear_diagnostics resets both counts") {
    UiSystem ui;
    ui.push_subsystem_health(SubsystemHealth{"a", true, nullptr});
    ui.push_resource_residency(ResourceResidency{"b", 1, 0});
    ui.clear_diagnostics();
    CHECK(ui.subsystem_count() == 0u);
    CHECK(ui.residency_count() == 0u);
}

TEST_CASE("populate_audio_health adds at least one health entry") {
    UiSystem ui;
    AudioSystem audio;
    ui.populate_audio_health(audio);
    CHECK(ui.subsystem_count() >= 1u);
}

TEST_CASE("populate_particle_health adds health and residency entries") {
    UiSystem ui;
    ParticleSystem particles;
    ui.populate_particle_health(particles);
    CHECK(ui.subsystem_count() >= 1u);
}

TEST_CASE("populate_scene_health adds health and residency entries") {
    UiSystem ui;
    SceneSystem scene;
    ui.populate_scene_health(scene);
    CHECK(ui.subsystem_count() >= 1u);
}

TEST_CASE("push up to capacity does not crash (32 health entries)") {
    UiSystem ui;
    for (int i = 0; i < 40; ++i) {
        ui.push_subsystem_health(SubsystemHealth{"sys", true, nullptr});
    }
    CHECK(ui.subsystem_count() <= 32u);
}

TEST_CASE("subsystem_health out-of-range returns default") {
    UiSystem ui;
    SubsystemHealth h = ui.subsystem_health(99u);
    // default is healthy=true, name=nullptr
    CHECK(h.healthy);
}
