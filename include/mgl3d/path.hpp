#pragma once

// ============================================================
// mgl3d/path.hpp — Path system and follower (E5b)
// ============================================================

#include <cstdint>
#include <memory>
#include <vector>

#include <mgl3d/export.hpp>
#include <mgl3d/handle.hpp>
#include <mgl3d/math.hpp>

namespace mgl3d {

// ============================================================
// Path and follower handles
// ============================================================

struct PathTag {};
using PathHandle = Handle<PathTag>;

struct FollowerTag {};
using FollowerHandle = Handle<FollowerTag>;

// ============================================================
// Enums
// ============================================================

enum class PathType : std::uint8_t { Polyline, CatmullRom, CubicBezier };
enum class PathLoopMode : std::uint8_t { Once, Loop, PingPong };

// ============================================================
// Path descriptor types
// ============================================================

struct PathPoint {
    Vec3          position{};
    std::uint32_t event_id{0};
};

struct PathDesc {
    PathType               type{PathType::Polyline};
    bool                   closed{false};
    std::vector<PathPoint> points;
    std::uint32_t          arc_length_samples{64};
};

// ============================================================
// Path sample — position + frame at a point on the path
// ============================================================

struct PathSample {
    Vec3          position{};
    Vec3          tangent{0.0f, 0.0f, 1.0f};  // normalized
    Vec3          up{0.0f, 1.0f, 0.0f};
    std::uint32_t segment_index{0};
    float         local_param{0.0f};
};

// ============================================================
// Follower descriptor and result
// ============================================================

struct FollowerDesc {
    float        speed{1.0f};
    PathLoopMode loop_mode{PathLoopMode::Once};
    bool         forward{true};
    float        start_distance{0.0f};
    bool         orient_along_tangent{false};
    Vec3         up_vector{0.0f, 1.0f, 0.0f};
};

struct FollowerResult {
    Vec3          displacement{};
    PathSample    sample{};
    bool          completed{false};
    std::uint32_t passed_event_id{0};
};

// ============================================================
// PathSystem
// ============================================================

class MGL3D_API PathSystem final {
public:
    PathSystem();
    ~PathSystem();

    PathSystem(const PathSystem&) = delete;
    PathSystem& operator=(const PathSystem&) = delete;

    void shutdown() noexcept;

    // -- Path lifecycle --------------------------------------

    [[nodiscard]] PathHandle register_path(PathDesc desc);
    void release_path(PathHandle h) noexcept;
    [[nodiscard]] bool path_valid(PathHandle h) const noexcept;
    [[nodiscard]] float path_length(PathHandle h) const noexcept;

    // -- Path sampling ---------------------------------------

    [[nodiscard]] PathSample sample_by_param(PathHandle h, float t) const noexcept;
    [[nodiscard]] PathSample sample_by_distance(PathHandle h, float d) const noexcept;
    [[nodiscard]] float nearest_distance(PathHandle h, Vec3 point) const noexcept;

    // -- Follower lifecycle ----------------------------------

    [[nodiscard]] FollowerHandle create_follower(PathHandle path, const FollowerDesc& desc);
    void destroy_follower(FollowerHandle h) noexcept;
    [[nodiscard]] bool follower_valid(FollowerHandle h) const noexcept;

    // -- Follower control ------------------------------------

    void play_follower(FollowerHandle h) noexcept;
    void pause_follower(FollowerHandle h) noexcept;
    void seek_follower(FollowerHandle h, float distance) noexcept;
    [[nodiscard]] float follower_distance(FollowerHandle h) const noexcept;
    [[nodiscard]] bool follower_playing(FollowerHandle h) const noexcept;

    // -- Follower update -------------------------------------

    [[nodiscard]] FollowerResult update_follower(FollowerHandle h, float dt) noexcept;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace mgl3d
