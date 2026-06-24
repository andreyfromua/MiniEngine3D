#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/particle.hpp>
#include <cmath>

using namespace mgl3d;

TEST_CASE("after update particle positions change from origin") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 50.0f;
    desc.lifetime      = {5.0f, 5.0f};
    desc.speed         = {2.0f, 2.0f};
    desc.max_particles = 64;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    ps.update_fixed(0.1f);

    auto rd = ps.emitter_render_data(eh);
    bool any_moved = false;
    for (std::uint32_t i = 0; i < rd.count; ++i) {
        const auto& p = rd.particles[i];
        float dist2 = p.position.x * p.position.x
                    + p.position.y * p.position.y
                    + p.position.z * p.position.z;
        if (dist2 > 0.0001f) {
            any_moved = true;
            break;
        }
    }
    CHECK(any_moved);
}

TEST_CASE("live_count decrements as particles expire") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 100.0f;
    desc.lifetime      = {0.5f, 0.5f};   // longer lifetime so they're alive during "before"
    desc.max_particles = 256;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    // Small tick: emit particles with 0.5s lifetime, they should be alive
    ps.update_fixed(0.05f);
    auto before = ps.emitter_live_count(eh);
    CHECK(before > 0);
    // Stop emitting and wait past lifetime
    ps.stop_emitting(eh);
    ps.update_fixed(0.6f);
    auto after = ps.emitter_live_count(eh);
    CHECK(after < before);
}

TEST_CASE("particles with short lifetime all expire") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 50.0f;
    desc.lifetime      = {0.1f, 0.1f};
    desc.max_particles = 64;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    ps.update_fixed(0.1f);
    ps.stop_emitting(eh);
    // Update enough for lifetime 0.1 to expire
    ps.update_fixed(0.2f);
    CHECK(ps.emitter_live_count(eh) == 0);
}

TEST_CASE("world_transform offset spawns particles at offset position") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 50.0f;
    desc.lifetime      = {5.0f, 5.0f};
    desc.speed         = {0.0f, 0.0f};    // no movement
    desc.spread_angle  = 0.0f;
    desc.max_particles = 64;
    // Point spawn shape at origin
    desc.spawn_shape.type   = SpawnShape::Point;
    desc.spawn_shape.center = {0.0f, 0.0f, 0.0f};
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);

    // Translate emitter to (10, 0, 0)
    Mat4 xform = make_translation({10.0f, 0.0f, 0.0f});
    ps.set_emitter_transform(eh, xform);
    ps.start(eh);
    ps.update_fixed(0.1f);

    auto rd = ps.emitter_render_data(eh);
    CHECK(rd.count > 0);
    bool at_offset = false;
    for (std::uint32_t i = 0; i < rd.count; ++i) {
        if (std::abs(rd.particles[i].position.x - 10.0f) < 0.1f) {
            at_offset = true;
            break;
        }
    }
    CHECK(at_offset);
}

TEST_CASE("local-space simulation: positions relative to emitter") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate     = 50.0f;
    desc.lifetime          = {5.0f, 5.0f};
    desc.speed             = {0.0f, 0.0f};   // no movement
    desc.spread_angle      = 0.0f;
    desc.simulation_space  = SimulationSpace::Local;
    desc.max_particles     = 64;
    desc.spawn_shape.type  = SpawnShape::Point;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);

    // Translate emitter
    Mat4 xform = make_translation({5.0f, 0.0f, 0.0f});
    ps.set_emitter_transform(eh, xform);
    ps.start(eh);
    ps.update_fixed(0.1f);

    // Render entries should be in world space (transformed from local)
    auto rd = ps.emitter_render_data(eh);
    CHECK(rd.count > 0);
    // With local-space sim and emitter at x=5, particles at local origin
    // should appear at world x=5 in render output
    bool near_world_pos = false;
    for (std::uint32_t i = 0; i < rd.count; ++i) {
        if (std::abs(rd.particles[i].position.x - 5.0f) < 0.5f) {
            near_world_pos = true;
            break;
        }
    }
    CHECK(near_world_pos);
}

TEST_CASE("size grows smoothly over lifetime") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 20.0f;
    desc.lifetime = {1.0f, 1.0f};
    desc.speed = {0.0f, 0.0f};
    desc.initial_size = {0.25f, 0.25f};
    desc.end_size_scale = 3.0f;
    desc.max_particles = 8;

    const auto resource = ps.register_emitter_resource(desc);
    const auto emitter = ps.create_emitter(resource);
    ps.start(emitter);
    ps.update_fixed(0.1f);
    const auto early = ps.emitter_render_data(emitter);
    REQUIRE(early.count > 0);
    const float early_size = early.particles[0].size;

    ps.stop_emitting(emitter);
    ps.update_fixed(0.4f);
    const auto later = ps.emitter_render_data(emitter);
    REQUIRE(later.count > 0);
    CHECK(later.particles[0].size > early_size);
}

TEST_CASE("appearance atlas and aspect settings reach render data") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 20.0f;
    desc.lifetime = {1.0f, 1.0f};
    desc.appearance = ParticleAppearance::Smoke;
    desc.blend_mode = ParticleBlend::PremultipliedAlpha;
    desc.aspect_ratio = 1.4f;
    desc.atlas.cols = 4;
    desc.atlas.rows = 2;
    desc.max_particles = 8;

    const auto resource = ps.register_emitter_resource(desc);
    const auto emitter = ps.create_emitter(resource);
    ps.start(emitter);
    ps.update_fixed(0.1f);

    const auto render = ps.emitter_render_data(emitter);
    CHECK(render.appearance == ParticleAppearance::Smoke);
    CHECK(render.blend_mode == ParticleBlend::PremultipliedAlpha);
    CHECK(render.aspect_ratio == doctest::Approx(1.4f));
    CHECK(render.atlas_cols == 4u);
    CHECK(render.atlas_rows == 2u);
}
