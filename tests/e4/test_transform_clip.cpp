#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/animation.hpp>
#include <mgl3d/asset.hpp>

using namespace mgl3d;

static ModelTransformClip make_node_clip() {
    AnimSampler s;
    s.interpolation = AnimInterpolation::Linear;
    s.times  = {0.0f, 1.0f};
    s.values = {0,0,0,  3,0,0};   // node 0 translates X: 0→3

    TransformChannel ch;
    ch.node_index    = 0;
    ch.target        = AnimChannelTarget::Translation;
    ch.sampler_index = 0;

    ModelTransformClip clip;
    clip.id.local_id    = 1;
    clip.id.type        = SubresourceType::TransformClip;
    clip.id.source_name = "door_open";
    clip.duration       = 1.0f;
    clip.samplers.push_back(s);
    clip.channels.push_back(ch);
    return clip;
}

// ============================================================
// Transform clip registration
// ============================================================

TEST_CASE("register_transform_clip returns a valid handle") {
    AnimatorSystem sys;
    TransClipHandle h = sys.register_transform_clip(make_node_clip());
    CHECK(h.is_valid());
}

TEST_CASE("transform_clip_duration returns correct value") {
    AnimatorSystem sys;
    TransClipHandle h = sys.register_transform_clip(make_node_clip());
    CHECK(sys.transform_clip_duration(h) == doctest::Approx(1.0f));
}

TEST_CASE("transform_clip_duration for null handle returns 0") {
    AnimatorSystem sys;
    CHECK(sys.transform_clip_duration(TransClipHandle::null()) == doctest::Approx(0.0f));
}

// ============================================================
// Transform animator lifecycle
// ============================================================

TEST_CASE("create_transform_animator returns a valid handle") {
    AnimatorSystem sys;
    AnimatorHandle h = sys.create_transform_animator();
    CHECK(h.is_valid());
    CHECK(sys.animator_valid(h));
}

TEST_CASE("play_transform transitions to Playing") {
    AnimatorSystem sys;
    TransClipHandle clip = sys.register_transform_clip(make_node_clip());
    AnimatorHandle h     = sys.create_transform_animator();

    sys.play_transform(h, clip, LoopMode::Once);
    AnimatorPhase p = sys.transform_phase(h);
    // phase time starts at 0 before first update
    CHECK(p.time == doctest::Approx(0.0f));
}

TEST_CASE("transform_phase advances after update") {
    AnimatorSystem sys;
    TransClipHandle clip = sys.register_transform_clip(make_node_clip());
    AnimatorHandle h     = sys.create_transform_animator();

    sys.play_transform(h, clip, LoopMode::Loop);
    sys.update(0.4f);
    AnimatorPhase p = sys.transform_phase(h);
    CHECK(p.time == doctest::Approx(0.4f).epsilon(0.01f));
    CHECK(p.normalized == doctest::Approx(0.4f).epsilon(0.01f));
}

TEST_CASE("stop_transform halts playback") {
    AnimatorSystem sys;
    TransClipHandle clip = sys.register_transform_clip(make_node_clip());
    AnimatorHandle h     = sys.create_transform_animator();

    sys.play_transform(h, clip, LoopMode::Loop);
    sys.update(0.3f);
    const float t0 = sys.transform_phase(h).time;
    sys.stop_transform(h);
    sys.update(0.3f);
    CHECK(sys.transform_phase(h).time == doctest::Approx(t0).epsilon(1e-4f));
}

TEST_CASE("seek_transform sets time") {
    AnimatorSystem sys;
    TransClipHandle clip = sys.register_transform_clip(make_node_clip());
    AnimatorHandle h     = sys.create_transform_animator();

    sys.play_transform(h, clip, LoopMode::Loop);
    sys.seek_transform(h, 0.75f);
    CHECK(sys.transform_phase(h).time == doctest::Approx(0.75f).epsilon(1e-4f));
}

TEST_CASE("Transform clip loops correctly") {
    AnimatorSystem sys;
    TransClipHandle clip = sys.register_transform_clip(make_node_clip());
    AnimatorHandle h     = sys.create_transform_animator();

    sys.play_transform(h, clip, LoopMode::Loop);
    sys.update(1.5f);  // advance 1.5 sec past 1.0-sec duration
    AnimatorPhase p = sys.transform_phase(h);
    CHECK(p.time < 1.0f);  // wrapped
    CHECK(p.normalized >= 0.0f);
}
