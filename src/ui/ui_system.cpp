// ============================================================
// mgl3d/src/ui/ui_system.cpp — UI, diagnostic, and quality impl (E5e)
// ============================================================

#include <mgl3d/ui.hpp>
#include <mgl3d/scene.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

namespace mgl3d {

// ============================================================
// Internal limits (fixed-capacity, no heap growth)
// ============================================================

namespace {

constexpr std::uint32_t k_max_debug_lines    = 1024u;
constexpr std::uint32_t k_max_debug_aabbs   = 256u;
constexpr std::uint32_t k_max_debug_spheres = 64u;
constexpr std::uint32_t k_max_health        = 32u;
constexpr std::uint32_t k_max_residency     = 64u;
constexpr std::uint32_t k_max_tween_bindings  = 64u;
constexpr std::uint32_t k_max_render_bindings = 32u;

} // namespace

// ============================================================
// Internal records
// ============================================================

struct FontRecord {
    UiFontDesc desc{};
    bool       alive{false};
};

struct ElementRecord {
    UiRect           rect{};
    Color            color{Color::white()};
    float            opacity{1.0f};
    int              layer{0};
    bool             visible{true};
    UiOverflow       overflow{UiOverflow::Visible};
    bool             has_clip{false};
    UiRect           clip_rect{};
    UiTextDesc       text{};
    bool             has_text{false};
    UiNineSliceDesc  nine_slice{};
    bool             has_nine_slice{false};
    UiElementHandle  parent{};
    bool             alive{false};
};

enum class TweenBindKind : std::uint8_t { Scalar, Color };

enum class RenderBindKind : std::uint8_t {
    LightIntensity,
    LightColor,
    CameraFov,
    MaterialScalar,
};

struct RenderBinding {
    TweenHandle            tween{};
    ScalarCurveHandle      scalar_curve{};
    ColorCurveHandle       color_curve{};
    MaterialInstanceHandle material{};
    const char*            param_name{nullptr};
    RenderBindKind         kind{RenderBindKind::LightIntensity};
    bool                   alive{false};
};

struct TweenBinding {
    TweenHandle      tween{};
    ScalarCurveHandle scalar_curve{};
    ColorCurveHandle  color_curve{};
    UiElementHandle  element{};
    UiTweenProperty  property{UiTweenProperty::Opacity};
    TweenBindKind    kind{TweenBindKind::Scalar};
    bool             alive{false};
};

// ============================================================
// Impl
// ============================================================

struct UiSystem::Impl {
    float dpi_scale{1.0f};

    HandlePool<UiFontTag>    font_pool;
    std::vector<FontRecord>  fonts;

    HandlePool<UiElementTag>      element_pool;
    std::vector<ElementRecord>    elements;

    // Debug draw — fixed arrays
    std::uint32_t n_lines{0};
    std::uint32_t n_aabbs{0};
    std::uint32_t n_spheres{0};
    std::array<DebugLine,   k_max_debug_lines>   debug_lines{};
    std::array<DebugAabb,   k_max_debug_aabbs>   debug_aabbs{};
    std::array<DebugSphere, k_max_debug_spheres> debug_spheres{};

    // Diagnostic controls — immediate push
    std::uint32_t n_health{0};
    std::uint32_t n_residency{0};
    std::array<SubsystemHealth,  k_max_health>   health{};
    std::array<ResourceResidency,k_max_residency> residency{};

    // Tween-to-UI bindings
    std::uint32_t n_bindings{0};
    std::array<TweenBinding, k_max_tween_bindings> bindings{};

    // Tween-to-render bindings (E5f)
    std::uint32_t n_render_bindings{0};
    std::array<RenderBinding, k_max_render_bindings> render_bindings{};

    // ---- helpers -------------------------------------------

    FontRecord* get_font(UiFontHandle h) noexcept {
        if (!font_pool.is_valid(h)) { return nullptr; }
        return &fonts[h.index];
    }
    const FontRecord* get_font(UiFontHandle h) const noexcept {
        if (!font_pool.is_valid(h)) { return nullptr; }
        return &fonts[h.index];
    }

    ElementRecord* get_element(UiElementHandle h) noexcept {
        if (!element_pool.is_valid(h)) { return nullptr; }
        return &elements[h.index];
    }
    const ElementRecord* get_element(UiElementHandle h) const noexcept {
        if (!element_pool.is_valid(h)) { return nullptr; }
        return &elements[h.index];
    }
};

// ============================================================
// Construction / shutdown
// ============================================================

UiSystem::UiSystem()  : impl_(std::make_unique<Impl>()) {}
UiSystem::~UiSystem() { shutdown(); }

void UiSystem::shutdown() noexcept {
    if (!impl_) { return; }
    impl_->elements.clear(); impl_->element_pool.clear();
    impl_->fonts.clear();    impl_->font_pool.clear();
    impl_->n_lines = 0; impl_->n_aabbs = 0; impl_->n_spheres = 0;
    impl_->n_health = 0; impl_->n_residency = 0;
    impl_->n_bindings = 0;
    impl_->n_render_bindings = 0;
}

// ============================================================
// DPI
// ============================================================

void  UiSystem::set_dpi_scale(float s) noexcept { if (impl_) { impl_->dpi_scale = s > 0.0f ? s : 1.0f; } }
float UiSystem::dpi_scale()            const noexcept { return impl_ ? impl_->dpi_scale : 1.0f; }

// ============================================================
// Font atlas
// ============================================================

UiFontHandle UiSystem::register_font(UiFontDesc desc) {
    UiFontHandle h = impl_->font_pool.acquire();
    if (h.index >= impl_->fonts.size()) { impl_->fonts.resize(h.index + 1); }
    auto& r   = impl_->fonts[h.index];
    r.desc    = desc;
    r.alive   = true;
    return h;
}

void UiSystem::release_font(UiFontHandle h) noexcept {
    auto* r = impl_->get_font(h);
    if (!r) { return; }
    r->alive = false;
    impl_->font_pool.release(h);
}

bool UiSystem::font_valid(UiFontHandle h) const noexcept {
    return impl_->get_font(h) != nullptr;
}

// ============================================================
// Elements
// ============================================================

UiElementHandle UiSystem::create_element(UiElementDesc desc) {
    UiElementHandle h = impl_->element_pool.acquire();
    if (h.index >= impl_->elements.size()) { impl_->elements.resize(h.index + 1); }
    auto& r          = impl_->elements[h.index];
    r                = ElementRecord{};
    r.rect           = desc.rect;
    r.color          = desc.color;
    r.opacity        = desc.opacity;
    r.layer          = desc.layer;
    r.visible        = desc.visible;
    r.overflow       = desc.overflow;
    r.alive          = true;
    return h;
}

void UiSystem::destroy_element(UiElementHandle h) noexcept {
    auto* r = impl_->get_element(h);
    if (!r) { return; }
    r->alive = false;
    impl_->element_pool.release(h);
}

bool UiSystem::element_valid(UiElementHandle h) const noexcept {
    return impl_->get_element(h) != nullptr;
}

void UiSystem::set_element_rect(UiElementHandle h, UiRect r) noexcept {
    auto* e = impl_->get_element(h); if (e) { e->rect = r; }
}
void UiSystem::set_element_color(UiElementHandle h, Color c) noexcept {
    auto* e = impl_->get_element(h); if (e) { e->color = c; }
}
void UiSystem::set_element_opacity(UiElementHandle h, float op) noexcept {
    auto* e = impl_->get_element(h);
    if (e) { e->opacity = op < 0.0f ? 0.0f : (op > 1.0f ? 1.0f : op); }
}
void UiSystem::set_element_visible(UiElementHandle h, bool v) noexcept {
    auto* e = impl_->get_element(h); if (e) { e->visible = v; }
}
void UiSystem::set_element_layer(UiElementHandle h, int l) noexcept {
    auto* e = impl_->get_element(h); if (e) { e->layer = l; }
}
void UiSystem::set_element_clip(UiElementHandle h, UiRect cr) noexcept {
    auto* e = impl_->get_element(h); if (e) { e->has_clip = true; e->clip_rect = cr; }
}
void UiSystem::clear_element_clip(UiElementHandle h) noexcept {
    auto* e = impl_->get_element(h); if (e) { e->has_clip = false; }
}
void UiSystem::set_element_text(UiElementHandle h, UiTextDesc t) noexcept {
    auto* e = impl_->get_element(h); if (e) { e->text = t; e->has_text = true; }
}
void UiSystem::set_element_nine_slice(UiElementHandle h, UiNineSliceDesc d) noexcept {
    auto* e = impl_->get_element(h); if (e) { e->nine_slice = d; e->has_nine_slice = true; }
}
void UiSystem::set_element_parent(UiElementHandle h, UiElementHandle p) noexcept {
    auto* e = impl_->get_element(h); if (e) { e->parent = p; }
}

UiRect UiSystem::element_rect(UiElementHandle h) const noexcept {
    const auto* e = impl_->get_element(h); return e ? e->rect : UiRect{};
}
Color UiSystem::element_color(UiElementHandle h) const noexcept {
    const auto* e = impl_->get_element(h); return e ? e->color : Color::black();
}
float UiSystem::element_opacity(UiElementHandle h) const noexcept {
    const auto* e = impl_->get_element(h); return e ? e->opacity : 0.0f;
}
bool UiSystem::element_visible(UiElementHandle h) const noexcept {
    const auto* e = impl_->get_element(h); return e && e->visible;
}
int UiSystem::element_layer(UiElementHandle h) const noexcept {
    const auto* e = impl_->get_element(h); return e ? e->layer : 0;
}

std::uint32_t UiSystem::visible_element_count() const noexcept {
    std::uint32_t n = 0;
    for (const auto& e : impl_->elements) { if (e.alive && e.visible) { ++n; } }
    return n;
}

// ============================================================
// Debug drawing
// ============================================================

void UiSystem::debug_draw_line(Vec3 a, Vec3 b, Color c) noexcept {
    if (impl_->n_lines < k_max_debug_lines) {
        impl_->debug_lines[impl_->n_lines++] = DebugLine{a, b, c};
    }
}

void UiSystem::debug_draw_aabb(Vec3 mn, Vec3 mx, Color c) noexcept {
    if (impl_->n_aabbs < k_max_debug_aabbs) {
        impl_->debug_aabbs[impl_->n_aabbs++] = DebugAabb{mn, mx, c};
    }
}

void UiSystem::debug_draw_sphere(Vec3 center, float radius, Color c) noexcept {
    if (impl_->n_spheres < k_max_debug_spheres) {
        impl_->debug_spheres[impl_->n_spheres++] = DebugSphere{center, radius, c};
    }
}

void UiSystem::clear_debug_draw() noexcept {
    impl_->n_lines = 0; impl_->n_aabbs = 0; impl_->n_spheres = 0;
}

std::uint32_t      UiSystem::debug_line_count()   const noexcept { return impl_->n_lines; }
const DebugLine*   UiSystem::debug_lines()         const noexcept { return impl_->debug_lines.data(); }
std::uint32_t      UiSystem::debug_aabb_count()   const noexcept { return impl_->n_aabbs; }
const DebugAabb*   UiSystem::debug_aabbs()         const noexcept { return impl_->debug_aabbs.data(); }
std::uint32_t      UiSystem::debug_sphere_count() const noexcept { return impl_->n_spheres; }
const DebugSphere* UiSystem::debug_spheres()       const noexcept { return impl_->debug_spheres.data(); }

// ============================================================
// Diagnostic controls
// ============================================================

void UiSystem::push_subsystem_health(SubsystemHealth entry) noexcept {
    if (impl_->n_health < k_max_health) {
        impl_->health[impl_->n_health++] = entry;
    }
}

void UiSystem::push_resource_residency(ResourceResidency entry) noexcept {
    if (impl_->n_residency < k_max_residency) {
        impl_->residency[impl_->n_residency++] = entry;
    }
}

void UiSystem::clear_diagnostics() noexcept {
    impl_->n_health = 0; impl_->n_residency = 0;
}

std::uint32_t UiSystem::subsystem_count() const noexcept { return impl_->n_health; }

SubsystemHealth UiSystem::subsystem_health(std::uint32_t i) const noexcept {
    return (i < impl_->n_health) ? impl_->health[i] : SubsystemHealth{};
}

std::uint32_t UiSystem::residency_count() const noexcept { return impl_->n_residency; }

ResourceResidency UiSystem::residency_entry(std::uint32_t i) const noexcept {
    return (i < impl_->n_residency) ? impl_->residency[i] : ResourceResidency{};
}

void UiSystem::populate_audio_health(const AudioSystem& audio) noexcept {
    AudioDiagnostics d = audio.diagnostics();
    const bool ok = (d.device_state == AudioDeviceState::Running ||
                     d.device_state == AudioDeviceState::GestureLocked);
    push_subsystem_health(SubsystemHealth{"audio", ok, nullptr});
    push_resource_residency(ResourceResidency{"audio_voices",
        d.active_voices,
        static_cast<std::uint64_t>(d.active_voices) * sizeof(float) * 512u});
}

void UiSystem::populate_particle_health(const ParticleSystem& particles) noexcept {
    ParticleDiagnostics d = particles.diagnostics();
    push_subsystem_health(SubsystemHealth{"particles", true, nullptr});
    push_resource_residency(ResourceResidency{"particles",
        d.live_particles,
        static_cast<std::uint64_t>(d.live_particles) * 48u});
}

void UiSystem::populate_scene_health(const SceneSystem& scene) noexcept {
    const std::uint32_t n = scene.entity_count();
    push_subsystem_health(SubsystemHealth{"scene", true, nullptr});
    push_resource_residency(ResourceResidency{"entities",
        n,
        static_cast<std::uint64_t>(n) * 128u});
}

// ============================================================
// Joint palette capacity
// ============================================================

bool UiSystem::validate_joint_palette(std::uint32_t required,
                                       std::uint32_t hardware_max) noexcept {
    return required <= hardware_max;
}

std::uint32_t UiSystem::joint_palette_usage_percent(std::uint32_t required,
                                                     std::uint32_t hardware_max) noexcept {
    if (hardware_max == 0u) { return 100u; }
    const std::uint32_t pct = static_cast<std::uint32_t>(
        (static_cast<std::uint64_t>(required) * 100u) / hardware_max);
    return pct > 100u ? 100u : pct;
}

// ============================================================
// Transactional quality changes
// ============================================================

QualityTransitionResult UiSystem::apply_quality(
    const QualityCoordinationDesc& desc,
    RenderSystem&   renderer,
    ParticleSystem& particles,
    AudioSystem&    audio) noexcept
{
    // Step 1: apply to renderer (the only fallible step).
    (void)renderer.request_quality(desc.preset);
    if (desc.render_scale != 1.0f) {
        (void)renderer.request_render_scale(desc.render_scale);
    }
    (void)renderer.request_reduced_atmosphere(desc.reduced_atmosphere);
    renderer.commit_quality();

    if (renderer.quality_state() == QualityState::Failed) {
        // Renderer rejected the change — particles and audio are untouched (atomic guarantee).
        const auto& reason = renderer.quality_failure_reason();
        // Store a static message; caller can query renderer for details.
        static const char* k_failed = "render quality transition failed";
        (void)reason;
        return QualityTransitionResult{false, k_failed};
    }

    // Step 2: propagate to always-succeeding subsystems.
    particles.apply_quality(desc.particle_quality);
    audio.set_voice_limit(desc.audio_voice_limit);

    return QualityTransitionResult{true, nullptr};
}

// ============================================================
// Tween-to-UI bindings
// ============================================================

void UiSystem::bind_tween_scalar(TweenHandle tween, ScalarCurveHandle curve,
                                  UiElementHandle element,
                                  UiTweenProperty property) noexcept {
    if (impl_->n_bindings >= k_max_tween_bindings) { return; }
    auto& b     = impl_->bindings[impl_->n_bindings++];
    b.tween     = tween;
    b.scalar_curve = curve;
    b.element   = element;
    b.property  = property;
    b.kind      = TweenBindKind::Scalar;
    b.alive     = true;
}

void UiSystem::bind_tween_color(TweenHandle tween, ColorCurveHandle curve,
                                 UiElementHandle element) noexcept {
    if (impl_->n_bindings >= k_max_tween_bindings) { return; }
    auto& b     = impl_->bindings[impl_->n_bindings++];
    b.tween     = tween;
    b.color_curve = curve;
    b.element   = element;
    b.property  = UiTweenProperty::FullColor;
    b.kind      = TweenBindKind::Color;
    b.alive     = true;
}

void UiSystem::unbind_tween(TweenHandle tween) noexcept {
    for (std::uint32_t i = 0; i < impl_->n_bindings; ++i) {
        auto& b = impl_->bindings[i];
        if (b.alive && b.tween.index == tween.index &&
            b.tween.generation == tween.generation) {
            b.alive = false;
        }
    }
}

void UiSystem::update_tween_bindings(const CurveSystem& curves) noexcept {
    for (std::uint32_t i = 0; i < impl_->n_bindings; ++i) {
        const auto& b = impl_->bindings[i];
        if (!b.alive) { continue; }
        auto* e = impl_->get_element(b.element);
        if (!e) { continue; }

        const float t = curves.tween_time(b.tween);

        if (b.kind == TweenBindKind::Scalar) {
            const float v = curves.evaluate_scalar(b.scalar_curve, t);
            switch (b.property) {
                case UiTweenProperty::Opacity: {
                    float clamped = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
                    e->opacity = clamped;
                    break;
                }
                case UiTweenProperty::PosX:   e->rect.x      = v; break;
                case UiTweenProperty::PosY:   e->rect.y      = v; break;
                case UiTweenProperty::Width:  e->rect.width  = v; break;
                case UiTweenProperty::Height: e->rect.height = v; break;
                case UiTweenProperty::FullColor: break;
            }
        } else {
            const Color c = curves.evaluate_color(b.color_curve, t);
            e->color = c;
        }
    }
}

// ============================================================
// Tween-to-render bindings (E5f)
// ============================================================

void UiSystem::bind_tween_to_light_intensity(TweenHandle tween,
                                              ScalarCurveHandle curve) noexcept {
    if (impl_->n_render_bindings >= k_max_render_bindings) { return; }
    auto& b        = impl_->render_bindings[impl_->n_render_bindings++];
    b.tween        = tween;
    b.scalar_curve = curve;
    b.kind         = RenderBindKind::LightIntensity;
    b.alive        = true;
}

void UiSystem::bind_tween_to_light_color(TweenHandle tween,
                                          ColorCurveHandle curve) noexcept {
    if (impl_->n_render_bindings >= k_max_render_bindings) { return; }
    auto& b        = impl_->render_bindings[impl_->n_render_bindings++];
    b.tween        = tween;
    b.color_curve  = curve;
    b.kind         = RenderBindKind::LightColor;
    b.alive        = true;
}

void UiSystem::bind_tween_to_active_camera_fov(TweenHandle tween,
                                                ScalarCurveHandle curve) noexcept {
    if (impl_->n_render_bindings >= k_max_render_bindings) { return; }
    auto& b        = impl_->render_bindings[impl_->n_render_bindings++];
    b.tween        = tween;
    b.scalar_curve = curve;
    b.kind         = RenderBindKind::CameraFov;
    b.alive        = true;
}

void UiSystem::bind_tween_to_material_param(TweenHandle tween,
                                             ScalarCurveHandle curve,
                                             MaterialInstanceHandle material,
                                             const char* param_name) noexcept {
    if (impl_->n_render_bindings >= k_max_render_bindings) { return; }
    if (param_name == nullptr) { return; }
    auto& b        = impl_->render_bindings[impl_->n_render_bindings++];
    b.tween        = tween;
    b.scalar_curve = curve;
    b.material     = material;
    b.param_name   = param_name;
    b.kind         = RenderBindKind::MaterialScalar;
    b.alive        = true;
}

void UiSystem::unbind_render_tween(TweenHandle tween) noexcept {
    for (std::uint32_t i = 0; i < impl_->n_render_bindings; ++i) {
        auto& b = impl_->render_bindings[i];
        if (b.alive && b.tween.index == tween.index &&
            b.tween.generation == tween.generation) {
            b.alive = false;
        }
    }
}

void UiSystem::update_render_bindings(const CurveSystem& curves,
                                       RenderSystem& renderer) noexcept {
    for (std::uint32_t i = 0; i < impl_->n_render_bindings; ++i) {
        const auto& b = impl_->render_bindings[i];
        if (!b.alive) { continue; }

        const float t = curves.tween_time(b.tween);

        switch (b.kind) {
            case RenderBindKind::LightIntensity: {
                DirectionalLight light = renderer.directional_light();
                light.intensity = curves.evaluate_scalar(b.scalar_curve, t);
                renderer.set_directional_light(light);
                break;
            }
            case RenderBindKind::LightColor: {
                DirectionalLight light = renderer.directional_light();
                light.color = curves.evaluate_color(b.color_curve, t);
                renderer.set_directional_light(light);
                break;
            }
            case RenderBindKind::CameraFov: {
                const float fov = curves.evaluate_scalar(b.scalar_curve, t);
                renderer.set_active_camera_fov(fov);
                break;
            }
            case RenderBindKind::MaterialScalar: {
                if (b.param_name == nullptr) { break; }
                const float v = curves.evaluate_scalar(b.scalar_curve, t);
                (void)renderer.set_instance_parameter(
                    b.material, b.param_name, ShaderParamValue::make_scalar(v));
                break;
            }
        }
    }
}

} // namespace mgl3d
