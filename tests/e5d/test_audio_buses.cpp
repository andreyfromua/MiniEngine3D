#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/audio.hpp>

using namespace mgl3d;

TEST_CASE("create_bus returns valid handle") {
    AudioSystem audio;
    AudioBusHandle h = audio.create_bus();
    CHECK(h.is_valid());
    CHECK(audio.bus_valid(h));
}

TEST_CASE("bus_valid false for null handle") {
    AudioSystem audio;
    CHECK_FALSE(audio.bus_valid(AudioBusHandle{}));
}

TEST_CASE("bus_valid false after destroy") {
    AudioSystem audio;
    AudioBusHandle h = audio.create_bus();
    audio.destroy_bus(h);
    CHECK_FALSE(audio.bus_valid(h));
}

TEST_CASE("default bus gain is 1.0") {
    AudioSystem audio;
    AudioBusHandle h = audio.create_bus();
    CHECK(audio.bus_gain(h) == doctest::Approx(1.0f));
}

TEST_CASE("set_bus_gain updates gain") {
    AudioSystem audio;
    AudioBusHandle h = audio.create_bus();
    audio.set_bus_gain(h, 0.5f);
    CHECK(audio.bus_gain(h) == doctest::Approx(0.5f));
}

TEST_CASE("default bus is not muted") {
    AudioSystem audio;
    AudioBusHandle h = audio.create_bus();
    CHECK_FALSE(audio.bus_muted(h));
}

TEST_CASE("set_bus_muted true makes bus muted") {
    AudioSystem audio;
    AudioBusHandle h = audio.create_bus();
    audio.set_bus_muted(h, true);
    CHECK(audio.bus_muted(h));
}

TEST_CASE("set_bus_muted false unmutes") {
    AudioSystem audio;
    AudioBusHandle h = audio.create_bus();
    audio.set_bus_muted(h, true);
    audio.set_bus_muted(h, false);
    CHECK_FALSE(audio.bus_muted(h));
}

TEST_CASE("create_bus with desc sets initial gain and mute") {
    AudioSystem audio;
    AudioBusDesc d;
    d.gain  = 0.75f;
    d.muted = true;
    AudioBusHandle h = audio.create_bus(d);
    CHECK(audio.bus_gain(h) == doctest::Approx(0.75f));
    CHECK(audio.bus_muted(h));
}

TEST_CASE("two buses have different handles") {
    AudioSystem audio;
    AudioBusHandle h1 = audio.create_bus();
    AudioBusHandle h2 = audio.create_bus();
    CHECK(h1.index != h2.index);
}

TEST_CASE("bus_gain returns 0 for null handle") {
    AudioSystem audio;
    CHECK(audio.bus_gain(AudioBusHandle{}) == doctest::Approx(0.0f));
}

TEST_CASE("bus_muted returns false for null handle") {
    AudioSystem audio;
    CHECK_FALSE(audio.bus_muted(AudioBusHandle{}));
}
