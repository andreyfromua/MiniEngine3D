// ============================================================
// curve_system.cpp — E5a immutable curves and tween groups
// ============================================================

#include <mgl3d/curve.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <vector>

namespace mgl3d {

// ============================================================
// Internal helpers
// ============================================================

namespace {

// Find the keyframe interval containing time t.
// Returns the index of the left key (the right key is i+1).
// Returns 0 if t is before all keys, keys.size()-2 if after.
template <typename Key>
std::size_t find_interval(const std::vector<Key>& keys, float t) noexcept {
    const std::size_t n = keys.size();
    if (n == 0) { return 0; }
    if (n == 1) { return 0; }
    if (t <= keys[0].time) { return 0; }
    if (t >= keys[n - 1].time) { return n - 2; }
    // Binary search for the last key with time <= t.
    std::size_t lo = 0, hi = n - 2;
    while (lo < hi) {
        std::size_t mid = (lo + hi + 1) / 2;
        if (keys[mid].time <= t) { lo = mid; }
        else { hi = mid - 1; }
    }
    return lo;
}

// Cubic Hermite basis interpolation.
float hermite(float p0, float m0, float p1, float m1, float t) noexcept {
    const float t2 = t * t;
    const float t3 = t2 * t;
    return (2.0f * t3 - 3.0f * t2 + 1.0f) * p0
         + (t3 - 2.0f * t2 + t) * m0
         + (-2.0f * t3 + 3.0f * t2) * p1
         + (t3 - t2) * m1;
}

// Evaluate a scalar curve at time t.
float eval_scalar(const std::vector<ScalarKeyframe>& keys, CurveInterp interp, float t) noexcept {
    if (keys.empty()) { return 0.0f; }
    if (keys.size() == 1) { return keys[0].value; }

    const std::size_t i = find_interval(keys, t);
    const auto& k0 = keys[i];
    const auto& k1 = keys[i + 1];

    if (interp == CurveInterp::Step) { return k0.value; }

    const float dt = k1.time - k0.time;
    if (dt <= 0.0f) { return k1.value; }
    const float u = (t - k0.time) / dt;

    if (interp == CurveInterp::Linear) {
        return k0.value + (k1.value - k0.value) * u;
    }
    // Smooth (Hermite) — tangents scaled by interval length.
    return hermite(k0.value, k0.out_tangent * dt,
                   k1.value, k1.in_tangent  * dt, u);
}

Vec3 eval_vec3(const std::vector<Vec3Keyframe>& keys, CurveInterp interp, float t) noexcept {
    if (keys.empty()) { return {}; }
    if (keys.size() == 1) { return keys[0].value; }

    const std::size_t i = find_interval(keys, t);
    const auto& k0 = keys[i];
    const auto& k1 = keys[i + 1];

    if (interp == CurveInterp::Step) { return k0.value; }

    const float dt = k1.time - k0.time;
    if (dt <= 0.0f) { return k1.value; }
    const float u = (t - k0.time) / dt;

    if (interp == CurveInterp::Linear) {
        return lerp(k0.value, k1.value, u);
    }
    // Smooth — per-component hermite.
    return {
        hermite(k0.value.x, k0.out_tangent.x * dt, k1.value.x, k1.in_tangent.x * dt, u),
        hermite(k0.value.y, k0.out_tangent.y * dt, k1.value.y, k1.in_tangent.y * dt, u),
        hermite(k0.value.z, k0.out_tangent.z * dt, k1.value.z, k1.in_tangent.z * dt, u),
    };
}

Color eval_color(const std::vector<ColorKeyframe>& keys, CurveInterp interp, float t) noexcept {
    if (keys.empty()) { return Color::black(); }
    if (keys.size() == 1) { return keys[0].value; }

    const std::size_t i = find_interval(keys, t);
    const auto& k0 = keys[i];
    const auto& k1 = keys[i + 1];

    if (interp == CurveInterp::Step) { return k0.value; }

    const float dt = k1.time - k0.time;
    if (dt <= 0.0f) { return k1.value; }
    const float u = (t - k0.time) / dt;

    if (interp == CurveInterp::Linear) {
        return lerp(k0.value, k1.value, u);
    }
    // Smooth — per-channel hermite.
    return {
        hermite(k0.value.r, k0.out_tangent.r * dt, k1.value.r, k1.in_tangent.r * dt, u),
        hermite(k0.value.g, k0.out_tangent.g * dt, k1.value.g, k1.in_tangent.g * dt, u),
        hermite(k0.value.b, k0.out_tangent.b * dt, k1.value.b, k1.in_tangent.b * dt, u),
        hermite(k0.value.a, k0.out_tangent.a * dt, k1.value.a, k1.in_tangent.a * dt, u),
    };
}

float clamp_t(float t, float lo, float hi) noexcept {
    return t < lo ? lo : (t > hi ? hi : t);
}

}  // namespace

// ============================================================
// Internal curve storage
// ============================================================

struct ScalarCurveData {
    bool alive{false};
    CurveInterp interp{CurveInterp::Linear};
    std::vector<ScalarKeyframe> keyframes;
};

struct Vec3CurveData {
    bool alive{false};
    CurveInterp interp{CurveInterp::Linear};
    std::vector<Vec3Keyframe> keyframes;
};

struct ColorCurveData {
    bool alive{false};
    CurveInterp interp{CurveInterp::Linear};
    std::vector<ColorKeyframe> keyframes;
};

struct TweenRecord {
    bool alive{false};
    bool playing{false};
    float time{0.0f};
    TweenDesc desc{};
};

// ============================================================
// CurveSystem::Impl
// ============================================================

struct CurveSystem::Impl {
    HandlePool<ScalarCurveTag>     scalar_pool;
    std::vector<ScalarCurveData>   scalars;

    HandlePool<Vec3CurveTag>       vec3_pool;
    std::vector<Vec3CurveData>     vec3s;

    HandlePool<ColorCurveTag>      color_pool;
    std::vector<ColorCurveData>    colors;

    HandlePool<TweenTag>           tween_pool;
    std::vector<TweenRecord>       tweens;

    // ---- helpers -------------------------------------------

    const ScalarCurveData* get_scalar(ScalarCurveHandle h) const noexcept {
        if (!h.is_valid() || !scalar_pool.is_valid(h)) { return nullptr; }
        return &scalars[h.index];
    }
    const Vec3CurveData* get_vec3(Vec3CurveHandle h) const noexcept {
        if (!h.is_valid() || !vec3_pool.is_valid(h)) { return nullptr; }
        return &vec3s[h.index];
    }
    const ColorCurveData* get_color(ColorCurveHandle h) const noexcept {
        if (!h.is_valid() || !color_pool.is_valid(h)) { return nullptr; }
        return &colors[h.index];
    }

    TweenRecord* get_tween(TweenHandle h) noexcept {
        if (!h.is_valid() || !tween_pool.is_valid(h)) { return nullptr; }
        return &tweens[h.index];
    }
    const TweenRecord* get_tween(TweenHandle h) const noexcept {
        if (!h.is_valid() || !tween_pool.is_valid(h)) { return nullptr; }
        return &tweens[h.index];
    }

    float tween_duration(const TweenDesc& desc) const noexcept {
        switch (desc.target) {
            case TweenTarget::EntityTranslation:
            case TweenTarget::EntityScale: {
                const auto* c = get_vec3(desc.vec3_curve);
                if (!c || c->keyframes.empty()) { return 0.0f; }
                return c->keyframes.back().time;
            }
            case TweenTarget::EntityVisibility: {
                const auto* c = get_scalar(desc.scalar_curve);
                if (!c || c->keyframes.empty()) { return 0.0f; }
                return c->keyframes.back().time;
            }
            case TweenTarget::None:
                return 0.0f;
        }
        return 0.0f;
    }

    void apply_tween(const TweenRecord& tw, CurveSystem& curves, SceneSystem& scene) const noexcept {
        if (tw.desc.target == TweenTarget::None) { return; }
        if (!scene.entity_valid(tw.desc.entity)) { return; }

        switch (tw.desc.target) {
            case TweenTarget::EntityTranslation: {
                const auto* c = get_vec3(tw.desc.vec3_curve);
                if (!c) { return; }
                float ct = clamp_t(tw.time, 0.0f, c->keyframes.empty() ? 0.0f : c->keyframes.back().time);
                Vec3 v = eval_vec3(c->keyframes, c->interp, ct);
                auto local = scene.local_transform(tw.desc.entity);
                local.translation = v;
                scene.set_local_transform(tw.desc.entity, local);
                break;
            }
            case TweenTarget::EntityScale: {
                const auto* c = get_vec3(tw.desc.vec3_curve);
                if (!c) { return; }
                float ct = clamp_t(tw.time, 0.0f, c->keyframes.empty() ? 0.0f : c->keyframes.back().time);
                Vec3 v = eval_vec3(c->keyframes, c->interp, ct);
                auto local = scene.local_transform(tw.desc.entity);
                local.scale = v;
                scene.set_local_transform(tw.desc.entity, local);
                break;
            }
            case TweenTarget::EntityVisibility: {
                const auto* c = get_scalar(tw.desc.scalar_curve);
                if (!c) { return; }
                float ct = clamp_t(tw.time, 0.0f, c->keyframes.empty() ? 0.0f : c->keyframes.back().time);
                float v = eval_scalar(c->keyframes, c->interp, ct);
                scene.set_visible(tw.desc.entity, v >= 0.5f);
                break;
            }
            case TweenTarget::None:
                break;
        }
        (void)curves;
    }

    void step_tween(TweenRecord& tw, float dt) noexcept {
        if (!tw.alive || !tw.playing) { return; }
        tw.time += dt * tw.desc.speed;

        const float dur = tween_duration(tw.desc);
        if (dur <= 0.0f) { tw.playing = false; return; }

        if (tw.time >= dur) {
            switch (tw.desc.loop_mode) {
                case TweenLoopMode::Once:
                    tw.time    = dur;
                    tw.playing = false;
                    break;
                case TweenLoopMode::Loop:
                    tw.time = std::fmod(tw.time, dur);
                    break;
                case TweenLoopMode::PingPong: {
                    const float t2  = tw.time / dur;
                    const int   per = static_cast<int>(t2);
                    const float frc = t2 - static_cast<float>(per);
                    tw.time = (per % 2 == 0) ? frc * dur : (1.0f - frc) * dur;
                    break;
                }
            }
        }
    }
};

// ============================================================
// CurveSystem
// ============================================================

CurveSystem::CurveSystem() : impl_(std::make_unique<Impl>()) {}
CurveSystem::~CurveSystem() { shutdown(); }

void CurveSystem::shutdown() noexcept {
    if (!impl_) { return; }
    impl_->scalars.clear(); impl_->scalar_pool.clear();
    impl_->vec3s.clear();   impl_->vec3_pool.clear();
    impl_->colors.clear();  impl_->color_pool.clear();
    impl_->tweens.clear();  impl_->tween_pool.clear();
}

// ---- Curve registration ------------------------------------

ScalarCurveHandle CurveSystem::register_scalar_curve(ScalarCurveDesc desc) {
    ScalarCurveHandle h = impl_->scalar_pool.acquire();
    if (h.index >= impl_->scalars.size()) { impl_->scalars.resize(h.index + 1); }
    auto& d      = impl_->scalars[h.index];
    d.alive      = true;
    d.interp     = desc.interp;
    d.keyframes  = std::move(desc.keyframes);
    return h;
}

Vec3CurveHandle CurveSystem::register_vec3_curve(Vec3CurveDesc desc) {
    Vec3CurveHandle h = impl_->vec3_pool.acquire();
    if (h.index >= impl_->vec3s.size()) { impl_->vec3s.resize(h.index + 1); }
    auto& d      = impl_->vec3s[h.index];
    d.alive      = true;
    d.interp     = desc.interp;
    d.keyframes  = std::move(desc.keyframes);
    return h;
}

ColorCurveHandle CurveSystem::register_color_curve(ColorCurveDesc desc) {
    ColorCurveHandle h = impl_->color_pool.acquire();
    if (h.index >= impl_->colors.size()) { impl_->colors.resize(h.index + 1); }
    auto& d      = impl_->colors[h.index];
    d.alive      = true;
    d.interp     = desc.interp;
    d.keyframes  = std::move(desc.keyframes);
    return h;
}

// ---- Evaluation --------------------------------------------

float CurveSystem::evaluate_scalar(ScalarCurveHandle h, float t) const noexcept {
    const auto* d = impl_->get_scalar(h);
    if (!d) { return 0.0f; }
    if (d->keyframes.empty()) { return 0.0f; }
    float lo = d->keyframes.front().time;
    float hi = d->keyframes.back().time;
    return eval_scalar(d->keyframes, d->interp, clamp_t(t, lo, hi));
}

Vec3 CurveSystem::evaluate_vec3(Vec3CurveHandle h, float t) const noexcept {
    const auto* d = impl_->get_vec3(h);
    if (!d) { return {}; }
    if (d->keyframes.empty()) { return {}; }
    float lo = d->keyframes.front().time;
    float hi = d->keyframes.back().time;
    return eval_vec3(d->keyframes, d->interp, clamp_t(t, lo, hi));
}

Color CurveSystem::evaluate_color(ColorCurveHandle h, float t) const noexcept {
    const auto* d = impl_->get_color(h);
    if (!d) { return Color::black(); }
    if (d->keyframes.empty()) { return Color::black(); }
    float lo = d->keyframes.front().time;
    float hi = d->keyframes.back().time;
    return eval_color(d->keyframes, d->interp, clamp_t(t, lo, hi));
}

float CurveSystem::scalar_curve_duration(ScalarCurveHandle h) const noexcept {
    const auto* d = impl_->get_scalar(h);
    return (d && !d->keyframes.empty()) ? d->keyframes.back().time : 0.0f;
}

float CurveSystem::vec3_curve_duration(Vec3CurveHandle h) const noexcept {
    const auto* d = impl_->get_vec3(h);
    return (d && !d->keyframes.empty()) ? d->keyframes.back().time : 0.0f;
}

float CurveSystem::color_curve_duration(ColorCurveHandle h) const noexcept {
    const auto* d = impl_->get_color(h);
    return (d && !d->keyframes.empty()) ? d->keyframes.back().time : 0.0f;
}

// ---- Tween lifecycle ---------------------------------------

TweenHandle CurveSystem::create_tween(const TweenDesc& desc, const SceneSystem& scene) {
    // None target: clock-only tween — no entity or curve validation required.
    if (desc.target == TweenTarget::None) {
        TweenHandle h = impl_->tween_pool.acquire();
        if (h.index >= impl_->tweens.size()) { impl_->tweens.resize(h.index + 1); }
        auto& tw  = impl_->tweens[h.index];
        tw        = TweenRecord{};
        tw.alive  = true;
        tw.desc   = desc;
        return h;
    }

    // Validate entity is alive.
    if (!scene.entity_valid(desc.entity)) { return TweenHandle::null(); }

    // Validate the curve reference for the target type.
    switch (desc.target) {
        case TweenTarget::EntityTranslation:
        case TweenTarget::EntityScale:
            if (!impl_->get_vec3(desc.vec3_curve)) { return TweenHandle::null(); }
            break;
        case TweenTarget::EntityVisibility:
            if (!impl_->get_scalar(desc.scalar_curve)) { return TweenHandle::null(); }
            break;
        case TweenTarget::None:
            break;  // handled above
    }

    TweenHandle h = impl_->tween_pool.acquire();
    if (h.index >= impl_->tweens.size()) { impl_->tweens.resize(h.index + 1); }
    auto& tw     = impl_->tweens[h.index];
    tw           = TweenRecord{};
    tw.alive     = true;
    tw.playing   = false;
    tw.time      = 0.0f;
    tw.desc      = desc;
    return h;
}

void CurveSystem::destroy_tween(TweenHandle h) noexcept {
    auto* tw = impl_->get_tween(h);
    if (!tw) { return; }
    tw->alive = false;
    impl_->tween_pool.release(h);
}

bool CurveSystem::tween_valid(TweenHandle h) const noexcept {
    return impl_->get_tween(h) != nullptr;
}

// ---- Tween playback ----------------------------------------

void CurveSystem::play_tween(TweenHandle h) noexcept {
    auto* tw = impl_->get_tween(h);
    if (tw) { tw->playing = true; }
}

void CurveSystem::stop_tween(TweenHandle h) noexcept {
    auto* tw = impl_->get_tween(h);
    if (tw) { tw->playing = false; tw->time = 0.0f; }
}

void CurveSystem::seek_tween(TweenHandle h, float time) noexcept {
    auto* tw = impl_->get_tween(h);
    if (tw) { tw->time = time >= 0.0f ? time : 0.0f; }
}

float CurveSystem::tween_time(TweenHandle h) const noexcept {
    const auto* tw = impl_->get_tween(h);
    return tw ? tw->time : 0.0f;
}

bool CurveSystem::tween_playing(TweenHandle h) const noexcept {
    const auto* tw = impl_->get_tween(h);
    return tw && tw->playing;
}

// ---- Update ------------------------------------------------

void CurveSystem::update_fixed(float dt, SceneSystem& scene) noexcept {
    for (std::uint32_t i = 0; i < impl_->tweens.size(); ++i) {
        auto& tw = impl_->tweens[i];
        if (!tw.alive || tw.desc.time_domain != TweenTimeDomain::Fixed) { continue; }
        impl_->step_tween(tw, dt);
        if (tw.alive) { impl_->apply_tween(tw, *this, scene); }
    }
}

void CurveSystem::update_presentation(float dt, float /*alpha*/, SceneSystem& scene) noexcept {
    for (std::uint32_t i = 0; i < impl_->tweens.size(); ++i) {
        auto& tw = impl_->tweens[i];
        if (!tw.alive || tw.desc.time_domain != TweenTimeDomain::Presentation) { continue; }
        impl_->step_tween(tw, dt);
        if (tw.alive) { impl_->apply_tween(tw, *this, scene); }
    }
}

}  // namespace mgl3d
