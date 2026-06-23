#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/audio.hpp>

using namespace mgl3d;

static AudioClipHandle make_clip(AudioSystem& audio) {
    std::vector<float> pcm(44100, 0.0f);
    AudioClipDesc d;
    d.data        = pcm.data();
    d.byte_count  = static_cast<std::uint32_t>(pcm.size() * sizeof(float));
    d.sample_rate = 44100;
    d.channels    = 1;
    d.is_ogg      = false;
    return audio.register_clip(d);
}

TEST_CASE("device_state is not Uninitialized after construction") {
    AudioSystem audio;
    // On native: Running; on browser: GestureLocked
    AudioDeviceState s = audio.device_state();
    CHECK(s != AudioDeviceState::Uninitialized);
}

TEST_CASE("unlock_audio on native is a no-op (stays Running)") {
    AudioSystem audio;
    if (audio.device_state() == AudioDeviceState::Running) {
        audio.unlock_audio();
        CHECK(audio.device_state() == AudioDeviceState::Running);
    }
}

TEST_CASE("unlock_audio transitions GestureLocked to Running") {
    AudioSystem audio;
    if (audio.device_state() == AudioDeviceState::GestureLocked) {
        audio.unlock_audio();
        CHECK(audio.device_state() == AudioDeviceState::Running);
    }
}

TEST_CASE("diagnostics initial state") {
    AudioSystem audio;
    AudioDiagnostics d = audio.diagnostics();
    CHECK(d.active_voices    == 0u);
    CHECK(d.stolen_total     == 0u);
    CHECK(d.underrun_count   == 0u);
    CHECK(d.clips_registered == 0u);
    CHECK(d.streams_registered == 0u);
    CHECK(d.buses_active     == 0u);
    CHECK(d.max_voices       >= 1u);
    CHECK(d.device_state != AudioDeviceState::Uninitialized);
}

TEST_CASE("diagnostics.clips_registered increments on register") {
    AudioSystem audio;
    CHECK(audio.diagnostics().clips_registered == 0u);
    AudioClipHandle h1 = make_clip(audio);
    CHECK(audio.diagnostics().clips_registered == 1u);
    AudioClipHandle h2 = make_clip(audio);
    CHECK(audio.diagnostics().clips_registered == 2u);
    audio.release_clip(h1);
    CHECK(audio.diagnostics().clips_registered == 1u);
    audio.release_clip(h2);
    CHECK(audio.diagnostics().clips_registered == 0u);
}

TEST_CASE("diagnostics.streams_registered increments on register") {
    AudioSystem audio;
    CHECK(audio.diagnostics().streams_registered == 0u);
    AudioStreamHandle h = audio.register_stream({});
    CHECK(audio.diagnostics().streams_registered == 1u);
    audio.release_stream(h);
    CHECK(audio.diagnostics().streams_registered == 0u);
}

TEST_CASE("diagnostics.buses_active increments on create_bus") {
    AudioSystem audio;
    CHECK(audio.diagnostics().buses_active == 0u);
    AudioBusHandle h = audio.create_bus();
    CHECK(audio.diagnostics().buses_active == 1u);
    audio.destroy_bus(h);
    CHECK(audio.diagnostics().buses_active == 0u);
}

TEST_CASE("diagnostics.active_voices tracks playing voices") {
    AudioSystem audio;
    AudioClipHandle clip = make_clip(audio);
    CHECK(audio.diagnostics().active_voices == 0u);

    AudioPlayDesc d;
    d.loop_mode = AudioLoopMode::Loop;
    AudioVoiceHandle v = audio.play_clip(clip, d);
    CHECK(audio.diagnostics().active_voices == 1u);

    audio.stop(v);
    CHECK(audio.diagnostics().active_voices == 0u);
}

TEST_CASE("diagnostics.active_voices decrements when voice expires naturally") {
    AudioSystem audio;
    AudioClipHandle clip = make_clip(audio);  // 1-second clip

    AudioVoiceHandle v = audio.play_clip(clip);
    CHECK(audio.diagnostics().active_voices == 1u);

    audio.update(1.5f);  // advance past end
    CHECK_FALSE(audio.voice_valid(v));
    CHECK(audio.diagnostics().active_voices == 0u);
}

TEST_CASE("diagnostics.underrun_count starts at 0") {
    AudioSystem audio;
    CHECK(audio.diagnostics().underrun_count == 0u);
}

TEST_CASE("listener can be set and retrieved") {
    AudioSystem audio;
    AudioListenerDesc l;
    l.position = {1.0f, 2.0f, 3.0f};
    l.forward  = {0.0f, 0.0f, -1.0f};
    l.up       = {0.0f, 1.0f,  0.0f};
    audio.set_listener(l);

    AudioListenerDesc got = audio.listener();
    CHECK(got.position.x == doctest::Approx(1.0f));
    CHECK(got.position.y == doctest::Approx(2.0f));
    CHECK(got.position.z == doctest::Approx(3.0f));
}
