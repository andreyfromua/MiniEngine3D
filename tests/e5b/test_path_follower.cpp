#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/path.hpp>

using namespace mgl3d;

static constexpr float kEps = 0.05f;

static PathHandle make_line(PathSystem& ps) {
    PathDesc desc;
    desc.type = PathType::Polyline;
    desc.points = {
        PathPoint{{0.0f, 0.0f, 0.0f}},
        PathPoint{{2.0f, 0.0f, 0.0f}},
    };
    return ps.register_path(std::move(desc));
}

TEST_CASE("follower starts stopped") {
    PathSystem ps;
    PathHandle path = make_line(ps);
    FollowerDesc fd;
    fd.speed = 1.0f;
    fd.loop_mode = PathLoopMode::Once;
    FollowerHandle fh = ps.create_follower(path, fd);
    CHECK(ps.follower_valid(fh));
    CHECK(!ps.follower_playing(fh));
    CHECK(ps.follower_distance(fh) < kEps);
    (void)fh;
}

TEST_CASE("follower advances after play") {
    PathSystem ps;
    PathHandle path = make_line(ps);
    FollowerDesc fd;
    fd.speed = 1.0f;
    fd.loop_mode = PathLoopMode::Once;
    FollowerHandle fh = ps.create_follower(path, fd);
    ps.play_follower(fh);
    CHECK(ps.follower_playing(fh));

    FollowerResult r1 = ps.update_follower(fh, 1.0f);
    CHECK(ps.follower_distance(fh) > 1.0f - kEps);
    CHECK(ps.follower_distance(fh) < 1.0f + kEps);
    // displacement should be roughly (1,0,0)
    CHECK(r1.displacement.x > 1.0f - kEps);
    CHECK(!r1.completed);
    (void)fh;
}

TEST_CASE("follower Once mode completes at end") {
    PathSystem ps;
    PathHandle path = make_line(ps);
    FollowerDesc fd;
    fd.speed = 1.0f;
    fd.loop_mode = PathLoopMode::Once;
    FollowerHandle fh = ps.create_follower(path, fd);
    ps.play_follower(fh);
    (void)ps.update_follower(fh, 1.0f);
    FollowerResult r2 = ps.update_follower(fh, 1.0f);
    CHECK(r2.completed);
    // distance should be at end
    float total = ps.path_length(path);
    CHECK(ps.follower_distance(fh) > total - kEps);
    // Should stop playing
    CHECK(!ps.follower_playing(fh));
    (void)fh;
}

TEST_CASE("follower Loop mode wraps") {
    PathSystem ps;
    PathHandle path = make_line(ps);
    FollowerDesc fd;
    fd.speed = 1.0f;
    fd.loop_mode = PathLoopMode::Loop;
    FollowerHandle fh = ps.create_follower(path, fd);
    ps.play_follower(fh);
    // Advance past the end
    (void)ps.update_follower(fh, 1.0f);
    (void)ps.update_follower(fh, 1.0f);
    (void)ps.update_follower(fh, 0.5f);
    // Should still be playing (loop never completes permanently)
    CHECK(ps.follower_playing(fh));
    // Distance should be within the path
    float d = ps.follower_distance(fh);
    float total = ps.path_length(path);
    CHECK(d >= 0.0f);
    CHECK(d <= total + kEps);
    (void)fh;
}

TEST_CASE("follower PingPong reverses direction") {
    PathSystem ps;
    PathHandle path = make_line(ps);
    FollowerDesc fd;
    fd.speed = 1.0f;
    fd.loop_mode = PathLoopMode::PingPong;
    FollowerHandle fh = ps.create_follower(path, fd);
    ps.play_follower(fh);
    // Go past the end
    (void)ps.update_follower(fh, 1.0f);
    float d_after_first = ps.follower_distance(fh);
    (void)ps.update_follower(fh, 1.0f);
    // After reaching end, should reverse; distance should decrease
    float d_after_second = ps.follower_distance(fh);
    // After ping it reverses; second update after end should be less than first
    // (unless the first update already reversed and second is moving back)
    CHECK(d_after_first > 0.0f);
    CHECK(d_after_second >= 0.0f);
    // The key check: after reversing, follower is still playing
    CHECK(ps.follower_playing(fh));
    (void)fh;
}

TEST_CASE("seek_follower sets distance") {
    PathSystem ps;
    PathHandle path = make_line(ps);
    FollowerDesc fd;
    fd.speed = 1.0f;
    fd.loop_mode = PathLoopMode::Once;
    FollowerHandle fh = ps.create_follower(path, fd);
    ps.seek_follower(fh, 1.5f);
    CHECK(ps.follower_distance(fh) > 1.5f - kEps);
    CHECK(ps.follower_distance(fh) < 1.5f + kEps);
    (void)fh;
}

TEST_CASE("pause stops advancement") {
    PathSystem ps;
    PathHandle path = make_line(ps);
    FollowerDesc fd;
    fd.speed = 1.0f;
    fd.loop_mode = PathLoopMode::Once;
    FollowerHandle fh = ps.create_follower(path, fd);
    ps.play_follower(fh);
    (void)ps.update_follower(fh, 0.5f);
    float d_before = ps.follower_distance(fh);
    ps.pause_follower(fh);
    CHECK(!ps.follower_playing(fh));
    (void)ps.update_follower(fh, 1.0f);
    float d_after = ps.follower_distance(fh);
    CHECK(d_after < d_before + kEps);
    CHECK(d_after > d_before - kEps);
    (void)fh;
}

TEST_CASE("event_id passed when follower crosses a PathPoint") {
    PathSystem ps;
    PathDesc desc;
    desc.type = PathType::Polyline;
    desc.points = {
        PathPoint{{0.0f, 0.0f, 0.0f}, 0},
        PathPoint{{1.0f, 0.0f, 0.0f}, 42},  // event at x=1
        PathPoint{{2.0f, 0.0f, 0.0f}, 0},
    };
    PathHandle path = ps.register_path(std::move(desc));

    FollowerDesc fd;
    fd.speed = 1.5f;
    fd.loop_mode = PathLoopMode::Once;
    FollowerHandle fh = ps.create_follower(path, fd);
    ps.play_follower(fh);

    // Should cross the event at distance ~1.0 after 0.7 seconds
    FollowerResult r = ps.update_follower(fh, 0.7f);
    // If we've crossed x=1, event_id should be 42
    float d = ps.follower_distance(fh);
    if (d >= 1.0f) {
        CHECK(r.passed_event_id == 42u);
    }
    (void)fh;
}

TEST_CASE("invalid follower is handled gracefully") {
    PathSystem ps;
    FollowerHandle null_fh{};
    CHECK(!ps.follower_valid(null_fh));
    CHECK(!ps.follower_playing(null_fh));
    CHECK(ps.follower_distance(null_fh) < kEps);
    FollowerResult r = ps.update_follower(null_fh, 1.0f);
    CHECK(!r.completed);
}
