// ============================================================
// collision_system.cpp — CollisionSystem2D, KinematicBody2D,
//                         StepSlopeHelper2D, and 3D query
//                         functions (E5b)
// ============================================================

#include <mgl3d/collision.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <vector>
#include <array>
#include <set>
#include <utility>

namespace mgl3d {

// ============================================================
// Internal geometry helpers
// ============================================================

namespace {

// 2D AABB world bounds from a collider desc + position offset
struct AabbBounds2D { Vec2 min, max; };

AabbBounds2D aabb_world_bounds(const AabbShape2D& shape, Vec2 world_pos) noexcept {
    return { world_pos + shape.min, world_pos + shape.max };
}

bool aabb_aabb_overlap(AabbBounds2D a, AabbBounds2D b) noexcept {
    return a.max.x > b.min.x && a.min.x < b.max.x
        && a.max.y > b.min.y && a.min.y < b.max.y;
}

// Compute AABB/AABB contact
// Contact normal points FROM b TOWARD a (push a out of b)
bool aabb_aabb_contact(AabbBounds2D a, AabbBounds2D b, Contact2D& out) noexcept {
    float dx_left  = a.max.x - b.min.x;
    float dx_right = b.max.x - a.min.x;
    float dy_bot   = a.max.y - b.min.y;
    float dy_top   = b.max.y - a.min.y;

    if (dx_left <= 0.0f || dx_right <= 0.0f || dy_bot <= 0.0f || dy_top <= 0.0f) {
        return false;
    }

    float min_depth = dx_left;
    Vec2 normal = {-1.0f, 0.0f};

    if (dx_right < min_depth) { min_depth = dx_right; normal = {1.0f, 0.0f}; }
    if (dy_bot   < min_depth) { min_depth = dy_bot;   normal = {0.0f, -1.0f}; }
    if (dy_top   < min_depth) { min_depth = dy_top;   normal = {0.0f, 1.0f}; }

    // Contact point: midpoint of overlap region
    float px = (std::max(a.min.x, b.min.x) + std::min(a.max.x, b.max.x)) * 0.5f;
    float py = (std::max(a.min.y, b.min.y) + std::min(a.max.y, b.max.y)) * 0.5f;
    out.point = {px, py};
    out.normal = normal;
    out.depth = min_depth;
    return true;
}

// Circle world position = shape.center + world_pos
struct CircleBounds2D { Vec2 center; float radius; };

CircleBounds2D circle_world(const CircleShape2D& shape, Vec2 world_pos) noexcept {
    return { world_pos + shape.center, shape.radius };
}

bool circle_circle_contact(CircleBounds2D a, CircleBounds2D b, Contact2D& out) noexcept {
    Vec2 diff = a.center - b.center;
    float dist_sq = diff.x * diff.x + diff.y * diff.y;
    float r = a.radius + b.radius;
    if (dist_sq >= r * r) { return false; }
    float dist = std::sqrt(dist_sq);
    Vec2 normal;
    if (dist > 1e-7f) {
        normal = {diff.x / dist, diff.y / dist};
    } else {
        normal = {0.0f, 1.0f};
    }
    out.normal = normal;
    out.depth = r - dist;
    out.point = b.center + Vec2{normal.x * b.radius, normal.y * b.radius};
    return true;
}

bool circle_aabb_overlap(CircleBounds2D c, AabbBounds2D b) noexcept {
    float cx = c.center.x < b.min.x ? b.min.x : (c.center.x > b.max.x ? b.max.x : c.center.x);
    float cy = c.center.y < b.min.y ? b.min.y : (c.center.y > b.max.y ? b.max.y : c.center.y);
    float dx = c.center.x - cx;
    float dy = c.center.y - cy;
    return dx * dx + dy * dy < c.radius * c.radius;
}

bool circle_aabb_contact(CircleBounds2D c, AabbBounds2D b, Contact2D& out) noexcept {
    float cx = c.center.x < b.min.x ? b.min.x : (c.center.x > b.max.x ? b.max.x : c.center.x);
    float cy = c.center.y < b.min.y ? b.min.y : (c.center.y > b.max.y ? b.max.y : c.center.y);
    float dx = c.center.x - cx;
    float dy = c.center.y - cy;
    float dist_sq = dx * dx + dy * dy;
    if (dist_sq >= c.radius * c.radius) { return false; }
    float dist = std::sqrt(dist_sq);
    Vec2 normal;
    if (dist > 1e-7f) {
        // normal from closest_point to circle_center
        normal = {dx / dist, dy / dist};
    } else {
        // circle center is inside AABB — push out on closest face
        float dl = c.center.x - b.min.x;
        float dr = b.max.x - c.center.x;
        float db = c.center.y - b.min.y;
        float dt = b.max.y - c.center.y;
        float mn = dl;
        normal = {-1.0f, 0.0f};
        if (dr < mn) { mn = dr; normal = {1.0f, 0.0f}; }
        if (db < mn) { mn = db; normal = {0.0f, -1.0f}; }
        if (dt < mn) { normal = {0.0f, 1.0f}; }
    }
    out.normal = normal;
    out.depth = c.radius - dist;
    out.point = {cx, cy};
    return true;
}

// Ray vs AABB slab method (2D)
// Returns t of intersection or -1 if miss
float ray_aabb_2d(Vec2 origin, Vec2 dir, float max_dist, AabbBounds2D b, Vec2& hit_normal) noexcept {
    float t_min = 0.0f;
    float t_max = max_dist;
    Vec2 normal_min{0.0f, 0.0f};

    for (int axis = 0; axis < 2; ++axis) {
        float d = (&dir.x)[axis];
        float o = (&origin.x)[axis];
        float lo = (&b.min.x)[axis];
        float hi = (&b.max.x)[axis];
        if (std::abs(d) < 1e-8f) {
            if (o < lo || o > hi) { return -1.0f; }
        } else {
            float inv = 1.0f / d;
            float t1 = (lo - o) * inv;
            float t2 = (hi - o) * inv;
            Vec2 n1{0.0f, 0.0f};
            Vec2 n2{0.0f, 0.0f};
            if (t1 > t2) {
                std::swap(t1, t2);
                (&n1.x)[axis] = 1.0f;
                (&n2.x)[axis] = -1.0f;
            } else {
                (&n1.x)[axis] = -1.0f;
                (&n2.x)[axis] = 1.0f;
            }
            if (t1 > t_min) {
                t_min = t1;
                normal_min = n1;
            }
            t_max = t_max < t2 ? t_max : t2;
            if (t_min > t_max) { return -1.0f; }
        }
    }
    hit_normal = normal_min;
    return t_min;
}

}  // namespace

// ============================================================
// Collider record
// ============================================================

struct ColliderRecord {
    bool         alive{false};
    ColliderDesc desc{};
    Vec2         world_position{};
};

// ============================================================
// Trigger state
// ============================================================

using TriggerPair = std::pair<std::uint32_t, std::uint32_t>; // trigger_idx, body_idx

// ============================================================
// CollisionSystem2D::Impl
// ============================================================

struct CollisionSystem2D::Impl {
    HandlePool<ColliderTag>     pool;
    std::vector<ColliderRecord> colliders;

    // Trigger state
    std::vector<TriggerPair>          prev_overlaps;
    std::vector<TriggerPair>          curr_overlaps;
    std::vector<CollisionSystem2D::TriggerEvent> event_queue;

    void grow(std::uint32_t index) {
        while (static_cast<std::uint32_t>(colliders.size()) <= index) {
            colliders.emplace_back();
        }
    }

    // Check query filter for a given collider
    bool passes_filter(const ColliderRecord& rec, ColliderHandle h,
                       const QueryFilter2D& filter, bool require_solid) const noexcept {
        if (!rec.alive || !rec.desc.enabled) { return false; }

        // Layer mask check
        if ((rec.desc.layer & filter.layer_mask) == 0) { return false; }

        // Trigger include/exclude
        if (rec.desc.response == ColliderResponse::Trigger) {
            if (!filter.include_triggers) { return false; }
        } else if (require_solid) {
            if (rec.desc.response != ColliderResponse::Solid &&
                rec.desc.response != ColliderResponse::OneWay) {
                return false;
            }
        }

        // Ignored list
        for (std::uint32_t i = 0; i < filter.ignored_count; ++i) {
            if (filter.ignored[i] == h) { return false; }
        }

        // Callback
        if (filter.callback) {
            ColliderCandidate cand;
            cand.handle = h;
            cand.layer = rec.desc.layer;
            cand.tag = rec.desc.tag;
            cand.flags = rec.desc.flags;
            cand.response = rec.desc.response;
            FilterResponse fr = filter.callback(cand, filter.callback_user_data);
            if (fr == FilterResponse::Ignore) { return false; }
        }

        return true;
    }

    // Get AABB world bounds for a collider
    AabbBounds2D get_aabb_bounds(const ColliderRecord& rec) const noexcept {
        if (rec.desc.shape.type == ShapeType2D::Aabb) {
            return aabb_world_bounds(rec.desc.shape.aabb, rec.world_position);
        }
        if (rec.desc.shape.type == ShapeType2D::TriggerBox) {
            AabbShape2D s;
            s.min = rec.desc.shape.trigger_box.min;
            s.max = rec.desc.shape.trigger_box.max;
            return aabb_world_bounds(s, rec.world_position);
        }
        // Fallback for other types: unit box
        AabbShape2D s;
        s.min = rec.world_position + Vec2{-0.5f, -0.5f};
        s.max = rec.world_position + Vec2{0.5f, 0.5f};
        return {s.min, s.max};
    }
};

// ============================================================
// CollisionSystem2D public API
// ============================================================

CollisionSystem2D::CollisionSystem2D() : impl_(std::make_unique<Impl>()) {}
CollisionSystem2D::~CollisionSystem2D() { shutdown(); }

void CollisionSystem2D::shutdown() noexcept {
    if (!impl_) { return; }
    impl_->pool.clear();
    impl_->colliders.clear();
    impl_->prev_overlaps.clear();
    impl_->curr_overlaps.clear();
    impl_->event_queue.clear();
}

ColliderHandle CollisionSystem2D::add_collider(const ColliderDesc& desc) {
    ColliderHandle h = impl_->pool.acquire();
    impl_->grow(h.index);
    ColliderRecord& rec = impl_->colliders[h.index];
    rec.alive = true;
    rec.desc = desc;
    rec.world_position = desc.world_position;
    return h;
}

void CollisionSystem2D::remove_collider(ColliderHandle h) noexcept {
    if (!impl_->pool.is_valid(h)) { return; }
    impl_->colliders[h.index].alive = false;
    impl_->pool.release(h);
}

bool CollisionSystem2D::collider_valid(ColliderHandle h) const noexcept {
    return impl_->pool.is_valid(h);
}

void CollisionSystem2D::set_collider_position(ColliderHandle h, Vec2 position) noexcept {
    if (!impl_->pool.is_valid(h)) { return; }
    impl_->colliders[h.index].world_position = position;
}

Vec2 CollisionSystem2D::collider_position(ColliderHandle h) const noexcept {
    if (!impl_->pool.is_valid(h)) { return {}; }
    return impl_->colliders[h.index].world_position;
}

void CollisionSystem2D::set_collider_enabled(ColliderHandle h, bool enabled) noexcept {
    if (!impl_->pool.is_valid(h)) { return; }
    impl_->colliders[h.index].desc.enabled = enabled;
}

OverlapResult2D CollisionSystem2D::overlap_aabb(const AabbShape2D& shape, Vec2 pos,
                                                  const QueryFilter2D& filter) const noexcept {
    OverlapResult2D result{};
    AabbBounds2D query = aabb_world_bounds(shape, pos);

    // TODO: replace linear scan with uniform grid broad phase for production
    const std::size_t n = impl_->colliders.size();
    for (std::size_t i = 0; i < n; ++i) {
        if (result.count >= OverlapResult2D::k_max) { break; }
        const ColliderRecord& rec = impl_->colliders[i];
        ColliderHandle h;
        h.index = static_cast<std::uint32_t>(i);
        h.generation = impl_->pool.current_generation(h.index);
        if (!impl_->passes_filter(rec, h, filter, true)) { continue; }

        bool hit = false;
        Contact2D contact;
        contact.collider = h;

        if (rec.desc.shape.type == ShapeType2D::Aabb) {
            AabbBounds2D b = aabb_world_bounds(rec.desc.shape.aabb, rec.world_position);
            if (aabb_aabb_contact(query, b, contact)) {
                contact.collider = h;
                hit = true;
            }
        } else if (rec.desc.shape.type == ShapeType2D::Circle) {
            CircleBounds2D c = circle_world(rec.desc.shape.circle, rec.world_position);
            // Circle vs AABB query — check if circle overlaps AABB
            if (circle_aabb_overlap(c, query)) {
                contact.normal = {1.0f, 0.0f};
                contact.depth = 0.0f;
                contact.point = rec.world_position;
                contact.collider = h;
                hit = true;
            }
        }

        if (hit) {
            result.contacts[result.count++] = contact;
        }
    }
    return result;
}

OverlapResult2D CollisionSystem2D::overlap_circle(const CircleShape2D& shape, Vec2 pos,
                                                    const QueryFilter2D& filter) const noexcept {
    OverlapResult2D result{};
    CircleBounds2D query = circle_world(shape, pos);

    // TODO: replace linear scan with uniform grid broad phase for production
    const std::size_t n = impl_->colliders.size();
    for (std::size_t i = 0; i < n; ++i) {
        if (result.count >= OverlapResult2D::k_max) { break; }
        const ColliderRecord& rec = impl_->colliders[i];
        ColliderHandle h;
        h.index = static_cast<std::uint32_t>(i);
        h.generation = impl_->pool.current_generation(h.index);
        if (!impl_->passes_filter(rec, h, filter, true)) { continue; }

        bool hit = false;
        Contact2D contact;
        contact.collider = h;

        if (rec.desc.shape.type == ShapeType2D::Circle) {
            CircleBounds2D c = circle_world(rec.desc.shape.circle, rec.world_position);
            if (circle_circle_contact(query, c, contact)) {
                contact.collider = h;
                hit = true;
            }
        } else if (rec.desc.shape.type == ShapeType2D::Aabb) {
            AabbBounds2D b = aabb_world_bounds(rec.desc.shape.aabb, rec.world_position);
            if (circle_aabb_contact(query, b, contact)) {
                contact.collider = h;
                hit = true;
            }
        }

        if (hit) {
            result.contacts[result.count++] = contact;
        }
    }
    return result;
}

CastResult2D CollisionSystem2D::cast_ray(Vec2 origin, Vec2 direction, float max_dist,
                                           const QueryFilter2D& filter) const noexcept {
    CastResult2D result{};
    result.t = max_dist;

    // TODO: replace linear scan with uniform grid broad phase for production
    const std::size_t n = impl_->colliders.size();
    for (std::size_t i = 0; i < n; ++i) {
        const ColliderRecord& rec = impl_->colliders[i];
        ColliderHandle h;
        h.index = static_cast<std::uint32_t>(i);
        h.generation = impl_->pool.current_generation(h.index);
        if (!impl_->passes_filter(rec, h, filter, true)) { continue; }

        if (rec.desc.shape.type == ShapeType2D::Aabb
            || rec.desc.shape.type == ShapeType2D::TriggerBox) {
            AabbBounds2D b = impl_->get_aabb_bounds(rec);
            Vec2 hit_normal;
            float t = ray_aabb_2d(origin, direction, result.t, b, hit_normal);
            if (t >= 0.0f && t < result.t) {
                result.hit = true;
                result.t = t;
                result.point = {origin.x + direction.x * t, origin.y + direction.y * t};
                result.normal = hit_normal;
                result.collider = h;
            }
        }
        // Circle colliders: simplified point distance test
        else if (rec.desc.shape.type == ShapeType2D::Circle) {
            CircleBounds2D c = circle_world(rec.desc.shape.circle, rec.world_position);
            // Ray-circle intersection
            Vec2 oc = {origin.x - c.center.x, origin.y - c.center.y};
            float a = direction.x * direction.x + direction.y * direction.y;
            float b_coef = 2.0f * (oc.x * direction.x + oc.y * direction.y);
            float c_coef = oc.x * oc.x + oc.y * oc.y - c.radius * c.radius;
            float disc = b_coef * b_coef - 4.0f * a * c_coef;
            if (disc >= 0.0f) {
                float sq = std::sqrt(disc);
                float t = (-b_coef - sq) / (2.0f * a);
                if (t < 0.0f) { t = (-b_coef + sq) / (2.0f * a); }
                if (t >= 0.0f && t < result.t) {
                    result.hit = true;
                    result.t = t;
                    result.point = {origin.x + direction.x * t, origin.y + direction.y * t};
                    Vec2 circ_n = {result.point.x - c.center.x, result.point.y - c.center.y};
                    float circ_len = std::sqrt(circ_n.x * circ_n.x + circ_n.y * circ_n.y);
                    if (circ_len > 1e-7f) { circ_n.x /= circ_len; circ_n.y /= circ_len; }
                    result.normal = circ_n;
                    result.collider = h;
                }
            }
        }
    }

    return result;
}

CastResult2D CollisionSystem2D::cast_aabb(const AabbShape2D& shape, Vec2 pos, Vec2 displacement,
                                            const QueryFilter2D& filter) const noexcept {
    CastResult2D result{};
    float disp_len = std::sqrt(displacement.x * displacement.x + displacement.y * displacement.y);
    if (disp_len < 1e-8f) { return result; }
    Vec2 dir = {displacement.x / disp_len, displacement.y / disp_len};
    result.t = disp_len;

    // Minkowski sum approach:
    // For each AABB collider, expand by the query AABB half-extents, then cast a ray
    Vec2 half = {(shape.max.x - shape.min.x) * 0.5f, (shape.max.y - shape.min.y) * 0.5f};
    Vec2 center = {pos.x + shape.min.x + half.x, pos.y + shape.min.y + half.y};

    // TODO: replace linear scan with uniform grid broad phase for production
    const std::size_t n = impl_->colliders.size();
    for (std::size_t i = 0; i < n; ++i) {
        const ColliderRecord& rec = impl_->colliders[i];
        ColliderHandle h;
        h.index = static_cast<std::uint32_t>(i);
        h.generation = impl_->pool.current_generation(h.index);
        if (!impl_->passes_filter(rec, h, filter, true)) { continue; }

        if (rec.desc.shape.type == ShapeType2D::Aabb
            || rec.desc.shape.type == ShapeType2D::TriggerBox) {
            AabbBounds2D b = impl_->get_aabb_bounds(rec);
            // Expand by query half-extents (Minkowski sum)
            AabbBounds2D expanded;
            expanded.min = {b.min.x - half.x, b.min.y - half.y};
            expanded.max = {b.max.x + half.x, b.max.y + half.y};

            Vec2 hit_normal;
            float t = ray_aabb_2d(center, dir, result.t, expanded, hit_normal);
            if (t >= 0.0f && t < result.t) {
                // Check there's no initial overlap (t == 0)
                result.hit = true;
                result.t = t;
                result.point = {center.x + dir.x * t, center.y + dir.y * t};
                result.normal = hit_normal;
                result.collider = h;
            }
        }
    }

    return result;
}

void CollisionSystem2D::update_triggers() noexcept {
    impl_->prev_overlaps = std::move(impl_->curr_overlaps);
    impl_->curr_overlaps.clear();

    // Find all trigger/solid overlapping pairs
    const std::size_t n = impl_->colliders.size();
    for (std::size_t ti = 0; ti < n; ++ti) {
        const ColliderRecord& trec = impl_->colliders[ti];
        if (!trec.alive || !trec.desc.enabled) { continue; }
        if (trec.desc.response != ColliderResponse::Trigger) { continue; }

        AabbBounds2D tb = impl_->get_aabb_bounds(trec);

        for (std::size_t bi = 0; bi < n; ++bi) {
            if (ti == bi) { continue; }
            const ColliderRecord& brec = impl_->colliders[bi];
            if (!brec.alive || !brec.desc.enabled) { continue; }
            if (brec.desc.response != ColliderResponse::Solid) { continue; }

            // AABB overlap test
            if (brec.desc.shape.type == ShapeType2D::Aabb) {
                AabbBounds2D bb = aabb_world_bounds(brec.desc.shape.aabb, brec.world_position);
                if (aabb_aabb_overlap(tb, bb)) {
                    impl_->curr_overlaps.push_back({
                        static_cast<std::uint32_t>(ti),
                        static_cast<std::uint32_t>(bi)
                    });
                }
            }
        }
    }

    // Compute enter/stay/exit
    for (const auto& prev : impl_->prev_overlaps) {
        bool found = false;
        for (const auto& curr : impl_->curr_overlaps) {
            if (curr == prev) { found = true; break; }
        }
        if (!found) {
            // Exit event
            TriggerEvent ev;
            ColliderHandle th;
            th.index = prev.first;
            th.generation = impl_->pool.current_generation(prev.first);
            ColliderHandle bh;
            bh.index = prev.second;
            bh.generation = impl_->pool.current_generation(prev.second);
            ev.trigger = th;
            ev.body = bh;
            ev.type = TriggerEvent::Type::Exit;
            impl_->event_queue.push_back(ev);
        }
    }
    for (const auto& curr : impl_->curr_overlaps) {
        bool was_prev = false;
        for (const auto& prev : impl_->prev_overlaps) {
            if (prev == curr) { was_prev = true; break; }
        }
        TriggerEvent ev;
        ColliderHandle th;
        th.index = curr.first;
        th.generation = impl_->pool.current_generation(curr.first);
        ColliderHandle bh;
        bh.index = curr.second;
        bh.generation = impl_->pool.current_generation(curr.second);
        ev.trigger = th;
        ev.body = bh;
        ev.type = was_prev ? TriggerEvent::Type::Stay : TriggerEvent::Type::Enter;
        impl_->event_queue.push_back(ev);
    }
}

bool CollisionSystem2D::next_trigger_event(TriggerEvent& out) noexcept {
    if (impl_->event_queue.empty()) { return false; }
    out = impl_->event_queue.front();
    impl_->event_queue.erase(impl_->event_queue.begin());
    return true;
}

// ============================================================
// KinematicBody2D::Impl
// ============================================================

struct KinematicBody2D::Impl {
    ShapeDesc2D      shape{};
    Vec2             position{};
    KinematicConfig  config{};
};

KinematicBody2D::KinematicBody2D() : impl_(std::make_unique<Impl>()) {}
KinematicBody2D::~KinematicBody2D() = default;

void KinematicBody2D::set_shape(const ShapeDesc2D& shape) noexcept {
    impl_->shape = shape;
}

void KinematicBody2D::set_position(Vec2 position) noexcept {
    impl_->position = position;
}

Vec2 KinematicBody2D::position() const noexcept {
    return impl_->position;
}

void KinematicBody2D::set_config(const KinematicConfig& cfg) noexcept {
    impl_->config = cfg;
}

KinematicResult2D KinematicBody2D::move(Vec2 displacement, const CollisionSystem2D& world,
                                          const QueryFilter2D& filter) noexcept {
    KinematicResult2D result{};
    const Vec2 start_pos = impl_->position;
    Vec2 pos = start_pos;
    Vec2 remaining = displacement;

    const std::uint32_t max_iter = impl_->config.max_iterations;
    const float skin = impl_->config.skin_width;

    for (std::uint32_t iter = 0; iter < max_iter; ++iter) {
        float rem_len = std::sqrt(remaining.x * remaining.x + remaining.y * remaining.y);
        if (rem_len < 1e-5f) { break; }

        CastResult2D cast;
        if (impl_->shape.type == ShapeType2D::Aabb) {
            cast = world.cast_aabb(impl_->shape.aabb, pos, remaining, filter);
        } else {
            // For non-AABB shapes use ray cast from center
            Vec2 dir = {remaining.x / rem_len, remaining.y / rem_len};
            cast = world.cast_ray(pos, dir, rem_len, filter);
        }

        if (!cast.hit) {
            pos.x += remaining.x;
            pos.y += remaining.y;
            break;
        }

        // Move to just before the hit, leaving skin_width gap
        float safe_t = cast.t - skin;
        if (safe_t < 0.0f) { safe_t = 0.0f; }
        Vec2 dir = {remaining.x / rem_len, remaining.y / rem_len};
        pos.x += dir.x * safe_t;
        pos.y += dir.y * safe_t;

        // Record contact
        if (result.contact_count < 8) {
            Contact2D& c = result.contacts[result.contact_count++];
            c.point = cast.point;
            c.normal = cast.normal;
            c.depth = skin;
            c.collider = cast.collider;
        }

        // Remove displacement component into the normal
        float dot_val = remaining.x * cast.normal.x + remaining.y * cast.normal.y;
        if (dot_val < 0.0f) {
            remaining.x -= dot_val * cast.normal.x;
            remaining.y -= dot_val * cast.normal.y;
        }
    }

    impl_->position = pos;
    result.position = pos;
    result.achieved_displacement = {pos.x - start_pos.x, pos.y - start_pos.y};

    return result;
}

// ============================================================
// StepSlopeHelper2D::Impl
// ============================================================

struct StepSlopeHelper2D::Impl {
    ShapeDesc2D     shape{};
    Vec2            position{};
    StepSlopeConfig config{};

    KinematicBody2D body;

    Impl() {
        KinematicConfig kc;
        kc.max_iterations = 6;
        kc.skin_width = 0.02f;
        body.set_config(kc);
    }
};

StepSlopeHelper2D::StepSlopeHelper2D() : impl_(std::make_unique<Impl>()) {}
StepSlopeHelper2D::~StepSlopeHelper2D() = default;

void StepSlopeHelper2D::set_shape(const ShapeDesc2D& shape) noexcept {
    impl_->shape = shape;
    impl_->body.set_shape(shape);
}

void StepSlopeHelper2D::set_position(Vec2 position) noexcept {
    impl_->position = position;
    impl_->body.set_position(position);
}

Vec2 StepSlopeHelper2D::position() const noexcept {
    return impl_->position;
}

void StepSlopeHelper2D::set_config(const StepSlopeConfig& cfg) noexcept {
    impl_->config = cfg;
    KinematicConfig kc;
    kc.max_iterations = cfg.max_iterations;
    kc.skin_width = cfg.skin_width;
    impl_->body.set_config(kc);
}

StepSlopeResult2D StepSlopeHelper2D::move(Vec2 requested_displacement, Vec2 platform_displacement,
                                            const CollisionSystem2D& world,
                                            const QueryFilter2D& filter) noexcept {
    StepSlopeResult2D result{};
    result.requested_displacement = requested_displacement;

    // 1. Apply platform displacement first
    if (platform_displacement.x != 0.0f || platform_displacement.y != 0.0f) {
        (void)impl_->body.move(platform_displacement, world, filter);
    }

    // 2. Step-up check: if blocked horizontally, try stepping up
    bool tried_step = false;
    Vec2 pos_before_move = impl_->body.position();

    // 3. Try the requested displacement
    KinematicResult2D kresult = impl_->body.move(requested_displacement, world, filter);

    // Collect contacts
    for (std::uint32_t ci = 0; ci < kresult.contact_count && ci < 4; ++ci) {
        result.contacts[result.contact_count++] = kresult.contacts[ci];
    }

    // If we were blocked and have horizontal motion, try step-up
    if (kresult.contact_count > 0 && !tried_step) {
        Vec2 pos_after = impl_->body.position();
        float actual_x = pos_after.x - pos_before_move.x;
        // Check if we made horizontal progress
        bool blocked_horizontally = (std::abs(actual_x) < std::abs(requested_displacement.x) * 0.5f)
                                    && std::abs(requested_displacement.x) > 0.01f;

        if (blocked_horizontally) {
            // Try step-up: move up by step height, then forward, then back down
            float step_h = impl_->config.max_step_height;
            // Reset to before blocked position
            impl_->body.set_position(pos_before_move);

            (void)impl_->body.move({0.0f, step_h}, world, filter);
            Vec2 up_pos = impl_->body.position();
            float actual_step = up_pos.y - pos_before_move.y;

            if (actual_step >= impl_->config.min_step_clearance) {
                // Move forward
                (void)impl_->body.move({requested_displacement.x, 0.0f}, world, filter);
                // Move back down
                (void)impl_->body.move({0.0f, -step_h}, world, filter);
                result.accepted_step_height = actual_step;
                tried_step = true;
            } else {
                // Couldn't step up enough — restore original move result
                impl_->body.set_position(pos_after);
            }
        }
    }

    Vec2 new_pos = impl_->body.position();
    impl_->position = new_pos;
    result.position = new_pos;
    result.achieved_displacement = {new_pos.x - pos_before_move.x,
                                     new_pos.y - pos_before_move.y};

    // Ceiling check
    for (std::uint32_t ci = 0; ci < result.contact_count; ++ci) {
        const Contact2D& c = result.contacts[ci];
        if (c.normal.y < -0.5f) {
            result.ceiling_contact = true;
            break;
        }
    }

    // 4. Ground probe (cast down by ground_probe_distance)
    Vec2 probe_dir = {0.0f, -impl_->config.ground_probe_distance};
    CastResult2D ground_cast;
    if (impl_->shape.type == ShapeType2D::Aabb) {
        ground_cast = world.cast_aabb(impl_->shape.aabb, new_pos, probe_dir, filter);
    } else {
        ground_cast = world.cast_ray(new_pos, {0.0f, -1.0f},
                                      impl_->config.ground_probe_distance, filter);
    }

    if (ground_cast.hit) {
        result.grounded = true;
        result.support_collider = ground_cast.collider;
        result.ground_normal = ground_cast.normal;

        // 5. Classify ground state based on normal angle
        float dot_up = ground_cast.normal.y; // dot with (0,1)
        float angle = std::acos(dot_up < -1.0f ? -1.0f : (dot_up > 1.0f ? 1.0f : dot_up));

        if (angle <= impl_->config.max_walkable_slope_radians) {
            result.ground_state = GroundState::Walkable;
        } else if (angle < k_half_pi * 0.9f) {
            result.ground_state = GroundState::SteepSlope;
        } else if (angle < k_pi * 0.9f) {
            result.ground_state = GroundState::Wall;
        } else {
            result.ground_state = GroundState::Ceiling;
        }

        // 6. Ground snap (if moving down and close to ground)
        if (requested_displacement.y <= 0.0f && result.grounded) {
            float snap_dist = ground_cast.t;
            if (snap_dist > 0.0f && snap_dist <= impl_->config.ground_snap_distance) {
                Vec2 snap_pos = new_pos;
                snap_pos.y -= snap_dist;
                impl_->body.set_position(snap_pos);
                impl_->position = snap_pos;
                result.position = snap_pos;
            }
        }
    } else {
        result.grounded = false;
        result.ground_state = GroundState::Airborne;
    }

    return result;
}

// ============================================================
// 3D query functions
// ============================================================

RayCastResult3D ray_cast_plane(const Ray& ray, const Plane& plane) noexcept {
    RayCastResult3D result{};
    float denom = dot(ray.direction, plane.normal);
    if (std::abs(denom) < 1e-8f) { return result; }  // parallel

    float t = -(dot(ray.origin, plane.normal) + plane.distance) / denom;
    if (t < 0.0f) { return result; }  // behind ray

    result.hit = true;
    result.t = t;
    result.point = ray.at(t);
    result.normal = plane.normal;
    return result;
}

RayCastResult3D ray_cast_aabb(const Ray& ray, const Aabb& box) noexcept {
    RayCastResult3D result{};
    float t_min = 0.0f;
    float t_max = std::numeric_limits<float>::max();
    Vec3 normal_min{0.0f, 0.0f, 1.0f};

    for (int axis = 0; axis < 3; ++axis) {
        float d = (&ray.direction.x)[axis];
        float o = (&ray.origin.x)[axis];
        float lo = (&box.min.x)[axis];
        float hi = (&box.max.x)[axis];

        if (std::abs(d) < 1e-8f) {
            if (o < lo || o > hi) { return result; }
        } else {
            float inv = 1.0f / d;
            float t1 = (lo - o) * inv;
            float t2 = (hi - o) * inv;
            Vec3 n1{0.0f, 0.0f, 0.0f};
            Vec3 n2{0.0f, 0.0f, 0.0f};
            if (t1 > t2) {
                std::swap(t1, t2);
                (&n1.x)[axis] = 1.0f;
                (&n2.x)[axis] = -1.0f;
            } else {
                (&n1.x)[axis] = -1.0f;
                (&n2.x)[axis] = 1.0f;
            }
            if (t1 > t_min) {
                t_min = t1;
                normal_min = n1;
            }
            t_max = t_max < t2 ? t_max : t2;
            if (t_min > t_max) { return result; }
        }
    }

    result.hit = true;
    result.t = t_min;
    result.point = ray.at(t_min);
    result.normal = normal_min;
    return result;
}

RayCastResult3D ray_cast_sphere(const Ray& ray, const Sphere& sphere) noexcept {
    RayCastResult3D result{};
    Vec3 oc = {ray.origin.x - sphere.center.x,
               ray.origin.y - sphere.center.y,
               ray.origin.z - sphere.center.z};
    float a = dot(ray.direction, ray.direction);
    float b = 2.0f * dot(oc, ray.direction);
    float c = dot(oc, oc) - sphere.radius * sphere.radius;
    float disc = b * b - 4.0f * a * c;
    if (disc < 0.0f) { return result; }

    float sq = std::sqrt(disc);
    float t = (-b - sq) / (2.0f * a);
    if (t < 0.0f) { t = (-b + sq) / (2.0f * a); }
    if (t < 0.0f) { return result; }

    result.hit = true;
    result.t = t;
    result.point = ray.at(t);
    Vec3 n = {result.point.x - sphere.center.x,
              result.point.y - sphere.center.y,
              result.point.z - sphere.center.z};
    float nlen = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    if (nlen > 1e-7f) {
        result.normal = {n.x / nlen, n.y / nlen, n.z / nlen};
    }
    return result;
}

bool sphere_overlap_aabb(const Sphere& sphere, const Aabb& box) noexcept {
    float dist_sq = aabb_distance_squared(box, sphere.center);
    return dist_sq <= sphere.radius * sphere.radius;
}

FrustumVisibility frustum_classify_aabb(const Frustum& f, const Aabb& box) noexcept {
    bool all_inside = true;
    for (int i = 0; i < 6; ++i) {
        const Plane& pl = f.planes[i];
        // p-vertex: most positive in direction of normal
        Vec3 p{
            pl.normal.x >= 0.0f ? box.max.x : box.min.x,
            pl.normal.y >= 0.0f ? box.max.y : box.min.y,
            pl.normal.z >= 0.0f ? box.max.z : box.min.z,
        };
        // n-vertex: most negative
        Vec3 n{
            pl.normal.x >= 0.0f ? box.min.x : box.max.x,
            pl.normal.y >= 0.0f ? box.min.y : box.max.y,
            pl.normal.z >= 0.0f ? box.min.z : box.max.z,
        };
        if (pl.signed_distance(p) < 0.0f) {
            return FrustumVisibility::Outside;
        }
        if (pl.signed_distance(n) < 0.0f) {
            all_inside = false;
        }
    }
    return all_inside ? FrustumVisibility::Inside : FrustumVisibility::Intersects;
}

FrustumVisibility frustum_classify_sphere(const Frustum& f, const Sphere& s) noexcept {
    bool all_inside = true;
    for (int i = 0; i < 6; ++i) {
        float sd = f.planes[i].signed_distance(s.center);
        if (sd < -s.radius) {
            return FrustumVisibility::Outside;
        }
        if (sd < s.radius) {
            all_inside = false;
        }
    }
    return all_inside ? FrustumVisibility::Inside : FrustumVisibility::Intersects;
}

}  // namespace mgl3d
