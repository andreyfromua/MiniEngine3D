// ============================================================
// path_system.cpp — PathSystem implementation (E5b)
// ============================================================

#include <mgl3d/path.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <vector>

namespace mgl3d {

// ============================================================
// Internal helpers
// ============================================================

namespace {

// Catmull-Rom spline evaluation between p1 and p2
Vec3 catmull_rom(Vec3 p0, Vec3 p1, Vec3 p2, Vec3 p3, float t) noexcept {
    float t2 = t * t;
    float t3 = t2 * t;
    return (p1 * 2.0f
        + (p2 - p0) * t
        + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2
        + (p0 * (-1.0f) + p1 * 3.0f - p2 * 3.0f + p3) * t3) * 0.5f;
}

// Cubic Bezier: four control points, parameter t in [0,1]
Vec3 cubic_bezier(Vec3 p0, Vec3 p1, Vec3 p2, Vec3 p3, float t) noexcept {
    float u  = 1.0f - t;
    float u2 = u * u;
    float u3 = u2 * u;
    float t2 = t * t;
    float t3 = t2 * t;
    return p0 * u3
         + p1 * (3.0f * u2 * t)
         + p2 * (3.0f * u * t2)
         + p3 * t3;
}

}  // namespace

// ============================================================
// Arc-length table entry
// ============================================================

struct ArcEntry {
    float distance{0.0f};  // cumulative arc-length from path start
    float seg_param{0.0f}; // local parameter within the segment [0,1]
    std::uint32_t segment{0};
};

// ============================================================
// PathRecord
// ============================================================

struct PathRecord {
    bool      alive{false};
    PathDesc  desc{};
    float     total_length{0.0f};
    std::vector<ArcEntry> arc_table; // sampled arc-length table
};

// ============================================================
// FollowerRecord
// ============================================================

struct FollowerRecord {
    bool         alive{false};
    PathHandle   path{};
    FollowerDesc follower_desc{};
    float        current_distance{0.0f};
    int          direction{1};  // +1 or -1 for PingPong
    bool         playing{false};
    bool         completed{false};
};

// ============================================================
// PathSystem::Impl
// ============================================================

struct PathSystem::Impl {
    HandlePool<PathTag>     path_pool;
    std::vector<PathRecord> paths;

    HandlePool<FollowerTag>     follower_pool;
    std::vector<FollowerRecord> followers;

    // Evaluate the raw position on the path at a given segment and local param.
    Vec3 evaluate_raw(const PathRecord& rec, std::uint32_t seg, float local_t) const noexcept {
        const auto& pts = rec.desc.points;
        const std::size_t n = pts.size();
        if (n == 0) { return {}; }
        if (n == 1) { return pts[0].position; }

        switch (rec.desc.type) {
            case PathType::Polyline: {
                if (seg >= static_cast<std::uint32_t>(n - 1)) {
                    return pts[n - 1].position;
                }
                Vec3 a = pts[seg].position;
                Vec3 b = pts[seg + 1].position;
                return a + (b - a) * local_t;
            }
            case PathType::CatmullRom: {
                const std::uint32_t num_segs = static_cast<std::uint32_t>(n) - 1u;
                if (seg >= num_segs) { return pts[n - 1].position; }
                Vec3 p1 = pts[seg].position;
                Vec3 p2 = pts[seg + 1].position;
                Vec3 p0, p3;
                if (seg == 0) {
                    p0 = p1 * 2.0f - p2;  // phantom
                } else {
                    p0 = pts[seg - 1].position;
                }
                if (seg + 2 >= static_cast<std::uint32_t>(n)) {
                    p3 = p2 * 2.0f - p1;  // phantom
                } else {
                    p3 = pts[seg + 2].position;
                }
                return catmull_rom(p0, p1, p2, p3, local_t);
            }
            case PathType::CubicBezier: {
                // Groups of 4 points sharing endpoints: 0,1,2,3 | 3,4,5,6 | ...
                // seg-th bezier uses indices: seg*3, seg*3+1, seg*3+2, seg*3+3
                std::uint32_t base = seg * 3u;
                if (base + 3 >= static_cast<std::uint32_t>(n)) {
                    return pts[n - 1].position;
                }
                return cubic_bezier(
                    pts[base].position,
                    pts[base + 1].position,
                    pts[base + 2].position,
                    pts[base + 3].position,
                    local_t
                );
            }
        }
        return {};
    }

    // Number of segments for a given path type
    static std::uint32_t segment_count(const PathDesc& desc) noexcept {
        const std::size_t n = desc.points.size();
        if (n < 2) { return 0; }
        switch (desc.type) {
            case PathType::Polyline:
                return static_cast<std::uint32_t>(n - 1);
            case PathType::CatmullRom:
                return static_cast<std::uint32_t>(n - 1);
            case PathType::CubicBezier:
                // groups of 4 sharing endpoints: # segs = (n-1)/3
                return static_cast<std::uint32_t>((n - 1) / 3);
        }
        return 0;
    }

    // Build arc-length table for a path
    void build_arc_table(PathRecord& rec) {
        rec.arc_table.clear();
        rec.total_length = 0.0f;

        const std::uint32_t num_segs = segment_count(rec.desc);
        if (num_segs == 0) {
            // Single point or empty
            ArcEntry e{};
            e.distance = 0.0f;
            e.seg_param = 0.0f;
            e.segment = 0;
            rec.arc_table.push_back(e);
            return;
        }

        const std::uint32_t samples_per_seg = rec.desc.arc_length_samples > 0
            ? rec.desc.arc_length_samples : 64u;

        ArcEntry first{};
        first.distance = 0.0f;
        first.seg_param = 0.0f;
        first.segment = 0;
        rec.arc_table.push_back(first);

        Vec3 prev = evaluate_raw(rec, 0, 0.0f);
        float cumulative = 0.0f;

        for (std::uint32_t s = 0; s < num_segs; ++s) {
            for (std::uint32_t i = 1; i <= samples_per_seg; ++i) {
                float local_t = static_cast<float>(i) / static_cast<float>(samples_per_seg);
                Vec3 cur = evaluate_raw(rec, s, local_t);
                Vec3 diff = cur - prev;
                float step_len = std::sqrt(diff.x * diff.x + diff.y * diff.y + diff.z * diff.z);
                cumulative += step_len;
                prev = cur;

                ArcEntry e{};
                e.distance = cumulative;
                e.seg_param = local_t;
                e.segment = s;
                rec.arc_table.push_back(e);
            }
        }

        rec.total_length = cumulative;
    }

    // Sample by distance using binary search in the arc table
    PathSample sample_at_distance(const PathRecord& rec, float d) const noexcept {
        PathSample result{};
        if (rec.arc_table.empty()) { return result; }

        // Clamp d to [0, total_length]
        d = d < 0.0f ? 0.0f : (d > rec.total_length ? rec.total_length : d);

        // Binary search
        std::size_t lo = 0;
        std::size_t hi = rec.arc_table.size() - 1;
        while (lo + 1 < hi) {
            std::size_t mid = (lo + hi) / 2;
            if (rec.arc_table[mid].distance <= d) {
                lo = mid;
            } else {
                hi = mid;
            }
        }

        const ArcEntry& e0 = rec.arc_table[lo];
        const ArcEntry& e1 = rec.arc_table[hi];

        float seg_frac = 0.0f;
        float local_t = e0.seg_param;
        std::uint32_t seg = e0.segment;

        if (e1.distance > e0.distance) {
            float alpha = (d - e0.distance) / (e1.distance - e0.distance);
            // Interpolate within the table entry
            if (e0.segment == e1.segment) {
                local_t = e0.seg_param + (e1.seg_param - e0.seg_param) * alpha;
                seg = e0.segment;
            } else {
                // Crossing segment boundary
                if (alpha < 0.5f) {
                    local_t = e0.seg_param + (1.0f - e0.seg_param) * (alpha * 2.0f);
                    seg = e0.segment;
                } else {
                    local_t = e1.seg_param * ((alpha - 0.5f) * 2.0f);
                    seg = e1.segment;
                }
            }
            seg_frac = alpha;
        }
        (void)seg_frac;

        result.position = evaluate_raw(rec, seg, local_t);
        result.segment_index = seg;
        result.local_param = local_t;
        result.up = {0.0f, 1.0f, 0.0f};

        // Compute tangent via finite difference
        const float eps = 0.001f;
        float d_plus  = d + eps;
        float d_minus = d - eps;
        if (d_plus > rec.total_length) { d_plus = rec.total_length; }
        if (d_minus < 0.0f) { d_minus = 0.0f; }

        if (d_plus > d_minus) {
            // Sample two positions for finite difference
            Vec3 pos_plus  = sample_position_at_distance(rec, d_plus);
            Vec3 pos_minus = sample_position_at_distance(rec, d_minus);
            Vec3 tangent_raw = pos_plus - pos_minus;
            float len = std::sqrt(tangent_raw.x * tangent_raw.x
                                + tangent_raw.y * tangent_raw.y
                                + tangent_raw.z * tangent_raw.z);
            if (len > 1e-7f) {
                result.tangent = {tangent_raw.x / len, tangent_raw.y / len, tangent_raw.z / len};
            }
        }

        return result;
    }

    // Helper: get position only at a given distance (for finite difference)
    Vec3 sample_position_at_distance(const PathRecord& rec, float d) const noexcept {
        if (rec.arc_table.empty()) { return {}; }
        d = d < 0.0f ? 0.0f : (d > rec.total_length ? rec.total_length : d);

        std::size_t lo = 0;
        std::size_t hi = rec.arc_table.size() - 1;
        while (lo + 1 < hi) {
            std::size_t mid = (lo + hi) / 2;
            if (rec.arc_table[mid].distance <= d) {
                lo = mid;
            } else {
                hi = mid;
            }
        }

        const ArcEntry& e0 = rec.arc_table[lo];
        const ArcEntry& e1 = rec.arc_table[hi];

        float local_t = e0.seg_param;
        std::uint32_t seg = e0.segment;

        if (e1.distance > e0.distance) {
            float alpha = (d - e0.distance) / (e1.distance - e0.distance);
            if (e0.segment == e1.segment) {
                local_t = e0.seg_param + (e1.seg_param - e0.seg_param) * alpha;
                seg = e0.segment;
            } else {
                if (alpha < 0.5f) {
                    local_t = e0.seg_param + (1.0f - e0.seg_param) * (alpha * 2.0f);
                    seg = e0.segment;
                } else {
                    local_t = e1.seg_param * ((alpha - 0.5f) * 2.0f);
                    seg = e1.segment;
                }
            }
        }

        return evaluate_raw(rec, seg, local_t);
    }

    // Find nearest arc-length distance to a 3D point on this path
    float nearest_distance(const PathRecord& rec, Vec3 point) const noexcept {
        if (rec.arc_table.empty()) { return 0.0f; }

        float best_dist_sq = std::numeric_limits<float>::max();
        float best_arc_dist = 0.0f;

        for (const auto& entry : rec.arc_table) {
            Vec3 pos = evaluate_raw(rec, entry.segment, entry.seg_param);
            Vec3 diff = pos - point;
            float dsq = diff.x * diff.x + diff.y * diff.y + diff.z * diff.z;
            if (dsq < best_dist_sq) {
                best_dist_sq = dsq;
                best_arc_dist = entry.distance;
            }
        }

        return best_arc_dist;
    }

    // Ensure index arrays are large enough
    void grow_paths(std::uint32_t index) {
        while (static_cast<std::uint32_t>(paths.size()) <= index) {
            paths.emplace_back();
        }
    }

    void grow_followers(std::uint32_t index) {
        while (static_cast<std::uint32_t>(followers.size()) <= index) {
            followers.emplace_back();
        }
    }
};

// ============================================================
// PathSystem public API
// ============================================================

PathSystem::PathSystem() : impl_(std::make_unique<Impl>()) {}
PathSystem::~PathSystem() { shutdown(); }

void PathSystem::shutdown() noexcept {
    if (!impl_) { return; }
    impl_->path_pool.clear();
    impl_->paths.clear();
    impl_->follower_pool.clear();
    impl_->followers.clear();
}

PathHandle PathSystem::register_path(PathDesc desc) {
    PathHandle h = impl_->path_pool.acquire();
    impl_->grow_paths(h.index);
    PathRecord& rec = impl_->paths[h.index];
    rec.alive = true;
    rec.desc = std::move(desc);
    impl_->build_arc_table(rec);
    return h;
}

void PathSystem::release_path(PathHandle h) noexcept {
    if (!impl_->path_pool.is_valid(h)) { return; }
    impl_->paths[h.index].alive = false;
    impl_->paths[h.index].arc_table.clear();
    impl_->path_pool.release(h);
}

bool PathSystem::path_valid(PathHandle h) const noexcept {
    return impl_->path_pool.is_valid(h);
}

float PathSystem::path_length(PathHandle h) const noexcept {
    if (!impl_->path_pool.is_valid(h)) { return 0.0f; }
    return impl_->paths[h.index].total_length;
}

PathSample PathSystem::sample_by_param(PathHandle h, float t) const noexcept {
    if (!impl_->path_pool.is_valid(h)) { return {}; }
    const PathRecord& rec = impl_->paths[h.index];
    float d = t * rec.total_length;
    return impl_->sample_at_distance(rec, d);
}

PathSample PathSystem::sample_by_distance(PathHandle h, float d) const noexcept {
    if (!impl_->path_pool.is_valid(h)) { return {}; }
    return impl_->sample_at_distance(impl_->paths[h.index], d);
}

float PathSystem::nearest_distance(PathHandle h, Vec3 point) const noexcept {
    if (!impl_->path_pool.is_valid(h)) { return 0.0f; }
    const PathRecord& rec = impl_->paths[h.index];
    if (rec.arc_table.empty()) { return 0.0f; }

    float best_dist_sq = std::numeric_limits<float>::max();
    float best_arc_dist = 0.0f;

    for (const auto& entry : rec.arc_table) {
        Vec3 pos = impl_->evaluate_raw(rec, entry.segment, entry.seg_param);
        Vec3 diff = pos - point;
        float dsq = diff.x * diff.x + diff.y * diff.y + diff.z * diff.z;
        if (dsq < best_dist_sq) {
            best_dist_sq = dsq;
            best_arc_dist = entry.distance;
        }
    }

    return best_arc_dist;
}

FollowerHandle PathSystem::create_follower(PathHandle path, const FollowerDesc& desc) {
    if (!impl_->path_pool.is_valid(path)) { return {}; }
    FollowerHandle h = impl_->follower_pool.acquire();
    impl_->grow_followers(h.index);
    FollowerRecord& rec = impl_->followers[h.index];
    rec.alive = true;
    rec.path = path;
    rec.follower_desc = desc;
    rec.current_distance = desc.start_distance;
    rec.direction = desc.forward ? 1 : -1;
    rec.playing = false;
    rec.completed = false;
    return h;
}

void PathSystem::destroy_follower(FollowerHandle h) noexcept {
    if (!impl_->follower_pool.is_valid(h)) { return; }
    impl_->followers[h.index].alive = false;
    impl_->follower_pool.release(h);
}

bool PathSystem::follower_valid(FollowerHandle h) const noexcept {
    return impl_->follower_pool.is_valid(h);
}

void PathSystem::play_follower(FollowerHandle h) noexcept {
    if (!impl_->follower_pool.is_valid(h)) { return; }
    FollowerRecord& rec = impl_->followers[h.index];
    rec.playing = true;
    rec.completed = false;
}

void PathSystem::pause_follower(FollowerHandle h) noexcept {
    if (!impl_->follower_pool.is_valid(h)) { return; }
    impl_->followers[h.index].playing = false;
}

void PathSystem::seek_follower(FollowerHandle h, float distance) noexcept {
    if (!impl_->follower_pool.is_valid(h)) { return; }
    FollowerRecord& rec = impl_->followers[h.index];
    if (!impl_->path_pool.is_valid(rec.path)) { return; }
    float total = impl_->paths[rec.path.index].total_length;
    rec.current_distance = distance < 0.0f ? 0.0f : (distance > total ? total : distance);
}

float PathSystem::follower_distance(FollowerHandle h) const noexcept {
    if (!impl_->follower_pool.is_valid(h)) { return 0.0f; }
    return impl_->followers[h.index].current_distance;
}

bool PathSystem::follower_playing(FollowerHandle h) const noexcept {
    if (!impl_->follower_pool.is_valid(h)) { return false; }
    return impl_->followers[h.index].playing;
}

FollowerResult PathSystem::update_follower(FollowerHandle h, float dt) noexcept {
    FollowerResult result{};
    if (!impl_->follower_pool.is_valid(h)) { return result; }

    FollowerRecord& rec = impl_->followers[h.index];
    if (!rec.playing) { return result; }
    if (!impl_->path_pool.is_valid(rec.path)) { return result; }

    const PathRecord& path_rec = impl_->paths[rec.path.index];
    const float total = path_rec.total_length;
    if (total <= 0.0f) { return result; }

    const float prev_dist = rec.current_distance;
    PathSample prev_sample = impl_->sample_at_distance(path_rec, prev_dist);

    float advance = rec.follower_desc.speed * dt * static_cast<float>(rec.direction);
    float new_dist = prev_dist + advance;

    // Check for passed events along the path
    // We look at all PathPoint markers between prev_dist and new_dist
    std::uint32_t passed_event = 0;
    {
        const auto& pts = path_rec.desc.points;
        float d_lo = prev_dist < new_dist ? prev_dist : new_dist;
        float d_hi = prev_dist < new_dist ? new_dist : prev_dist;
        for (const auto& pt : pts) {
            if (pt.event_id == 0) { continue; }
            float pt_dist = impl_->nearest_distance(path_rec, pt.position);
            if (pt_dist > d_lo && pt_dist <= d_hi) {
                passed_event = pt.event_id;
                break;
            }
        }
    }

    bool completed = false;
    switch (rec.follower_desc.loop_mode) {
        case PathLoopMode::Once: {
            if (new_dist >= total) {
                new_dist = total;
                completed = true;
                rec.playing = false;
            } else if (new_dist < 0.0f) {
                new_dist = 0.0f;
                completed = true;
                rec.playing = false;
            }
            break;
        }
        case PathLoopMode::Loop: {
            if (total > 0.0f) {
                // wrap
                while (new_dist >= total) { new_dist -= total; }
                while (new_dist < 0.0f)   { new_dist += total; }
            }
            break;
        }
        case PathLoopMode::PingPong: {
            if (new_dist >= total) {
                new_dist = total - (new_dist - total);
                if (new_dist < 0.0f) { new_dist = 0.0f; }
                rec.direction = -1;
                completed = true;
            } else if (new_dist < 0.0f) {
                new_dist = -new_dist;
                if (new_dist > total) { new_dist = total; }
                rec.direction = 1;
                completed = true;
            }
            break;
        }
    }

    rec.current_distance = new_dist;

    PathSample new_sample = impl_->sample_at_distance(path_rec, new_dist);

    result.displacement = new_sample.position - prev_sample.position;
    result.sample = new_sample;
    result.completed = completed;
    result.passed_event_id = passed_event;

    return result;
}

}  // namespace mgl3d
