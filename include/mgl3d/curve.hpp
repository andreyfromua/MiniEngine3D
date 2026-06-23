#pragma once

// ============================================================
// mgl3d/curve.hpp — Public curve and tween system surface (E5a)
//
// Covers §12 (immutable scalar/vector/color curves and bounded
// fixed/presentation tween groups; tween binding to entity
// transform and visibility targets).
// ============================================================

#include <cstdint>
#include <memory>
#include <vector>

#include <mgl3d/export.hpp>
#include <mgl3d/handle.hpp>
#include <mgl3d/math.hpp>
#include <mgl3d/scene.hpp>

namespace mgl3d {

// ============================================================
// Curve handles (immutable after registration)
// ============================================================

struct ScalarCurveTag {};  using ScalarCurveHandle = Handle<ScalarCurveTag>;
struct Vec3CurveTag   {};  using Vec3CurveHandle   = Handle<Vec3CurveTag>;
struct ColorCurveTag  {};  using ColorCurveHandle  = Handle<ColorCurveTag>;

// ============================================================
// Tween handle
// ============================================================

struct TweenTag {};
using TweenHandle = Handle<TweenTag>;

// ============================================================
// Curve interpolation mode
// ============================================================

enum class CurveInterp : std::uint8_t {
    Step,    // hold previous keyframe value until the next key
    Linear,  // linear interpolation between keyframes
    Smooth,  // cubic Hermite using per-keyframe in/out tangents
};

// ============================================================
// Keyframe types (time in seconds)
// ============================================================

struct ScalarKeyframe {
    float time{0.0f};
    float value{0.0f};
    float in_tangent{0.0f};
    float out_tangent{0.0f};
};

struct Vec3Keyframe {
    float time{0.0f};
    Vec3  value{};
    Vec3  in_tangent{};
    Vec3  out_tangent{};
};

struct ColorKeyframe {
    float time{0.0f};
    Color value{Color::black()};
    Color in_tangent{Color::transparent()};
    Color out_tangent{Color::transparent()};
};

// ============================================================
// Curve descriptors (consumed by register_*_curve)
// ============================================================

struct ScalarCurveDesc {
    CurveInterp                  interp{CurveInterp::Linear};
    std::vector<ScalarKeyframe>  keyframes;
};

struct Vec3CurveDesc {
    CurveInterp                interp{CurveInterp::Linear};
    std::vector<Vec3Keyframe>  keyframes;
};

struct ColorCurveDesc {
    CurveInterp                 interp{CurveInterp::Linear};
    std::vector<ColorKeyframe>  keyframes;
};

// ============================================================
// Tween target — what engine-owned property the tween drives
// ============================================================

enum class TweenTarget : std::uint8_t {
    EntityTranslation,  // Vec3 curve → entity local translation
    EntityScale,        // Vec3 curve → entity local scale
    EntityVisibility,   // scalar curve (≥0.5 = visible) → entity visibility flag
    None,               // clock-only tween; no entity output — use with UI bindings
};

// ============================================================
// Tween time domain and loop mode
// ============================================================

enum class TweenTimeDomain : std::uint8_t {
    Fixed,        // driven by update_fixed (fixed-step clock)
    Presentation, // driven by update_presentation (interpolated clock)
};

enum class TweenLoopMode : std::uint8_t {
    Once,     // stop at the end of the curve
    Loop,     // wrap back to the start
    PingPong, // alternate forward / reverse
};

// ============================================================
// Tween descriptor
// ============================================================

struct TweenDesc {
    TweenTarget       target{TweenTarget::EntityTranslation};
    EntityHandle      entity{};
    // Only the curve matching the target is read at runtime.
    ScalarCurveHandle scalar_curve{};
    Vec3CurveHandle   vec3_curve{};
    ColorCurveHandle  color_curve{};  // reserved for future color targets
    TweenTimeDomain   time_domain{TweenTimeDomain::Fixed};
    TweenLoopMode     loop_mode{TweenLoopMode::Once};
    float             speed{1.0f};
};

// ============================================================
// CurveSystem — immutable curve storage and bounded tween groups
// ============================================================

class MGL3D_API CurveSystem final {
public:
    CurveSystem();
    ~CurveSystem();

    CurveSystem(const CurveSystem&) = delete;
    CurveSystem& operator=(const CurveSystem&) = delete;

    void shutdown() noexcept;

    // -- Immutable curve registration -----------------------

    [[nodiscard]] ScalarCurveHandle register_scalar_curve(ScalarCurveDesc desc);
    [[nodiscard]] Vec3CurveHandle   register_vec3_curve(Vec3CurveDesc desc);
    [[nodiscard]] ColorCurveHandle  register_color_curve(ColorCurveDesc desc);

    // -- Curve evaluation -----------------------------------
    // t is clamped to the curve's time range.

    [[nodiscard]] float evaluate_scalar(ScalarCurveHandle h, float t) const noexcept;
    [[nodiscard]] Vec3  evaluate_vec3(Vec3CurveHandle h, float t)     const noexcept;
    [[nodiscard]] Color evaluate_color(ColorCurveHandle h, float t)   const noexcept;

    // Duration = time of the last keyframe (0 if empty or invalid).
    [[nodiscard]] float scalar_curve_duration(ScalarCurveHandle h) const noexcept;
    [[nodiscard]] float vec3_curve_duration(Vec3CurveHandle h)     const noexcept;
    [[nodiscard]] float color_curve_duration(ColorCurveHandle h)   const noexcept;

    // -- Tween lifecycle ------------------------------------

    // Returns a null handle if desc.entity is not alive in scene,
    // or if the referenced curve handle is invalid for the target type.
    [[nodiscard]] TweenHandle create_tween(const TweenDesc& desc,
                                            const SceneSystem& scene);
    void               destroy_tween(TweenHandle h) noexcept;
    [[nodiscard]] bool tween_valid(TweenHandle h)   const noexcept;

    // -- Tween playback control -----------------------------

    void               play_tween(TweenHandle h)             noexcept;
    void               stop_tween(TweenHandle h)             noexcept;
    void               seek_tween(TweenHandle h, float time) noexcept;
    [[nodiscard]] float tween_time(TweenHandle h)            const noexcept;
    [[nodiscard]] bool  tween_playing(TweenHandle h)         const noexcept;

    // -- Frame update ---------------------------------------
    // Advances all tweens in the matching time domain and writes
    // values to their bound scene entities.

    void update_fixed(float dt, SceneSystem& scene)                       noexcept;
    void update_presentation(float dt, float alpha, SceneSystem& scene)   noexcept;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace mgl3d
