#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/audio.hpp>

using namespace mgl3d;

static AudioClipHandle make_1sec_clip(AudioSystem& audio) {
    std::vector<float> pcm(44100, 0.0f);
    AudioClipDesc d;
    d.data        = pcm.data();
    d.byte_count  = static_cast<std::uint32_t>(pcm.size() * sizeof(float));
    d.sample_rate = 44100;
    d.channels    = 1;
    d.is_ogg      = false;
    return audio.register_clip(d);
}

TEST_CASE("play_clip returns valid voice") {
    AudioSystem audio;
    AudioClipHandle clip = make_1sec_clip(audio);
    AudioVoiceHandle v = audio.play_clip(clip);
    CHECK(v.is_valid());
    CHECK(audio.voice_valid(v));
}

TEST_CASE("play_clip with invalid clip returns invalid voice") {
    AudioSystem audio;
    AudioVoiceHandle v = audio.play_clip(AudioClipHandle{});
    CHECK_FALSE(v.is_valid());
}

TEST_CASE("voice is playing after play_clip") {
    AudioSystem audio;
    AudioClipHandle clip = make_1sec_clip(audio);
    AudioVoiceHandle v = audio.play_clip(clip);
    CHECK(audio.voice_playing(v));
    CHECK_FALSE(audio.voice_paused(v));
}

TEST_CASE("pause transitions to paused") {
    AudioSystem audio;
    AudioClipHandle clip = make_1sec_clip(audio);
    AudioVoiceHandle v = audio.play_clip(clip);
    audio.pause(v);
    CHECK(audio.voice_paused(v));
    CHECK_FALSE(audio.voice_playing(v));
}

TEST_CASE("resume after pause returns to playing") {
    AudioSystem audio;
    AudioClipHandle clip = make_1sec_clip(audio);
    AudioVoiceHandle v = audio.play_clip(clip);
    audio.pause(v);
    audio.resume(v);
    CHECK(audio.voice_playing(v));
    CHECK_FALSE(audio.voice_paused(v));
}

TEST_CASE("stop invalidates the handle") {
    AudioSystem audio;
    AudioClipHandle clip = make_1sec_clip(audio);
    AudioVoiceHandle v = audio.play_clip(clip);
    audio.stop(v);
    CHECK_FALSE(audio.voice_valid(v));
}

TEST_CASE("voice_time starts at 0") {
    AudioSystem audio;
    AudioClipHandle clip = make_1sec_clip(audio);
    AudioVoiceHandle v = audio.play_clip(clip);
    CHECK(audio.voice_time(v) == doctest::Approx(0.0f));
}

TEST_CASE("update advances voice time") {
    AudioSystem audio;
    AudioClipHandle clip = make_1sec_clip(audio);
    AudioVoiceHandle v = audio.play_clip(clip);
    audio.update(0.1f);
    CHECK(audio.voice_time(v) == doctest::Approx(0.1f).epsilon(0.001f));
}

TEST_CASE("paused voice does not advance time") {
    AudioSystem audio;
    AudioClipHandle clip = make_1sec_clip(audio);
    AudioVoiceHandle v = audio.play_clip(clip);
    audio.pause(v);
    audio.update(0.5f);
    CHECK(audio.voice_time(v) == doctest::Approx(0.0f));
}

TEST_CASE("voice stops automatically at end (Once mode)") {
    AudioSystem audio;
    AudioClipHandle clip = make_1sec_clip(audio);
    AudioVoiceHandle v = audio.play_clip(clip);
    // Advance past end
    audio.update(1.5f);
    CHECK_FALSE(audio.voice_valid(v));
}

TEST_CASE("voice_volume returns play desc volume") {
    AudioSystem audio;
    AudioClipHandle clip = make_1sec_clip(audio);
    AudioPlayDesc desc;
    desc.volume = 0.3f;
    AudioVoiceHandle v = audio.play_clip(clip, desc);
    CHECK(audio.voice_volume(v) == doctest::Approx(0.3f));
}

TEST_CASE("set_volume updates volume") {
    AudioSystem audio;
    AudioClipHandle clip = make_1sec_clip(audio);
    AudioVoiceHandle v = audio.play_clip(clip);
    audio.set_volume(v, 0.6f);
    CHECK(audio.voice_volume(v) == doctest::Approx(0.6f));
}

TEST_CASE("voice_pan defaults to 0") {
    AudioSystem audio;
    AudioClipHandle clip = make_1sec_clip(audio);
    AudioVoiceHandle v = audio.play_clip(clip);
    CHECK(audio.voice_pan(v) == doctest::Approx(0.0f));
}

TEST_CASE("set_pan updates pan") {
    AudioSystem audio;
    AudioClipHandle clip = make_1sec_clip(audio);
    AudioVoiceHandle v = audio.play_clip(clip);
    audio.set_pan(v, -0.5f);
    CHECK(audio.voice_pan(v) == doctest::Approx(-0.5f));
}

TEST_CASE("play_stream returns valid voice") {
    AudioSystem audio;
    AudioStreamHandle stream = audio.register_stream({});
    AudioVoiceHandle v = audio.play_stream(stream);
    CHECK(v.is_valid());
    CHECK(audio.voice_playing(v));
}

TEST_CASE("voice_valid false for null handle") {
    AudioSystem audio;
    CHECK_FALSE(audio.voice_valid(AudioVoiceHandle{}));
}
