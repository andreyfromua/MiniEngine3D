#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/audio.hpp>

using namespace mgl3d;

TEST_CASE("register_stream with null data returns valid handle") {
    AudioSystem audio;
    AudioStreamDesc d;
    d.data        = nullptr;
    d.byte_count  = 0;
    AudioStreamHandle h = audio.register_stream(d);
    CHECK(h.is_valid());
    CHECK(audio.stream_valid(h));
}

TEST_CASE("stream_valid false for null handle") {
    AudioSystem audio;
    CHECK_FALSE(audio.stream_valid(AudioStreamHandle{}));
}

TEST_CASE("stream_valid false after release") {
    AudioSystem audio;
    AudioStreamHandle h = audio.register_stream({});
    CHECK(audio.stream_valid(h));
    audio.release_stream(h);
    CHECK_FALSE(audio.stream_valid(h));
}

TEST_CASE("two streams have different handles") {
    AudioSystem audio;
    AudioStreamHandle h1 = audio.register_stream({});
    AudioStreamHandle h2 = audio.register_stream({});
    CHECK(h1.index != h2.index);
}

TEST_CASE("stream_duration is zero for empty stream") {
    AudioSystem audio;
    AudioStreamHandle h = audio.register_stream({});
    CHECK(audio.stream_duration(h) == doctest::Approx(0.0f));
}

TEST_CASE("stream_duration zero for null handle") {
    AudioSystem audio;
    CHECK(audio.stream_duration(AudioStreamHandle{}) == doctest::Approx(0.0f));
}

TEST_CASE("slot reused after release") {
    AudioSystem audio;
    AudioStreamHandle a = audio.register_stream({});
    const auto idx = a.index;
    audio.release_stream(a);
    AudioStreamHandle b = audio.register_stream({});
    CHECK(b.index == idx);
    CHECK(b.generation != a.generation);
}

TEST_CASE("custom buffer_frames is accepted") {
    AudioSystem audio;
    AudioStreamDesc d;
    d.buffer_frames = 8192;
    AudioStreamHandle h = audio.register_stream(d);
    CHECK(h.is_valid());
}
