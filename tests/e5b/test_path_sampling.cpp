#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/path.hpp>

using namespace mgl3d;

static constexpr float kEps = 0.05f;

TEST_CASE("path_length for polyline") {
    PathSystem ps;
    PathDesc desc;
    desc.type = PathType::Polyline;
    desc.points = {
        PathPoint{{0.0f, 0.0f, 0.0f}},
        PathPoint{{1.0f, 0.0f, 0.0f}},
        PathPoint{{2.0f, 0.0f, 0.0f}},
    };
    PathHandle h = ps.register_path(std::move(desc));
    CHECK(ps.path_valid(h));
    CHECK(ps.path_length(h) > 1.9f);
    CHECK(ps.path_length(h) < 2.1f);
    (void)h;
}

TEST_CASE("sample_by_param polyline endpoints") {
    PathSystem ps;
    PathDesc desc;
    desc.type = PathType::Polyline;
    desc.points = {
        PathPoint{{0.0f, 0.0f, 0.0f}},
        PathPoint{{1.0f, 0.0f, 0.0f}},
        PathPoint{{2.0f, 0.0f, 0.0f}},
    };
    PathHandle h = ps.register_path(std::move(desc));

    PathSample s0 = ps.sample_by_param(h, 0.0f);
    CHECK(s0.position.x < kEps);
    CHECK(s0.position.y < kEps);
    CHECK(s0.position.z < kEps);

    PathSample s1 = ps.sample_by_param(h, 1.0f);
    CHECK(s1.position.x > 2.0f - kEps);

    PathSample smid = ps.sample_by_param(h, 0.5f);
    CHECK(smid.position.x > 1.0f - kEps);
    CHECK(smid.position.x < 1.0f + kEps);
    (void)h;
}

TEST_CASE("sample_by_distance polyline") {
    PathSystem ps;
    PathDesc desc;
    desc.type = PathType::Polyline;
    desc.points = {
        PathPoint{{0.0f, 0.0f, 0.0f}},
        PathPoint{{1.0f, 0.0f, 0.0f}},
        PathPoint{{2.0f, 0.0f, 0.0f}},
    };
    PathHandle h = ps.register_path(std::move(desc));

    PathSample s = ps.sample_by_distance(h, 1.0f);
    CHECK(s.position.x > 1.0f - kEps);
    CHECK(s.position.x < 1.0f + kEps);
    (void)h;
}

TEST_CASE("tangent at midpoint of polyline is (1,0,0)") {
    PathSystem ps;
    PathDesc desc;
    desc.type = PathType::Polyline;
    desc.points = {
        PathPoint{{0.0f, 0.0f, 0.0f}},
        PathPoint{{1.0f, 0.0f, 0.0f}},
        PathPoint{{2.0f, 0.0f, 0.0f}},
    };
    PathHandle h = ps.register_path(std::move(desc));

    PathSample s = ps.sample_by_distance(h, 1.0f);
    CHECK(s.tangent.x > 1.0f - kEps);
    CHECK(s.tangent.y < kEps);
    CHECK(s.tangent.z < kEps);
    (void)h;
}

TEST_CASE("nearest_distance") {
    PathSystem ps;
    PathDesc desc;
    desc.type = PathType::Polyline;
    desc.points = {
        PathPoint{{0.0f, 0.0f, 0.0f}},
        PathPoint{{1.0f, 0.0f, 0.0f}},
        PathPoint{{2.0f, 0.0f, 0.0f}},
    };
    PathHandle h = ps.register_path(std::move(desc));

    float nd = ps.nearest_distance(h, {1.0f, 0.0f, 0.0f});
    CHECK(nd > 1.0f - kEps);
    CHECK(nd < 1.0f + kEps);
    (void)h;
}

TEST_CASE("catmullrom path passes through endpoints") {
    PathSystem ps;
    PathDesc desc;
    desc.type = PathType::CatmullRom;
    desc.points = {
        PathPoint{{0.0f, 0.0f, 0.0f}},
        PathPoint{{1.0f, 0.0f, 0.0f}},
        PathPoint{{2.0f, 0.0f, 0.0f}},
    };
    PathHandle h = ps.register_path(std::move(desc));

    CHECK(ps.path_valid(h));
    PathSample s0 = ps.sample_by_param(h, 0.0f);
    CHECK(s0.position.x < kEps);
    PathSample s1 = ps.sample_by_param(h, 1.0f);
    CHECK(s1.position.x > 2.0f - kEps);
    (void)h;
}

TEST_CASE("path with 2 points is valid") {
    PathSystem ps;
    PathDesc desc;
    desc.type = PathType::Polyline;
    desc.points = {
        PathPoint{{0.0f, 0.0f, 0.0f}},
        PathPoint{{5.0f, 0.0f, 0.0f}},
    };
    PathHandle h = ps.register_path(std::move(desc));
    CHECK(ps.path_valid(h));
    CHECK(ps.path_length(h) > 4.9f);
    (void)h;
}

TEST_CASE("null handle returns false and 0 length") {
    PathSystem ps;
    PathHandle null_h{};
    CHECK(!ps.path_valid(null_h));
    CHECK(ps.path_length(null_h) < 1e-6f);
}
