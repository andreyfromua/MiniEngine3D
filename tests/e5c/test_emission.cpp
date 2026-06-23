#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/particle.hpp>

using namespace mgl3d;

TEST_CASE("create_emitter returns valid handle") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    CHECK(eh.is_valid());
    CHECK(ps.emitter_valid(eh));
}

TEST_CASE("emitter starts NOT playing") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    CHECK_FALSE(ps.is_playing(eh));
    CHECK_FALSE(ps.is_paused(eh));
}

TEST_CASE("start then update produces particles") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 10.0f;
    desc.lifetime      = {5.0f, 5.0f};
    desc.max_particles = 64;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    ps.update_fixed(1.0f);
    CHECK(ps.emitter_live_count(eh) > 0);
}

TEST_CASE("stop_and_clear empties particles") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 10.0f;
    desc.lifetime      = {5.0f, 5.0f};
    desc.max_particles = 64;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    ps.update_fixed(1.0f);
    CHECK(ps.emitter_live_count(eh) > 0);
    ps.stop_and_clear(eh);
    CHECK(ps.emitter_live_count(eh) == 0);
}

TEST_CASE("pause prevents particle advance") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 10.0f;
    desc.lifetime      = {5.0f, 5.0f};
    desc.max_particles = 64;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    ps.update_fixed(0.5f);
    auto count_before = ps.emitter_live_count(eh);
    ps.pause(eh);
    ps.update_fixed(0.5f);
    auto count_after = ps.emitter_live_count(eh);
    CHECK(count_after == count_before);
}

TEST_CASE("resume after pause advances again") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 10.0f;
    desc.lifetime      = {5.0f, 5.0f};
    desc.max_particles = 64;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    ps.update_fixed(0.5f);
    ps.pause(eh);
    auto count_paused = ps.emitter_live_count(eh);
    ps.resume(eh);
    ps.update_fixed(0.5f);
    auto count_resumed = ps.emitter_live_count(eh);
    CHECK(count_resumed >= count_paused);
}

TEST_CASE("burst queues immediate particles") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 0.0f;       // no continuous emission
    desc.lifetime      = {10.0f, 10.0f};
    desc.max_particles = 64;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    ps.burst(eh, 5);
    ps.update_fixed(0.016f);
    CHECK(ps.emitter_live_count(eh) >= 5);
}

TEST_CASE("stop_emitting halts new emission, existing particles expire") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 20.0f;
    desc.lifetime      = {0.5f, 0.5f};
    desc.max_particles = 64;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    ps.update_fixed(0.1f);
    ps.stop_emitting(eh);
    // After enough time, existing particles expire
    ps.update_fixed(0.6f);
    CHECK(ps.emitter_live_count(eh) == 0);
}

TEST_CASE("restart resets clock and clears particles") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 10.0f;
    desc.lifetime      = {5.0f, 5.0f};
    desc.max_particles = 64;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    ps.update_fixed(1.0f);
    CHECK(ps.emitter_live_count(eh) > 0);
    ps.restart(eh);
    CHECK(ps.emitter_live_count(eh) == 0);
}

TEST_CASE("timed burst fires at correct time") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_modes = static_cast<std::uint8_t>(EmissionMode::Burst);
    desc.lifetime       = {10.0f, 10.0f};
    desc.max_particles  = 64;
    BurstEntry be;
    be.time  = 0.5f;
    be.count = 10;
    desc.bursts.push_back(be);
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);

    // Before burst time: no particles
    ps.update_fixed(0.4f);
    auto before = ps.emitter_live_count(eh);
    CHECK(before == 0);

    // After crossing burst time: particles appear
    ps.update_fixed(0.15f);
    auto after = ps.emitter_live_count(eh);
    CHECK(after > 0);
}

TEST_CASE("destroy_emitter invalidates handle") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    CHECK(ps.emitter_valid(eh));
    ps.destroy_emitter(eh);
    CHECK_FALSE(ps.emitter_valid(eh));
}
