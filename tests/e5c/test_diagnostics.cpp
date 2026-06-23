#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/particle.hpp>

using namespace mgl3d;

TEST_CASE("diagnostics live_particles accumulates across emitters") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 50.0f;
    desc.lifetime      = {5.0f, 5.0f};
    desc.max_particles = 64;

    auto rh  = ps.register_emitter_resource(desc);
    auto eh1 = ps.create_emitter(rh);
    auto eh2 = ps.create_emitter(rh);
    ps.start(eh1);
    ps.start(eh2);
    ps.update_fixed(1.0f);

    auto d = ps.diagnostics();
    auto live1 = ps.emitter_live_count(eh1);
    auto live2 = ps.emitter_live_count(eh2);
    CHECK(d.live_particles == live1 + live2);
}

TEST_CASE("spawned_total increases over time") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 10.0f;
    desc.lifetime      = {5.0f, 5.0f};
    desc.max_particles = 64;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    ps.update_fixed(1.0f);
    auto d1 = ps.diagnostics();
    ps.update_fixed(1.0f);
    auto d2 = ps.diagnostics();
    CHECK(d2.spawned_total > d1.spawned_total);
    (void)eh;
}

TEST_CASE("expired_total increases as particles die") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 100.0f;
    desc.lifetime      = {0.05f, 0.05f};
    desc.max_particles = 128;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    ps.update_fixed(0.1f);
    ps.stop_emitting(eh);
    ps.update_fixed(0.1f);
    auto d = ps.diagnostics();
    CHECK(d.expired_total > 0);
}

TEST_CASE("emitter_live_count matches pool state") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 30.0f;
    desc.lifetime      = {5.0f, 5.0f};
    desc.max_particles = 64;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    ps.update_fixed(1.0f);

    auto live = ps.emitter_live_count(eh);
    auto diag = ps.diagnostics();
    CHECK(diag.live_particles == live);
}

TEST_CASE("active and paused emitter counts correct") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 10.0f;
    desc.lifetime      = {5.0f, 5.0f};
    desc.max_particles = 64;
    auto rh = ps.register_emitter_resource(desc);
    auto eh1 = ps.create_emitter(rh);
    auto eh2 = ps.create_emitter(rh);
    ps.start(eh1);
    ps.start(eh2);
    ps.update_fixed(0.1f);

    auto d1 = ps.diagnostics();
    CHECK(d1.active_emitters == 2);
    CHECK(d1.paused_emitters == 0);

    ps.pause(eh2);
    ps.update_fixed(0.1f);
    auto d2 = ps.diagnostics();
    CHECK(d2.active_emitters == 1);
    CHECK(d2.paused_emitters == 1);
}

TEST_CASE("diagnostics after stop_and_clear: live=0") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 50.0f;
    desc.lifetime      = {5.0f, 5.0f};
    desc.max_particles = 64;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    ps.update_fixed(1.0f);
    CHECK(ps.diagnostics().live_particles > 0);
    ps.stop_and_clear(eh);
    CHECK(ps.diagnostics().live_particles == 0);
}

TEST_CASE("submission_count increments per update per active emitter") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate = 10.0f;
    desc.lifetime      = {5.0f, 5.0f};
    desc.max_particles = 64;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);

    ps.update_fixed(0.1f);
    auto d1 = ps.diagnostics();
    ps.update_fixed(0.1f);
    auto d2 = ps.diagnostics();

    CHECK(d2.submission_count > d1.submission_count);
    (void)eh;
}
