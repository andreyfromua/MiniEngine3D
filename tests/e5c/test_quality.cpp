#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/particle.hpp>

using namespace mgl3d;

TEST_CASE("DensityTier::Full: normal emission") {
    ParticleSystem ps;
    ParticleQualitySettings qs;
    qs.tier = DensityTier::Full;
    ps.apply_quality(qs);

    EmitterResourceDesc desc;
    desc.emission_rate = 100.0f;
    desc.lifetime      = {5.0f, 5.0f};
    desc.max_particles = 64;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    ps.update_fixed(1.0f);
    CHECK(ps.emitter_live_count(eh) > 0);
}

TEST_CASE("DensityTier::Disabled: no particles emitted") {
    ParticleSystem ps;
    ParticleQualitySettings qs;
    qs.tier = DensityTier::Disabled;
    ps.apply_quality(qs);

    EmitterResourceDesc desc;
    desc.emission_rate = 100.0f;
    desc.lifetime      = {5.0f, 5.0f};
    desc.max_particles = 64;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    ps.update_fixed(1.0f);
    CHECK(ps.emitter_live_count(eh) == 0);
}

TEST_CASE("disable_decorative=true: decorative emitters disabled, essential run") {
    ParticleSystem ps;

    EmitterResourceDesc decorative_desc;
    decorative_desc.emission_rate = 100.0f;
    decorative_desc.lifetime      = {5.0f, 5.0f};
    decorative_desc.max_particles = 64;
    decorative_desc.readability   = ReadabilityTier::Decorative;
    auto rh_dec = ps.register_emitter_resource(decorative_desc);
    auto eh_dec = ps.create_emitter(rh_dec);

    EmitterResourceDesc essential_desc;
    essential_desc.emission_rate = 100.0f;
    essential_desc.lifetime      = {5.0f, 5.0f};
    essential_desc.max_particles = 64;
    essential_desc.readability   = ReadabilityTier::Essential;
    auto rh_ess = ps.register_emitter_resource(essential_desc);
    auto eh_ess = ps.create_emitter(rh_ess);

    ParticleQualitySettings qs;
    qs.tier               = DensityTier::Full;
    qs.disable_decorative = true;
    ps.apply_quality(qs);

    ps.start(eh_dec);
    ps.start(eh_ess);
    ps.update_fixed(1.0f);

    CHECK(ps.emitter_live_count(eh_dec) == 0);
    CHECK(ps.emitter_live_count(eh_ess) > 0);
}

TEST_CASE("rate_scale=0.5 produces fewer particles than rate_scale=1.0") {
    // Run two systems: one with full rate, one with half rate
    ParticleSystem ps_full;
    {
        EmitterResourceDesc desc;
        desc.emission_rate = 100.0f;
        desc.lifetime      = {5.0f, 5.0f};
        desc.max_particles = 256;
        auto rh = ps_full.register_emitter_resource(desc);
        auto eh = ps_full.create_emitter(rh);
        ps_full.start(eh);
        ps_full.update_fixed(1.0f);
    }

    ParticleSystem ps_half;
    {
        ParticleQualitySettings qs;
        qs.rate_scale = 0.5f;
        ps_half.apply_quality(qs);

        EmitterResourceDesc desc;
        desc.emission_rate = 100.0f;
        desc.lifetime      = {5.0f, 5.0f};
        desc.max_particles = 256;
        auto rh = ps_half.register_emitter_resource(desc);
        auto eh = ps_half.create_emitter(rh);
        ps_half.start(eh);
        ps_half.update_fixed(1.0f);
    }

    auto diag_full = ps_full.diagnostics();
    auto diag_half = ps_half.diagnostics();
    CHECK(diag_half.live_particles < diag_full.live_particles);
}

TEST_CASE("capacity_scale affects reserved_particles in diagnostics") {
    ParticleSystem ps;
    ParticleQualitySettings qs;
    qs.capacity_scale = 0.5f;
    ps.apply_quality(qs);

    EmitterResourceDesc desc;
    desc.max_particles = 100;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);

    auto diag = ps.diagnostics();
    // capacity_scale=0.5 => effective capacity ~ 50
    CHECK(diag.reserved_particles <= 60);
    CHECK(diag.reserved_particles >= 40);
    (void)eh;
}
