#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/audio.hpp>

using namespace mgl3d;

static AudioClipHandle make_long_clip(AudioSystem& audio) {
    // 10-second mono clip
    std::vector<float> pcm(441000, 0.0f);
    AudioClipDesc d;
    d.data        = pcm.data();
    d.byte_count  = static_cast<std::uint32_t>(pcm.size() * sizeof(float));
    d.sample_rate = 44100;
    d.channels    = 1;
    d.is_ogg      = false;
    return audio.register_clip(d);
}

TEST_CASE("fade_to lowers volume toward target") {
    AudioSystem audio;
    AudioClipHandle clip = make_long_clip(audio);
    AudioVoiceHandle v = audio.play_clip(clip);
    CHECK(audio.voice_volume(v) == doctest::Approx(1.0f));

    audio.fade_to(v, 0.0f, 1.0f);  // fade to 0 over 1 second
    // After 0.5 seconds: volume should be near 0.5
    audio.update(0.5f);
    CHECK(audio.voice_volume(v) < 1.0f);
    CHECK(audio.voice_volume(v) > 0.0f);
}

TEST_CASE("fade_to reaches target volume after duration") {
    AudioSystem audio;
    AudioClipHandle clip = make_long_clip(audio);
    AudioVoiceHandle v = audio.play_clip(clip);

    audio.fade_to(v, 0.25f, 0.5f);
    audio.update(0.6f);  // past fade duration
    CHECK(audio.voice_volume(v) == doctest::Approx(0.25f).epsilon(0.01f));
}

TEST_CASE("fade_to with zero duration sets volume immediately") {
    AudioSystem audio;
    AudioClipHandle clip = make_long_clip(audio);
    AudioVoiceHandle v = audio.play_clip(clip);

    audio.fade_to(v, 0.1f, 0.0f);
    audio.update(0.01f);
    CHECK(audio.voice_volume(v) == doctest::Approx(0.1f).epsilon(0.01f));
}

TEST_CASE("cross_fade fades from-voice out and to-voice in") {
    AudioSystem audio;
    AudioClipHandle clip = make_long_clip(audio);

    AudioPlayDesc d1;
    d1.volume = 1.0f;
    AudioVoiceHandle from = audio.play_clip(clip, d1);

    AudioPlayDesc d2;
    d2.volume = 1.0f;
    AudioVoiceHandle to = audio.play_clip(clip, d2);

    audio.cross_fade(from, to, 1.0f);

    // to-voice volume set to 0 at the start of cross-fade
    CHECK(audio.voice_volume(to) == doctest::Approx(0.0f).epsilon(0.01f));

    // After half the duration:
    audio.update(0.5f);
    CHECK(audio.voice_volume(from) < 1.0f);
    CHECK(audio.voice_volume(from) > 0.0f);
    CHECK(audio.voice_volume(to) > 0.0f);
    CHECK(audio.voice_volume(to) < 1.0f);
}

TEST_CASE("cross_fade completes: from=0, to=target") {
    AudioSystem audio;
    AudioClipHandle clip = make_long_clip(audio);

    AudioVoiceHandle from = audio.play_clip(clip);
    AudioVoiceHandle to   = audio.play_clip(clip);

    audio.cross_fade(from, to, 0.5f);
    audio.update(0.6f);

    CHECK(audio.voice_volume(from) == doctest::Approx(0.0f).epsilon(0.01f));
    CHECK(audio.voice_volume(to)   == doctest::Approx(1.0f).epsilon(0.01f));
}

TEST_CASE("fade_to on null handle is a no-op") {
    AudioSystem audio;
    // Must not crash
    audio.fade_to(AudioVoiceHandle{}, 0.0f, 1.0f);
}

TEST_CASE("cross_fade on null handles is a no-op") {
    AudioSystem audio;
    audio.cross_fade(AudioVoiceHandle{}, AudioVoiceHandle{}, 1.0f);
}

TEST_CASE("EqualPower fade shape produces non-linear ramp") {
    AudioSystem audio;
    AudioClipHandle clip = make_long_clip(audio);
    AudioVoiceHandle v = audio.play_clip(clip);

    audio.fade_to(v, 0.0f, 1.0f, AudioFadeShape::EqualPower);
    audio.update(0.5f);
    // At t=0.5 with equal-power, alpha = sin(0.5 * pi/2) ≈ 0.707
    // volume = 1.0 - (1.0 - 0.0) * 0.707 ≈ 0.293
    const float vol = audio.voice_volume(v);
    CHECK(vol >= 0.0f);
    CHECK(vol <= 1.0f);
    // Equal-power midpoint (~0.293) should be distinctly below the linear midpoint (0.5)
    CHECK(vol < 0.45f);
}
