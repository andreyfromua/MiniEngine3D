#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/particle.hpp>

using namespace mgl3d;

TEST_CASE("register_emitter_resource returns valid handle") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    auto h = ps.register_emitter_resource(desc);
    CHECK(h.is_valid());
    CHECK(ps.resource_valid(h));
}

TEST_CASE("resource_valid false for null handle") {
    ParticleSystem ps;
    EmitterResourceHandle null_h{};
    CHECK_FALSE(ps.resource_valid(null_h));
}

TEST_CASE("resource_valid false after release") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    auto h = ps.register_emitter_resource(desc);
    CHECK(ps.resource_valid(h));
    ps.release_emitter_resource(h);
    CHECK_FALSE(ps.resource_valid(h));
}

TEST_CASE("two resources have different indices") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    auto h1 = ps.register_emitter_resource(desc);
    auto h2 = ps.register_emitter_resource(desc);
    CHECK(h1.index != h2.index);
}

TEST_CASE("default desc does not crash") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    auto h = ps.register_emitter_resource(desc);
    CHECK(ps.resource_valid(h));
    ps.release_emitter_resource(h);
}
