#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/audio.hpp>

using namespace mgl3d;

// Helpers to build synthetic raw-PCM clips (no OGG decode needed in tests)
static AudioClipDesc make_pcm_desc(const std::vector<float>& samples,
                                   std::uint32_t sample_rate = 44100,
                                   std::uint8_t channels = 1) {
    AudioClipDesc d;
    d.data        = samples.data();
    d.byte_count  = static_cast<std::uint32_t>(samples.size() * sizeof(float));
    d.sample_rate = sample_rate;
    d.channels    = channels;
    d.is_ogg      = false;
    return d;
}

TEST_CASE("register_clip returns a valid handle") {
    AudioSystem audio;
    std::vector<float> pcm(44100, 0.0f);
    AudioClipHandle h = audio.register_clip(make_pcm_desc(pcm));
    CHECK(h.is_valid());
    CHECK(audio.clip_valid(h));
}

TEST_CASE("clip_valid false for null handle") {
    AudioSystem audio;
    CHECK_FALSE(audio.clip_valid(AudioClipHandle{}));
}

TEST_CASE("clip_valid false after release") {
    AudioSystem audio;
    std::vector<float> pcm(100, 0.0f);
    AudioClipHandle h = audio.register_clip(make_pcm_desc(pcm));
    CHECK(audio.clip_valid(h));
    audio.release_clip(h);
    CHECK_FALSE(audio.clip_valid(h));
}

TEST_CASE("two clips have different handles") {
    AudioSystem audio;
    std::vector<float> pcm(100, 0.0f);
    AudioClipHandle h1 = audio.register_clip(make_pcm_desc(pcm));
    AudioClipHandle h2 = audio.register_clip(make_pcm_desc(pcm));
    CHECK(h1.index != h2.index);
}

TEST_CASE("clip_duration for mono 44100Hz 1-second clip") {
    AudioSystem audio;
    // 1 second mono at 44100 Hz = 44100 float samples
    std::vector<float> pcm(44100, 0.0f);
    AudioClipHandle h = audio.register_clip(make_pcm_desc(pcm, 44100, 1));
    CHECK(audio.clip_duration(h) == doctest::Approx(1.0f).epsilon(0.001f));
}

TEST_CASE("clip_duration for stereo 44100Hz 0.5-second clip") {
    AudioSystem audio;
    // 0.5 sec stereo = 22050 frames = 44100 float samples
    std::vector<float> pcm(44100, 0.0f);
    AudioClipHandle h = audio.register_clip(make_pcm_desc(pcm, 44100, 2));
    CHECK(audio.clip_duration(h) == doctest::Approx(0.5f).epsilon(0.001f));
}

TEST_CASE("clip_duration zero for null handle") {
    AudioSystem audio;
    CHECK(audio.clip_duration(AudioClipHandle{}) == doctest::Approx(0.0f));
}

TEST_CASE("slot is reused after release") {
    AudioSystem audio;
    std::vector<float> pcm(100, 0.0f);
    AudioClipHandle a = audio.register_clip(make_pcm_desc(pcm));
    const auto idx = a.index;
    audio.release_clip(a);
    AudioClipHandle b = audio.register_clip(make_pcm_desc(pcm));
    CHECK(b.index == idx);
    CHECK(b.generation != a.generation);
}

TEST_CASE("empty clip (null data) registers without crash") {
    AudioSystem audio;
    AudioClipDesc d;
    AudioClipHandle h = audio.register_clip(d);
    CHECK(h.is_valid());
    CHECK(audio.clip_duration(h) == doctest::Approx(0.0f));
}
