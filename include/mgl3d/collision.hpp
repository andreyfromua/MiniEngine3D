#pragma once

// ============================================================
// mgl3d/collision.hpp — 2D collision system and 3D query
//                        functions (E5b)
// ============================================================

#include <cstdint>
#include <cstddef>
#include <memory>

#include <mgl3d/export.hpp>
#include <mgl3d/handle.hpp>
#include <mgl3d/math.hpp>

namespace mgl3d {

// ============================================================
// Collider handle
// ============================================================

struct ColliderTag {};
using ColliderHandle = Handle<ColliderTag>;

// ============================================================
// Enums
// ============================================================

enum class ShapeType2D      : std::uint8_t { Segment, Aabb, Circle, Capsule, TriggerBox };
enum class ColliderResponse : std::uint8_t { Solid, Trigger, OneWay };
enum class FilterResponse   : std::uint8_t { Ignore, Overlap, Block };
enum class GroundState      : std::uint8_t { Airborne, Walkable, SteepSlope, Wall, Ceiling, MovingPlatform };
enum class FrustumVisibility : std::uint8_t { Outside, Intersects, Inside };

// ============================================================
// Contact
// ============================================================

struct Contact2D {
    Vec2          point{};
    Vec2          normal{};
    float         depth{0.0f};
    ColliderHandle collider{};
};

// ============================================================
// 2D shape types
// ============================================================

struct SegmentShape2D { Vec2 a, b; };
struct AabbShape2D    { Vec2 min, max; };
struct CircleShape2D  { Vec2 center; float radius{0.5f}; };
struct CapsuleShape2D { Vec2 base; float radius{0.3f}; float height{1.0f}; };
struct TriggerBox2D   { Vec2 min, max; };

struct ShapeDesc2D {
    ShapeType2D type{ShapeType2D::Aabb};
    union {
        SegmentShape2D segment;
        AabbShape2D    aabb;
        CircleShape2D  circle;
        CapsuleShape2D capsule;
        TriggerBox2D   trigger_box;
    };
    constexpr ShapeDesc2D() noexcept : aabb{{-0.5f, -0.5f}, {0.5f, 0.5f}} {}
};

// ============================================================
// Query filter
// ============================================================

struct ColliderCandidate {
    ColliderHandle   handle{};
    std::uint32_t    layer{0};
    std::uint32_t    tag{0};
    std::uint32_t    flags{0};
    ColliderResponse response{ColliderResponse::Solid};
};

struct QueryFilter2D {
    std::uint32_t layer_mask{~0u};
    bool          include_triggers{false};

    using CallbackFn = FilterResponse(*)(const ColliderCandidate&, void* user_data) noexcept;
    CallbackFn callback{nullptr};
    void*      callback_user_data{nullptr};

    static constexpr std::size_t k_max_ignored = 8;
    ColliderHandle ignored[k_max_ignored]{};
    std::uint32_t  ignored_count{0};

    void add_ignored(ColliderHandle h) noexcept {
        if (ignored_count < k_max_ignored) { ignored[ignored_count++] = h; }
    }
};

// ============================================================
// Collider descriptor
// ============================================================

struct ColliderDesc {
    ShapeDesc2D      shape{};
    Vec2             world_position{};
    ColliderResponse response{ColliderResponse::Solid};
    std::uint32_t    layer{1};
    std::uint32_t    mask{~0u};
    bool             enabled{true};
    bool             moving{false};
    Vec2             one_way_normal{};
    float            one_way_tolerance{0.1f};
    std::uint32_t    tag{0};
    std::uint32_t    flags{0};
};

// ============================================================
// Query results
// ============================================================

struct OverlapResult2D {
    static constexpr std::size_t k_max = 16;
    Contact2D     contacts[k_max]{};
    std::uint32_t count{0};
};

struct CastResult2D {
    bool           hit{false};
    float          t{0.0f};
    Vec2           point{};
    Vec2           normal{};
    ColliderHandle collider{};
};

// ============================================================
// CollisionSystem2D
// ============================================================

class MGL3D_API CollisionSystem2D final {
public:
    CollisionSystem2D();
    ~CollisionSystem2D();

    CollisionSystem2D(const CollisionSystem2D&) = delete;
    CollisionSystem2D& operator=(const CollisionSystem2D&) = delete;

    void shutdown() noexcept;

    // -- Collider lifecycle ----------------------------------

    [[nodiscard]] ColliderHandle add_collider(const ColliderDesc& desc);
    void remove_collider(ColliderHandle h) noexcept;
    [[nodiscard]] bool collider_valid(ColliderHandle h) const noexcept;

    // -- Collider state --------------------------------------

    void set_collider_position(ColliderHandle h, Vec2 position) noexcept;
    [[nodiscard]] Vec2 collider_position(ColliderHandle h) const noexcept;
    void set_collider_enabled(ColliderHandle h, bool enabled) noexcept;

    // -- Overlap queries ------------------------------------

    [[nodiscard]] OverlapResult2D overlap_aabb(const AabbShape2D& shape, Vec2 pos,
                                                const QueryFilter2D& f) const noexcept;
    [[nodiscard]] OverlapResult2D overlap_circle(const CircleShape2D& shape, Vec2 pos,
                                                  const QueryFilter2D& f) const noexcept;

    // -- Cast queries ----------------------------------------

    [[nodiscard]] CastResult2D cast_ray(Vec2 origin, Vec2 direction, float max_dist,
                                         const QueryFilter2D& f) const noexcept;
    [[nodiscard]] CastResult2D cast_aabb(const AabbShape2D& shape, Vec2 pos, Vec2 displacement,
                                          const QueryFilter2D& f) const noexcept;

    // -- Trigger events --------------------------------------

    struct TriggerEvent {
        ColliderHandle trigger{};
        ColliderHandle body{};
        enum class Type { Enter, Stay, Exit } type{Type::Enter};
    };

    void update_triggers() noexcept;
    [[nodiscard]] bool next_trigger_event(TriggerEvent& out) noexcept;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

// ============================================================
// KinematicBody2D
// ============================================================

struct KinematicConfig {
    std::uint32_t max_iterations{4};
    float         skin_width{0.02f};
};

struct KinematicResult2D {
    Vec2          achieved_displacement{};
    Vec2          position{};
    std::uint32_t contact_count{0};
    Contact2D     contacts[8]{};
};

class MGL3D_API KinematicBody2D final {
public:
    KinematicBody2D();
    ~KinematicBody2D();

    KinematicBody2D(const KinematicBody2D&) = delete;
    KinematicBody2D& operator=(const KinematicBody2D&) = delete;

    void set_shape(const ShapeDesc2D& shape) noexcept;
    void set_position(Vec2 position) noexcept;
    [[nodiscard]] Vec2 position() const noexcept;
    void set_config(const KinematicConfig& cfg) noexcept;
    [[nodiscard]] KinematicResult2D move(Vec2 displacement, const CollisionSystem2D& world,
                                          const QueryFilter2D& filter) noexcept;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

// ============================================================
// StepSlopeHelper2D
// ============================================================

struct StepSlopeConfig {
    float         max_step_height{0.3f};
    float         min_step_clearance{0.05f};
    float         max_walkable_slope_radians{0.7854f};
    float         skin_width{0.02f};
    float         ground_probe_distance{0.12f};
    float         ground_snap_distance{0.05f};
    std::uint32_t max_iterations{6};
};

struct StepSlopeResult2D {
    Vec2          requested_displacement{};
    Vec2          achieved_displacement{};
    Vec2          position{};
    bool          grounded{false};
    GroundState   ground_state{GroundState::Airborne};
    ColliderHandle support_collider{};
    Vec2          ground_normal{};
    float         accepted_step_height{0.0f};
    bool          ceiling_contact{false};
    std::uint32_t contact_count{0};
    Contact2D     contacts[4]{};
};

class MGL3D_API StepSlopeHelper2D final {
public:
    StepSlopeHelper2D();
    ~StepSlopeHelper2D();

    StepSlopeHelper2D(const StepSlopeHelper2D&) = delete;
    StepSlopeHelper2D& operator=(const StepSlopeHelper2D&) = delete;

    void set_shape(const ShapeDesc2D& shape) noexcept;
    void set_position(Vec2 position) noexcept;
    [[nodiscard]] Vec2 position() const noexcept;
    void set_config(const StepSlopeConfig& cfg) noexcept;
    [[nodiscard]] StepSlopeResult2D move(Vec2 requested_displacement, Vec2 platform_displacement,
                                          const CollisionSystem2D& world,
                                          const QueryFilter2D& filter) noexcept;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

// ============================================================
// 3D query profile (allocation-free)
// ============================================================

struct RayCastResult3D {
    bool  hit{false};
    float t{0.0f};
    Vec3  point{};
    Vec3  normal{};
};

[[nodiscard]] MGL3D_API RayCastResult3D  ray_cast_plane(const Ray& ray, const Plane& plane) noexcept;
[[nodiscard]] MGL3D_API RayCastResult3D  ray_cast_aabb(const Ray& ray, const Aabb& box) noexcept;
[[nodiscard]] MGL3D_API RayCastResult3D  ray_cast_sphere(const Ray& ray, const Sphere& sphere) noexcept;
[[nodiscard]] MGL3D_API bool             sphere_overlap_aabb(const Sphere& sphere, const Aabb& box) noexcept;
[[nodiscard]] MGL3D_API FrustumVisibility frustum_classify_aabb(const Frustum& f, const Aabb& box) noexcept;
[[nodiscard]] MGL3D_API FrustumVisibility frustum_classify_sphere(const Frustum& f, const Sphere& s) noexcept;

}  // namespace mgl3d
