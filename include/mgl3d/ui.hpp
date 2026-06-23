#pragma once

// ============================================================
// mgl3d/ui.hpp — Public UI, diagnostic, and quality surface (E5e)
//
// Retained UI elements (quads, nine-slice, font-atlas text,
// clipping, DPI layout), debug draw commands, immediate
// diagnostic controls, joint palette validation, transactional
// quality coordination, and tween-to-UI bindings.
// ============================================================

#include <cstdint>
#include <memory>

#include <mgl3d/export.hpp>
#include <mgl3d/handle.hpp>
#include <mgl3d/math.hpp>
#include <mgl3d/audio.hpp>
#include <mgl3d/particle.hpp>
#include <mgl3d/render.hpp>
#include <mgl3d/curve.hpp>

namespace mgl3d {

class SceneSystem;

// ============================================================
// Handles
// ============================================================

struct UiElementTag  {};  using UiElementHandle  = Handle<UiElementTag>;
struct UiFontTag     {};  using UiFontHandle     = Handle<UiFontTag>;

// ============================================================
// Layout — logical-pixel rect (DPI-scaled internally)
// ============================================================

struct UiRect { float x{0.0f}, y{0.0f}, width{0.0f}, height{0.0f}; };

// ============================================================
// Element configuration
// ============================================================

enum class UiOverflow   : std::uint8_t { Visible, Hidden };
enum class UiTextAlign  : std::uint8_t { Left, Center, Right };

struct UiElementDesc {
    UiRect     rect{};
    Color      color{Color::white()};
    float      opacity{1.0f};
    int        layer{0};
    bool       visible{true};
    UiOverflow overflow{UiOverflow::Visible};
};

struct UiTextDesc {
    const char*   text{nullptr};
    UiFontHandle  font{};
    UiTextAlign   align{UiTextAlign::Left};
    Color         color{Color::white()};
    float         size{1.0f};
};

struct UiNineSliceDesc {
    float border_left{4.0f};
    float border_top{4.0f};
    float border_right{4.0f};
    float border_bottom{4.0f};
};

// ============================================================
// Font atlas — monospaced glyph grid
// ============================================================

struct UiFontDesc {
    const void* image_data{nullptr};   // RGBA8 pixels (width × height × 4 bytes)
    std::uint32_t image_width{0};
    std::uint32_t image_height{0};
    std::uint32_t first_codepoint{32}; // typically ' '
    std::uint32_t glyph_count{96};
    float glyph_width{8.0f};           // pixels per glyph
    float glyph_height{16.0f};
    std::uint8_t glyphs_per_row{16};
};

// ============================================================
// Debug draw commands (CPU-side; cleared each frame)
// ============================================================

struct DebugLine   { Vec3 a{}, b{};           Color color{Color::white()}; };
struct DebugAabb   { Vec3 min_pt{}, max_pt{}; Color color{Color::white()}; };
struct DebugSphere { Vec3 center{};  float radius{0.0f}; Color color{Color::white()}; };

// ============================================================
// Diagnostic controls (immediate — push per frame)
// ============================================================

struct SubsystemHealth {
    const char* name{nullptr};
    bool        healthy{true};
    const char* detail{nullptr};
};

struct ResourceResidency {
    const char*   category{nullptr};
    std::uint32_t count{0};
    std::uint64_t bytes{0};
};

// ============================================================
// Quality coordination
// ============================================================

struct QualityCoordinationDesc {
    QualityPreset          preset{QualityPreset::Standard};
    float                  render_scale{1.0f};
    bool                   reduced_atmosphere{false};
    std::uint32_t          audio_voice_limit{32};
    ParticleQualitySettings particle_quality{};
};

struct QualityTransitionResult {
    bool        succeeded{true};
    const char* failure_reason{nullptr};
};

// ============================================================
// Tween-to-UI binding — which element property a scalar/color
// curve drives when polled via update_tween_bindings()
// ============================================================

enum class UiTweenProperty : std::uint8_t {
    Opacity,  // ScalarCurve → element opacity
    PosX,     // ScalarCurve → element rect.x
    PosY,     // ScalarCurve → element rect.y
    Width,    // ScalarCurve → element rect.width
    Height,   // ScalarCurve → element rect.height
    FullColor // ColorCurve  → element color (all channels via bind_tween_color)
};

// ============================================================
// UiSystem
// ============================================================

class MGL3D_API UiSystem final {
public:
    UiSystem();
    ~UiSystem();

    UiSystem(const UiSystem&)            = delete;
    UiSystem& operator=(const UiSystem&) = delete;

    void shutdown() noexcept;

    // ---- DPI ------------------------------------------------

    void  set_dpi_scale(float scale) noexcept;
    [[nodiscard]] float dpi_scale() const noexcept;

    // ---- Font atlas -----------------------------------------

    [[nodiscard]] UiFontHandle register_font(UiFontDesc desc);
    void                       release_font(UiFontHandle h) noexcept;
    [[nodiscard]] bool         font_valid(UiFontHandle h) const noexcept;

    // ---- Elements -------------------------------------------

    [[nodiscard]] UiElementHandle create_element(UiElementDesc desc = {});
    void                          destroy_element(UiElementHandle h) noexcept;
    [[nodiscard]] bool            element_valid(UiElementHandle h) const noexcept;

    void set_element_rect(UiElementHandle h, UiRect rect) noexcept;
    void set_element_color(UiElementHandle h, Color color) noexcept;
    void set_element_opacity(UiElementHandle h, float opacity) noexcept;
    void set_element_visible(UiElementHandle h, bool visible) noexcept;
    void set_element_layer(UiElementHandle h, int layer) noexcept;
    void set_element_clip(UiElementHandle h, UiRect clip_rect) noexcept;
    void clear_element_clip(UiElementHandle h) noexcept;
    void set_element_text(UiElementHandle h, UiTextDesc text) noexcept;
    void set_element_nine_slice(UiElementHandle h, UiNineSliceDesc desc) noexcept;
    void set_element_parent(UiElementHandle h, UiElementHandle parent) noexcept;

    [[nodiscard]] UiRect  element_rect(UiElementHandle h)    const noexcept;
    [[nodiscard]] Color   element_color(UiElementHandle h)   const noexcept;
    [[nodiscard]] float   element_opacity(UiElementHandle h) const noexcept;
    [[nodiscard]] bool    element_visible(UiElementHandle h) const noexcept;
    [[nodiscard]] int     element_layer(UiElementHandle h)   const noexcept;

    // Count of elements flagged visible, for renderer consumption.
    [[nodiscard]] std::uint32_t visible_element_count() const noexcept;

    // ---- Debug drawing (cleared each frame via clear_debug_draw) --

    void debug_draw_line(Vec3 a, Vec3 b, Color color = Color::white()) noexcept;
    void debug_draw_aabb(Vec3 min_pt, Vec3 max_pt, Color color = Color::white()) noexcept;
    void debug_draw_sphere(Vec3 center, float radius, Color color = Color::white()) noexcept;
    void clear_debug_draw() noexcept;

    [[nodiscard]] std::uint32_t      debug_line_count()   const noexcept;
    [[nodiscard]] const DebugLine*   debug_lines()        const noexcept;
    [[nodiscard]] std::uint32_t      debug_aabb_count()   const noexcept;
    [[nodiscard]] const DebugAabb*   debug_aabbs()        const noexcept;
    [[nodiscard]] std::uint32_t      debug_sphere_count() const noexcept;
    [[nodiscard]] const DebugSphere* debug_spheres()      const noexcept;

    // ---- Diagnostic controls (immediate — call push* each frame) --

    void push_subsystem_health(SubsystemHealth entry) noexcept;
    void push_resource_residency(ResourceResidency entry) noexcept;
    void clear_diagnostics() noexcept;

    [[nodiscard]] std::uint32_t    subsystem_count()              const noexcept;
    [[nodiscard]] SubsystemHealth  subsystem_health(std::uint32_t index) const noexcept;
    [[nodiscard]] std::uint32_t    residency_count()              const noexcept;
    [[nodiscard]] ResourceResidency residency_entry(std::uint32_t index) const noexcept;

    // Convenience: snapshot live subsystem state into health entries.
    void populate_audio_health(const AudioSystem& audio) noexcept;
    void populate_particle_health(const ParticleSystem& particles) noexcept;
    void populate_scene_health(const SceneSystem& scene) noexcept;

    // ---- Joint palette capacity *(carried from E4)* -----------

    // True when required_joints <= hardware_max.
    [[nodiscard]] static bool validate_joint_palette(std::uint32_t required_joints,
                                                      std::uint32_t hardware_max) noexcept;

    // 0–100 usage percentage; capped to 100 if required > hardware_max.
    [[nodiscard]] static std::uint32_t joint_palette_usage_percent(
        std::uint32_t required_joints, std::uint32_t hardware_max) noexcept;

    // ---- Transactional quality changes ----------------------
    // Applies preset to renderer first; only updates particles and audio on success.
    // On render failure the particles and audio are NOT changed (atomic guarantee).
    [[nodiscard]] QualityTransitionResult apply_quality(
        const QualityCoordinationDesc& desc,
        RenderSystem&    renderer,
        ParticleSystem&  particles,
        AudioSystem&     audio) noexcept;

    // ---- Tween-to-UI bindings *(carried from E5a)* -----------
    // Bind a scalar curve (evaluated at tween's current time) to an element property.
    void bind_tween_scalar(TweenHandle tween, ScalarCurveHandle curve,
                            UiElementHandle element, UiTweenProperty property) noexcept;
    // Bind a color curve to the element's full color.
    void bind_tween_color(TweenHandle tween, ColorCurveHandle curve,
                           UiElementHandle element) noexcept;
    // Remove all UI bindings for a given tween (call before destroy_tween).
    void unbind_tween(TweenHandle tween) noexcept;
    // Poll tween times from CurveSystem and write results to bound elements.
    void update_tween_bindings(const CurveSystem& curves) noexcept;

    // ---- Tween-to-render bindings (E5f) ----------------------
    // Drive scene lighting, camera, or material parameters via animated curves.
    // update_render_bindings() evaluates the curves at each tween's current
    // time and writes the results to the supplied RenderSystem.  Call once per
    // frame after CurveSystem::update_fixed().
    void bind_tween_to_light_intensity(TweenHandle tween,
                                        ScalarCurveHandle curve) noexcept;
    void bind_tween_to_light_color(TweenHandle tween,
                                    ColorCurveHandle curve) noexcept;
    void bind_tween_to_active_camera_fov(TweenHandle tween,
                                          ScalarCurveHandle curve) noexcept;
    void bind_tween_to_material_param(TweenHandle tween,
                                       ScalarCurveHandle curve,
                                       MaterialInstanceHandle material,
                                       const char* param_name) noexcept;
    // Remove all render bindings for a given tween.
    void unbind_render_tween(TweenHandle tween) noexcept;
    // Evaluate all render bindings and write to renderer.
    void update_render_bindings(const CurveSystem& curves,
                                 RenderSystem& renderer) noexcept;

    struct Impl;
private:
    std::unique_ptr<Impl> impl_;
};

} // namespace mgl3d
