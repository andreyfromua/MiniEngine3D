#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/particle.hpp>

using namespace mgl3d;

static EmitterHandle make_emitter(ParticleSystem& ps, OverflowPolicy policy,
                                  std::uint32_t cap, float rate)
{
    EmitterResourceDesc desc;
    desc.emission_modes  = static_cast<std::uint8_t>(EmissionMode::Continuous);
    desc.emission_rate   = rate;
    desc.lifetime        = {100.0f, 100.0f};
    desc.max_particles   = cap;
    desc.overflow_policy = policy;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    return eh;
}

TEST_CASE("DropNewest: capacity capped, excess dropped") {
    ParticleSystem ps;
    auto eh = make_emitter(ps, OverflowPolicy::DropNewest, 5, 1000.0f);
    ps.update_fixed(1.0f);
    CHECK(ps.emitter_live_count(eh) == 5);
    CHECK(ps.emitter_dropped_count(eh) > 0);
}

TEST_CASE("DropOldest: capacity maintained, oldest replaced") {
    ParticleSystem ps;
    auto eh = make_emitter(ps, OverflowPolicy::DropOldest, 5, 1000.0f);
    ps.update_fixed(1.0f);
    // Live count should still be 5 (capacity)
    CHECK(ps.emitter_live_count(eh) == 5);
}

TEST_CASE("ReduceEmission: same as DropNewest for count") {
    ParticleSystem ps;
    auto eh = make_emitter(ps, OverflowPolicy::ReduceEmission, 5, 1000.0f);
    ps.update_fixed(1.0f);
    CHECK(ps.emitter_live_count(eh) == 5);
    CHECK(ps.emitter_dropped_count(eh) > 0);
}

TEST_CASE("emitter_dropped_count returns per-emitter dropped count") {
    ParticleSystem ps;
    auto eh = make_emitter(ps, OverflowPolicy::DropNewest, 3, 500.0f);
    ps.update_fixed(1.0f);
    auto dropped = ps.emitter_dropped_count(eh);
    CHECK(dropped > 0);
}
