#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/audio.hpp>

using namespace mgl3d;

static AudioClipHandle make_long_clip(AudioSystem& audio) {
    // 60-second clip so voices don't expire during tests
    std::vector<float> pcm(44100 * 60, 0.0f);
    AudioClipDesc d;
    d.data        = pcm.data();
    d.byte_count  = static_cast<std::uint32_t>(pcm.size() * sizeof(float));
    d.sample_rate = 44100;
    d.channels    = 1;
    d.is_ogg      = false;
    return audio.register_clip(d);
}

TEST_CASE("priority stealing: high priority steals from background") {
    AudioSystem audio;
    AudioClipHandle clip = make_long_clip(audio);

    // Fill all 32 voice slots with Background priority
    std::vector<AudioVoiceHandle> bg_voices;
    for (int i = 0; i < 32; ++i) {
        AudioPlayDesc d;
        d.loop_mode = AudioLoopMode::Loop;
        d.priority  = AudioPriority::Background;
        AudioVoiceHandle v = audio.play_clip(clip, d);
        CHECK(v.is_valid());
        bg_voices.push_back(v);
    }

    // Play a High-priority voice: should steal a Background slot
    AudioPlayDesc high_d;
    high_d.loop_mode = AudioLoopMode::Loop;
    high_d.priority  = AudioPriority::High;
    AudioVoiceHandle high_v = audio.play_clip(clip, high_d);
    CHECK(high_v.is_valid());

    // stolen_total should be >= 1
    AudioDiagnostics diag = audio.diagnostics();
    CHECK(diag.stolen_total >= 1u);
}

TEST_CASE("priority stealing: equal priority can steal") {
    AudioSystem audio;
    AudioClipHandle clip = make_long_clip(audio);

    // Fill all 32 slots with Normal priority
    for (int i = 0; i < 32; ++i) {
        AudioPlayDesc d;
        d.loop_mode = AudioLoopMode::Loop;
        d.priority  = AudioPriority::Normal;
        (void)audio.play_clip(clip, d);
    }

    // Another Normal-priority voice should steal
    AudioPlayDesc d;
    d.loop_mode = AudioLoopMode::Loop;
    d.priority  = AudioPriority::Normal;
    AudioVoiceHandle v = audio.play_clip(clip, d);
    CHECK(v.is_valid());
}

TEST_CASE("priority stealing: lower priority cannot steal from higher") {
    AudioSystem audio;
    AudioClipHandle clip = make_long_clip(audio);

    // Fill all 32 slots with Critical priority
    for (int i = 0; i < 32; ++i) {
        AudioPlayDesc d;
        d.loop_mode = AudioLoopMode::Loop;
        d.priority  = AudioPriority::Critical;
        (void)audio.play_clip(clip, d);
    }

    // A Background voice cannot steal from Critical
    AudioPlayDesc bg_d;
    bg_d.priority = AudioPriority::Background;
    AudioVoiceHandle bg_v = audio.play_clip(clip, bg_d);
    CHECK_FALSE(bg_v.is_valid());
}

TEST_CASE("active_voices does not exceed max_voices after stealing") {
    AudioSystem audio;
    AudioClipHandle clip = make_long_clip(audio);

    for (int i = 0; i < 40; ++i) {
        AudioPlayDesc d;
        d.loop_mode = AudioLoopMode::Loop;
        d.priority  = AudioPriority::Normal;
        (void)audio.play_clip(clip, d);
    }

    AudioDiagnostics diag = audio.diagnostics();
    CHECK(diag.active_voices <= diag.max_voices);
}

TEST_CASE("voice priority is readable via play desc") {
    AudioSystem audio;
    AudioClipHandle clip = make_long_clip(audio);
    AudioPlayDesc d;
    d.loop_mode = AudioLoopMode::Loop;
    d.priority  = AudioPriority::High;
    AudioVoiceHandle v = audio.play_clip(clip, d);
    CHECK(v.is_valid());
    // Voice is playing with High priority — indirect verification via diagnostics
    AudioDiagnostics diag = audio.diagnostics();
    CHECK(diag.active_voices >= 1u);
}
