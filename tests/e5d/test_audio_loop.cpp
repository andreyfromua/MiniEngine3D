#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/audio.hpp>

using namespace mgl3d;

static AudioClipHandle make_clip(AudioSystem& audio, float duration_sec,
                                 std::uint32_t sr = 44100) {
    std::uint32_t n = static_cast<std::uint32_t>(duration_sec * static_cast<float>(sr));
    std::vector<float> pcm(n, 0.0f);
    AudioClipDesc d;
    d.data        = pcm.data();
    d.byte_count  = static_cast<std::uint32_t>(pcm.size() * sizeof(float));
    d.sample_rate = sr;
    d.channels    = 1;
    d.is_ogg      = false;
    return audio.register_clip(d);
}

TEST_CASE("Once mode: voice stops after one play") {
    AudioSystem audio;
    AudioClipHandle clip = make_clip(audio, 1.0f);
    AudioPlayDesc d;
    d.loop_mode = AudioLoopMode::Once;
    AudioVoiceHandle v = audio.play_clip(clip, d);
    audio.update(1.5f);
    CHECK_FALSE(audio.voice_valid(v));
}

TEST_CASE("Loop mode: voice wraps and remains valid") {
    AudioSystem audio;
    AudioClipHandle clip = make_clip(audio, 1.0f);
    AudioPlayDesc d;
    d.loop_mode = AudioLoopMode::Loop;
    AudioVoiceHandle v = audio.play_clip(clip, d);
    audio.update(2.5f);  // advance 2.5 loops
    CHECK(audio.voice_valid(v));
    CHECK(audio.voice_playing(v));
    // Time should have wrapped: 2.5 mod 1.0 = 0.5
    CHECK(audio.voice_time(v) == doctest::Approx(0.5f).epsilon(0.005f));
}

TEST_CASE("Loop mode: single update wraps correctly") {
    AudioSystem audio;
    AudioClipHandle clip = make_clip(audio, 1.0f);
    AudioPlayDesc d;
    d.loop_mode = AudioLoopMode::Loop;
    AudioVoiceHandle v = audio.play_clip(clip, d);
    audio.update(1.0f);  // exactly one loop
    CHECK(audio.voice_valid(v));
    CHECK(audio.voice_time(v) == doctest::Approx(0.0f).epsilon(0.005f));
}

TEST_CASE("RegionLoop mode: loops between start and end") {
    AudioSystem audio;
    AudioClipHandle clip = make_clip(audio, 2.0f);
    AudioPlayDesc d;
    d.loop_mode  = AudioLoopMode::RegionLoop;
    d.loop_start = 0.5f;
    d.loop_end   = 1.5f;  // region length = 1.0s
    AudioVoiceHandle v = audio.play_clip(clip, d);
    // Advance to 0.7 (inside region)
    audio.update(0.7f);
    CHECK(audio.voice_time(v) == doctest::Approx(0.7f).epsilon(0.005f));
    // Advance past end: 0.7 + 1.0 = 1.7 -> wraps to (1.7-1.5)+0.5 = 0.7
    audio.update(1.0f);
    CHECK(audio.voice_valid(v));
    CHECK(audio.voice_time(v) >= 0.5f);
    CHECK(audio.voice_time(v) < 1.5f);
}

TEST_CASE("seek sets voice time") {
    AudioSystem audio;
    AudioClipHandle clip = make_clip(audio, 5.0f);
    AudioVoiceHandle v = audio.play_clip(clip);
    audio.seek(v, 2.5f);
    CHECK(audio.voice_time(v) == doctest::Approx(2.5f).epsilon(0.001f));
}

TEST_CASE("seek clamps to 0") {
    AudioSystem audio;
    AudioClipHandle clip = make_clip(audio, 5.0f);
    AudioVoiceHandle v = audio.play_clip(clip);
    audio.seek(v, -1.0f);
    CHECK(audio.voice_time(v) == doctest::Approx(0.0f));
}

TEST_CASE("seek clamps to duration") {
    AudioSystem audio;
    AudioClipHandle clip = make_clip(audio, 5.0f);
    AudioVoiceHandle v = audio.play_clip(clip);
    audio.seek(v, 99.0f);
    CHECK(audio.voice_time(v) == doctest::Approx(5.0f).epsilon(0.001f));
}

TEST_CASE("seek on null handle is no-op") {
    AudioSystem audio;
    audio.seek(AudioVoiceHandle{}, 1.0f);  // must not crash
}

TEST_CASE("update with dt=0 does not advance time") {
    AudioSystem audio;
    AudioClipHandle clip = make_clip(audio, 5.0f);
    AudioVoiceHandle v = audio.play_clip(clip);
    audio.update(0.0f);
    CHECK(audio.voice_time(v) == doctest::Approx(0.0f));
}

TEST_CASE("stream voice plays and advances time") {
    AudioSystem audio;
    AudioStreamHandle stream = audio.register_stream({});
    AudioPlayDesc d;
    d.loop_mode = AudioLoopMode::Loop;
    AudioVoiceHandle v = audio.play_stream(stream, d);
    audio.update(0.1f);
    CHECK(audio.voice_valid(v));
    CHECK(audio.voice_playing(v));
}
