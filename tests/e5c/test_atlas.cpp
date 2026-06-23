#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/particle.hpp>

using namespace mgl3d;

TEST_CASE("fixed frame: particles use start_frame") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate     = 100.0f;
    desc.lifetime          = {10.0f, 10.0f};
    desc.max_particles     = 64;
    desc.atlas.cols        = 4;
    desc.atlas.rows        = 4;
    desc.atlas.start_frame = 3;
    desc.atlas.sequential  = false;
    desc.atlas.randomize_start = false;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    ps.update_fixed(0.016f);

    auto rd = ps.emitter_render_data(eh);
    CHECK(rd.count > 0);
    bool all_start = true;
    for (std::uint32_t i = 0; i < rd.count; ++i) {
        if (rd.particles[i].atlas_frame != 3) {
            all_start = false;
            break;
        }
    }
    CHECK(all_start);
}

TEST_CASE("sequential: atlas_frame advances over time") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate     = 1000.0f;
    desc.lifetime          = {10.0f, 10.0f};
    desc.max_particles     = 128;
    desc.atlas.cols        = 4;
    desc.atlas.rows        = 4;  // 16 total frames
    desc.atlas.start_frame = 0;
    desc.atlas.frame_rate  = 12.0f;
    desc.atlas.sequential  = true;
    desc.atlas.loop        = true;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    // Spawn particles on first frame
    ps.update_fixed(0.001f);
    // Run long enough for frames to advance (>1/12 second)
    ps.update_fixed(0.5f);

    auto rd = ps.emitter_render_data(eh);
    CHECK(rd.count > 0);
    bool any_advanced = false;
    for (std::uint32_t i = 0; i < rd.count; ++i) {
        if (rd.particles[i].atlas_frame > 0) {
            any_advanced = true;
            break;
        }
    }
    CHECK(any_advanced);
}

TEST_CASE("randomize_start: particles spawn with different starting frames") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate         = 1000.0f;
    desc.lifetime              = {10.0f, 10.0f};
    desc.max_particles         = 128;
    desc.atlas.cols            = 4;
    desc.atlas.rows            = 4;   // 16 frames
    desc.atlas.sequential      = false;
    desc.atlas.randomize_start = true;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    ps.update_fixed(0.016f);

    auto rd = ps.emitter_render_data(eh);
    CHECK(rd.count > 1);
    // Check there's variance in starting frames
    bool spread = false;
    std::uint32_t first = rd.particles[0].atlas_frame;
    for (std::uint32_t i = 1; i < rd.count; ++i) {
        if (rd.particles[i].atlas_frame != first) {
            spread = true;
            break;
        }
    }
    CHECK(spread);
}

TEST_CASE("loop=false: frame does not advance past last frame") {
    ParticleSystem ps;
    EmitterResourceDesc desc;
    desc.emission_rate     = 1000.0f;
    desc.lifetime          = {10.0f, 10.0f};
    desc.max_particles     = 128;
    desc.atlas.cols        = 2;
    desc.atlas.rows        = 2;   // 4 frames (0,1,2,3)
    desc.atlas.start_frame = 0;
    desc.atlas.frame_rate  = 30.0f;
    desc.atlas.sequential  = true;
    desc.atlas.loop        = false;
    auto rh = ps.register_emitter_resource(desc);
    auto eh = ps.create_emitter(rh);
    ps.start(eh);
    // Spawn particles
    ps.update_fixed(0.001f);
    // Run long enough to exceed all frames
    ps.update_fixed(2.0f);

    auto rd = ps.emitter_render_data(eh);
    CHECK(rd.count > 0);
    std::uint32_t total_frames = 4u;
    bool all_at_last = true;
    for (std::uint32_t i = 0; i < rd.count; ++i) {
        if (rd.particles[i].atlas_frame >= total_frames) {
            all_at_last = false;
            break;
        }
    }
    CHECK(all_at_last);
}
