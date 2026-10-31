#include "crate_obstacle_system.hpp"
#include "crate_digit_glyphs.hpp"

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>

namespace {
constexpr float k_hero_half_x = 0.30f;
constexpr float k_ground_probe_offset = k_hero_half_x * 0.70f;
constexpr float k_probe_edge_tol = 0.015f;
constexpr float k_land_tol = 0.05f;
constexpr float k_step_tol = 0.02f;
constexpr float k_min_spacing_hero = 1.0f;
constexpr float k_max_spacing_hero = 3.8f;
constexpr float k_marker_face_offset = 0.525f;
constexpr float k_marker_face_width = 0.50f;
constexpr float k_marker_face_height = 0.54f;

struct CrateTypeSpec {
    int label;
    float height_scale;
};

constexpr float k_crate_top_footprint_scale = 1.48f;

constexpr std::array<CrateTypeSpec, 4> k_crate_types{{
    {1, 0.25f},  // knee high
    {2, 0.50f},  // hip high
    {3, 0.75f},  // chest high
    {4, 1.00f},  // full hero height
}};

void draw_edges(RenderSystem& renderer, const Vec3 (&corners)[8], Color color) {
    const int edges[12][2] = {
        {0,1},{1,2},{2,3},{3,0},
        {4,5},{5,6},{6,7},{7,4},
        {0,4},{1,5},{2,6},{3,7},
    };
    for (const auto& edge : edges) {
        renderer.submit_debug_line(corners[edge[0]], corners[edge[1]], color);
    }
}

void draw_vector(RenderSystem& renderer, Vec3 start, Vec3 end, Color color) {
    renderer.submit_debug_line(start, end, color);

    const Vec3 v = end - start;
    const float len = v.length();
    if (len <= 1e-5f) { return; }

    const Vec3 dir = v / len;
    Vec3 side = std::abs(dot(dir, Vec3::up())) > 0.85f
        ? Vec3::right()
        : normalize(cross(dir, Vec3::up()));
    if (side.length() <= 1e-5f) { side = Vec3::right(); }

    const float head_len = std::min(0.10f, len * 0.25f);
    const Vec3 base = end - dir * head_len;
    renderer.submit_debug_line(end, base + side * (head_len * 0.45f), color);
    renderer.submit_debug_line(end, base - side * (head_len * 0.45f), color);
}

void push_marker_vertex(MeshDesc& md, Vec3 p, Vec2 uv) {
    const float v[5] = {p.x, p.y, p.z, uv.x, uv.y};
    md.vertex_data.insert(md.vertex_data.end(), v, v + 5);
    ++md.vertex_count;
}

void push_marker_rect(MeshDesc& md, float x0, float y0, float x1, float y1) {
    const std::uint32_t base = md.vertex_count;
    push_marker_vertex(md, {x0, y0, 0.0f}, {0.0f, 0.0f});
    push_marker_vertex(md, {x1, y0, 0.0f}, {1.0f, 0.0f});
    push_marker_vertex(md, {x1, y1, 0.0f}, {1.0f, 1.0f});
    push_marker_vertex(md, {x0, y1, 0.0f}, {0.0f, 1.0f});
    md.indices.insert(md.indices.end(), {
        base + 0U, base + 1U, base + 2U,
        base + 0U, base + 2U, base + 3U,
    });
}

[[nodiscard]] Mat4 crate_marker_face_transform(int face) noexcept {
    const Mat4 marker_scale = make_scale({k_marker_face_width, k_marker_face_height, 1.0f});
    switch (face) {
    case 0:
        return make_translation({0.0f, 0.0f, k_marker_face_offset}) * marker_scale;
    case 1:
        return make_translation({0.0f, 0.0f, -k_marker_face_offset})
             * make_rotation_y(k_pi)
             * marker_scale;
    case 2:
        return make_translation({k_marker_face_offset, 0.0f, 0.0f})
             * make_rotation_y(k_half_pi)
             * marker_scale;
    default:
        return make_translation({-k_marker_face_offset, 0.0f, 0.0f})
             * make_rotation_y(-k_half_pi)
             * marker_scale;
    }
}
}  // namespace

void CrateObstacleSystem::setup(const SceneManifest& manifest,
                                int controlled_entity_idx,
                                EngineServices& services) {
    clear();
    if (!manifest.spawn_crates) { return; }

    if (!mesh_.is_valid()) {
        MeshInfo info;
        (void)services.render().create_mesh(make_unit_cube(), mesh_, info);
    }
    ensure_crate_materials(services);
    ensure_marker_resources(services);
    if (!mesh_.is_valid()) { return; }

    hero_height_ = 1.75f;
    if (controlled_entity_idx >= 0) {
        const auto& hero = manifest.entities[static_cast<std::size_t>(controlled_entity_idx)];
        if (const ModelResource* res = services.assets().model(hero.model_handle)) {
            float ymin = std::numeric_limits<float>::max();
            float ymax = std::numeric_limits<float>::lowest();
            for (const auto& prim : res->primitives) {
                ymin = std::min(ymin, prim.bounds.min.y);
                ymax = std::max(ymax, prim.bounds.max.y);
            }
            if (ymax > ymin) { hero_height_ = ymax - ymin; }
        }
    }

    enabled_ = true;
    std::fprintf(stdout, "[ShowcaseApp] Crates enabled (hero height %.2f, types %.2f/%.2f/%.2f/%.2f)\n",
                 hero_height_,
                 k_crate_types[0].height_scale * hero_height_,
                 k_crate_types[1].height_scale * hero_height_,
                 k_crate_types[2].height_scale * hero_height_,
                 k_crate_types[3].height_scale * hero_height_);
}

void CrateObstacleSystem::clear() noexcept {
    crates_.clear();
    enabled_ = false;
    blocked_ = false;
}

void CrateObstacleSystem::set_tile_metrics(float center_x, float length) noexcept {
    tile_center_x_ = center_x;
    tile_length_ = length;
}

void CrateObstacleSystem::regenerate_tiles(int first_tile, float first_offset,
                                           int second_tile, float second_offset) {
    if (!enabled_) { return; }
    crates_.clear();
    generate_tile(first_tile, first_offset);
    generate_tile(second_tile, second_offset);
}

bool CrateObstacleSystem::blocks_at(float x, float feet_y) const {
    for (const Crate& c : crates_) {
        const float top = c.world_bounds.max.y;
        if (std::abs(x - c.center_x) < (k_hero_half_x + c.half_x)
                && feet_y < top - k_step_tol) {
            return true;
        }
    }
    return false;
}

CrateObstacleSystem::ActorCollisionCorrection
CrateObstacleSystem::resolve_actor_blocking_x(float x,
                                              float feet_y,
                                              int facing_direction,
                                              float extra_half_x) const {
    ActorCollisionCorrection out;
    out.x = x;
    if (!enabled_) { return out; }

    const float facing = facing_direction < 0 ? -1.0f : 1.0f;
    const float extra = std::max(0.0f, extra_half_x);
    for (int pass = 0; pass < 3; ++pass) {
        bool changed = false;
        for (const Crate& c : crates_) {
            const float top = c.world_bounds.max.y;
            if (feet_y >= top - k_step_tol) { continue; }

            const float min_sep = k_hero_half_x + extra + c.half_x;
            const float dx = out.x - c.center_x;
            if (std::abs(dx) >= min_sep) { continue; }

            const float side = std::abs(dx) > 1e-4f
                ? (dx < 0.0f ? -1.0f : 1.0f)
                : -facing;
            out.x = c.center_x + side * (min_sep + k_probe_edge_tol);
            out.corrected = true;
            out.blocked = true;
            changed = true;
        }
        if (!changed) { break; }
    }
    return out;
}

CrateObstacleSystem::ActorCollisionCorrection
CrateObstacleSystem::resolve_actor_bounds_x(const Aabb& actor_bounds,
                                            float actor_x,
                                            float feet_y,
                                            int facing_direction) const {
    ActorCollisionCorrection out;
    out.x = actor_x;
    if (!enabled_ || !actor_bounds.is_valid()) { return out; }

    Aabb bounds = actor_bounds;
    const float facing = facing_direction < 0 ? -1.0f : 1.0f;
    for (int pass = 0; pass < 3; ++pass) {
        bool changed = false;
        for (const Crate& c : crates_) {
            const float top = c.world_bounds.max.y;
            if (feet_y >= top - k_step_tol) { continue; }
            if (!bounds.overlaps(c.world_bounds)) { continue; }

            const float side = std::abs(out.x - c.center_x) > 1e-4f
                ? (out.x < c.center_x ? -1.0f : 1.0f)
                : -facing;
            const float dx = side < 0.0f
                ? c.world_bounds.min.x - bounds.max.x - k_probe_edge_tol
                : c.world_bounds.max.x - bounds.min.x + k_probe_edge_tol;

            out.x += dx;
            bounds.min.x += dx;
            bounds.max.x += dx;
            out.corrected = true;
            out.blocked = true;
            changed = true;
        }
        if (!changed) { break; }
    }
    return out;
}

CrateObstacleSystem::GroundProbeSet
CrateObstacleSystem::ground_probes_at(float x,
                                      int facing_direction,
                                      float feet_y) const {
    const float dir = facing_direction < 0 ? -1.0f : 1.0f;
    GroundProbeSet probes;
    probes.rear_ground = point_ground_at(x - dir * k_ground_probe_offset, feet_y);
    probes.center_ground = point_ground_at(x, feet_y);
    probes.front_ground = point_ground_at(x + dir * k_ground_probe_offset, feet_y);
    probes.support_ground = std::max(
        probes.center_ground, std::max(probes.front_ground, probes.rear_ground));
    probes.leading_ground = probes.front_ground;
    return probes;
}

float CrateObstacleSystem::ground_at(float x, float feet_y) const {
    return ground_probes_at(x, 1, feet_y).support_ground;
}

float CrateObstacleSystem::landing_ground_at(float x,
                                             float previous_feet_y,
                                             float next_feet_y) const {
    if (next_feet_y > previous_feet_y) { return 0.0f; }

    float ground = 0.0f;
    ground = std::max(ground,
        point_landing_ground_at(x - k_ground_probe_offset, previous_feet_y, next_feet_y));
    ground = std::max(ground,
        point_landing_ground_at(x, previous_feet_y, next_feet_y));
    ground = std::max(ground,
        point_landing_ground_at(x + k_ground_probe_offset, previous_feet_y, next_feet_y));
    return ground;
}

float CrateObstacleSystem::point_ground_at(float x, float feet_y) const {
    float ground = 0.0f;
    for (const Crate& c : crates_) {
        const float top = c.world_bounds.max.y;
        if (std::abs(x - c.center_x) <= c.half_x + k_probe_edge_tol
                && feet_y >= top - k_land_tol) {
            ground = std::max(ground, top);
        }
    }
    return ground;
}

float CrateObstacleSystem::point_landing_ground_at(float x,
                                                   float previous_feet_y,
                                                   float next_feet_y) const {
    float ground = 0.0f;
    for (const Crate& c : crates_) {
        const float top = c.world_bounds.max.y;
        if (std::abs(x - c.center_x) <= c.half_x + k_probe_edge_tol
                && previous_feet_y >= top - k_land_tol
                && next_feet_y <= top + k_land_tol) {
            ground = std::max(ground, top);
        }
    }
    return ground;
}

void CrateObstacleSystem::submit(std::vector<RenderSubmission>& submissions) const {
    if (!mesh_.is_valid()) { return; }
    for (const Crate& c : crates_) {
        RenderSubmission sub;
        sub.mesh = mesh_;
        sub.material = c.surface == SurfaceKind::Wood
            ? wood_material_
            : concrete_material_;
        sub.transform = c.transform;
        sub.world_bounds = c.world_bounds;
        sub.visible = true;
        sub.casts_shadow = true;
        sub.overrides.tint = Color::white();
        submissions.push_back(std::move(sub));

        const std::size_t marker_index = static_cast<std::size_t>(
            std::clamp(c.type_label, 1, 4) - 1);
        if (!marker_mesh_.is_valid() || !marker_materials_[marker_index].is_valid()) {
            continue;
        }

        for (int face = 0; face < 4; ++face) {
            RenderSubmission marker;
            marker.mesh = marker_mesh_;
            marker.material = marker_materials_[marker_index];
            marker.transform = c.transform * crate_marker_face_transform(face);
            marker.world_bounds = c.world_bounds.expanded(0.04f);
            marker.visible = true;
            marker.casts_shadow = false;
            marker.overrides.tint = Color::white();
            submissions.push_back(std::move(marker));
        }
    }
}

void CrateObstacleSystem::draw_debug(RenderSystem& renderer, Color color) const {
    const Vec3 local[8] = {
        {-0.5f, -0.5f, -0.5f}, { 0.5f, -0.5f, -0.5f},
        { 0.5f, -0.5f,  0.5f}, {-0.5f, -0.5f,  0.5f},
        {-0.5f,  0.5f, -0.5f}, { 0.5f,  0.5f, -0.5f},
        { 0.5f,  0.5f,  0.5f}, {-0.5f,  0.5f,  0.5f},
    };

    for (const Crate& c : crates_) {
        Vec3 corners[8]{};
        for (int i = 0; i < 8; ++i) {
            corners[i] = transform_point(c.transform, local[i]);
        }
        draw_edges(renderer, corners, color);
    }
}

void CrateObstacleSystem::draw_obstacle_test_vectors(RenderSystem& renderer,
                                                     Vec3 hero_position,
                                                     int facing_direction,
                                                     float hero_height) const {
    if (!enabled_) { return; }

    const float length = std::max(0.01f, hero_height * 0.5f);
    const float dir = facing_direction < 0 ? -1.0f : 1.0f;
    const float probe_offsets[3] = {
        -dir * k_ground_probe_offset,
        0.0f,
        dir * k_ground_probe_offset,
    };

    constexpr Color k_rear_probe = {0.10f, 0.75f, 1.00f, 1.0f};
    constexpr Color k_center_probe = {0.45f, 1.00f, 0.35f, 1.0f};
    constexpr Color k_front_probe = {1.00f, 0.95f, 0.20f, 1.0f};
    const Color probe_colors[3] = {k_rear_probe, k_center_probe, k_front_probe};

    for (int i = 0; i < 3; ++i) {
        const float x = hero_position.x + probe_offsets[i];
        const Vec3 start{x, hero_position.y + length, hero_position.z};
        const Vec3 end{x, hero_position.y, hero_position.z};
        draw_vector(renderer, start, end, probe_colors[i]);
    }

    constexpr Color k_forward_probe = {1.00f, 0.30f, 0.12f, 1.0f};
    const Vec3 forward_start{
        hero_position.x,
        hero_position.y + length * 0.5f,
        hero_position.z
    };
    const Vec3 forward_end = forward_start + Vec3{dir * length, 0.0f, 0.0f};
    draw_vector(renderer, forward_start, forward_end, k_forward_probe);
}

void CrateObstacleSystem::generate_tile(int tile_index, float offset) {
    if (tile_length_ <= 0.0f) { return; }

    const float H = hero_height_;
    const float clearance = std::max(1.0f, H);
    const float min_footprint = 0.30f * H;
    const float max_footprint = 0.58f * H;

    std::mt19937 rng(static_cast<unsigned>(tile_index) * 2654435761u + 12345u);
    std::uniform_real_distribution<float> u01(0.0f, 1.0f);
    std::uniform_int_distribution<int> type_dist(
        0, static_cast<int>(k_crate_types.size()) - 1);
    std::bernoulli_distribution wood_dist(0.5);

    const float seg_center = tile_center_x_ + offset;
    const float half_span = tile_length_ * 0.5f - 0.6f;
    for (float x = seg_center - half_span; x < seg_center + half_span; ) {
        x += H * (k_min_spacing_hero + u01(rng) * (k_max_spacing_hero - k_min_spacing_hero));
        if (x >= seg_center + half_span) { break; }
        if (std::abs(x) < clearance) { continue; }

        const CrateTypeSpec& type = k_crate_types[static_cast<std::size_t>(type_dist(rng))];
        const float wx = (min_footprint + u01(rng) * (max_footprint - min_footprint))
                       * k_crate_top_footprint_scale;
        const float wz = (min_footprint + u01(rng) * (max_footprint - min_footprint))
                       * k_crate_top_footprint_scale;
        const float h = type.height_scale * H;
        const float th = u01(rng) * k_two_pi;
        const SurfaceKind surface = wood_dist(rng)
            ? SurfaceKind::Wood
            : SurfaceKind::Concrete;
        add_crate(x, wx, h, wz, th, type.label, surface);
    }
}

void CrateObstacleSystem::ensure_crate_materials(EngineServices& services) {
    if (concrete_material_.is_valid() && wood_material_.is_valid()) { return; }

    RenderSystem& render = services.render();
    auto ensure_material = [&](Color base_color,
                               float roughness,
                               MaterialHandle& base,
                               MaterialInstanceHandle& instance) {
        if (instance.is_valid()) { return; }
        MaterialDesc md;
        md.package = render.find_package_by_name("mgl3d.standard");
        md.parameters.push_back(MaterialParamBinding{
            "u_base_color_factor",
            ShaderParamValue::make_color(base_color)
        });
        md.parameters.push_back(MaterialParamBinding{
            "u_metallic_factor",
            ShaderParamValue::make_scalar(0.0f)
        });
        md.parameters.push_back(MaterialParamBinding{
            "u_roughness_factor",
            ShaderParamValue::make_scalar(roughness)
        });
        if (!base.is_valid() && (!md.package.is_valid() || !render.create_material(md, base))) {
            instance = services.assets().fallback_material_instance();
            return;
        }

        MaterialInstanceDesc mid;
        mid.base = base;
        if (!render.create_material_instance(mid, instance)) {
            instance = services.assets().fallback_material_instance();
        }
    };

    ensure_material(Color{0.42f, 0.42f, 0.42f, 1.0f},
                    1.0f,
                    concrete_material_base_,
                    concrete_material_);
    ensure_material(Color{0.82f, 0.58f, 0.23f, 1.0f},
                    0.94f,   // near-matte wood: keeps specular highlights subdued
                    wood_material_base_,
                    wood_material_);
}

void CrateObstacleSystem::ensure_marker_resources(EngineServices& services) {
    RenderSystem& render = services.render();
    if (!marker_mesh_.is_valid()) {
        MeshInfo info;
        (void)render.create_mesh(make_marker_quad_mesh(), marker_mesh_, info);
    }

    for (std::size_t i = 0; i < digit_textures_.size(); ++i) {
        if (digit_textures_[i].is_valid()) { continue; }
        TextureDesc texture = make_digit_marker_texture(static_cast<int>(i) + 1);
        (void)render.create_texture(texture, digit_textures_[i]);
    }

    if (!marker_material_base_.is_valid()) {
        MaterialDesc md;
        md.package = render.find_package_by_name("mgl3d.unlit");
        md.override_pipeline = true;
        md.pipeline.unlit = true;
        md.pipeline.queue = RenderQueueId::Masked;
        md.pipeline.alpha_mode = AlphaMode::Mask;
        md.pipeline.cull = CullMode::None;
        md.parameters.push_back(MaterialParamBinding{
            "u_base_color_factor",
            ShaderParamValue::make_color(Color::white())
        });
        md.parameters.push_back(MaterialParamBinding{
            "u_alpha_mode",
            ShaderParamValue::make_int(1)
        });
        md.parameters.push_back(MaterialParamBinding{
            "u_alpha_cutoff",
            ShaderParamValue::make_scalar(0.5f)
        });
        if (!md.package.is_valid() || !render.create_material(md, marker_material_base_)) {
            marker_materials_ = {};
            return;
        }
    }

    for (std::size_t i = 0; i < marker_materials_.size(); ++i) {
        if (marker_materials_[i].is_valid() || !digit_textures_[i].is_valid()) {
            continue;
        }
        MaterialInstanceDesc mid;
        mid.base = marker_material_base_;
        mid.texture_overrides.push_back(MaterialTextureBinding{
            "u_base_color_tex",
            digit_textures_[i]
        });
        if (!render.create_material_instance(mid, marker_materials_[i])) {
            marker_materials_[i] = {};
        }
    }
}

void CrateObstacleSystem::add_crate(float cx,
                                    float wx,
                                    float h,
                                    float wz,
                                    float theta,
                                    int type_label,
                                    SurfaceKind surface) {
    Crate c;
    const Mat4 model = make_translation({cx, h * 0.5f, 0.0f})
                     * make_rotation_y(theta)
                     * make_scale({wx, h, wz});
    c.transform = model;
    c.surface = surface;
    c.type_label = type_label;
    c.center_x = cx;

    const float ct = std::abs(std::cos(theta));
    const float st = std::abs(std::sin(theta));
    c.half_x = (wx * 0.5f) * ct + (wz * 0.5f) * st;
    c.half_z = (wx * 0.5f) * st + (wz * 0.5f) * ct;
    c.world_bounds = Aabb{{cx - c.half_x, 0.0f, -c.half_z},
                          {cx + c.half_x, h,    c.half_z}};
    crates_.push_back(c);
}

MeshDesc CrateObstacleSystem::make_unit_cube() const {
    struct Face { Vec3 n; Vec3 t; };
    const Face faces[6] = {
        {{ 1, 0, 0}, {0, 0,-1}}, {{-1, 0, 0}, {0, 0, 1}},
        {{ 0, 1, 0}, {1, 0, 0}}, {{ 0,-1, 0}, {1, 0, 0}},
        {{ 0, 0, 1}, {1, 0, 0}}, {{ 0, 0,-1}, {-1,0, 0}},
    };

    MeshDesc md;
    md.topology = PrimitiveTopology::Triangles;
    md.layout.attributes = {
        {VertexSemantic::Position,  0}, {VertexSemantic::Normal,    1},
        {VertexSemantic::Tangent,   2}, {VertexSemantic::TexCoord0, 3},
    };
    md.layout.stride_floats = 12;
    md.vertex_count = 24;
    const float uv[4][2] = {{0,0},{1,0},{1,1},{0,1}};
    for (int f = 0; f < 6; ++f) {
        const Vec3 n = faces[f].n;
        const Vec3 t = faces[f].t;
        const Vec3 b = cross(n, t);
        const Vec3 c = n * 0.5f;
        const Vec3 corner[4] = {
            c - t * 0.5f - b * 0.5f, c + t * 0.5f - b * 0.5f,
            c + t * 0.5f + b * 0.5f, c - t * 0.5f + b * 0.5f,
        };
        for (int k = 0; k < 4; ++k) {
            const Vec3 p = corner[k];
            const float v[12] = { p.x, p.y, p.z, n.x, n.y, n.z,
                                  t.x, t.y, t.z, 1.0f, uv[k][0], uv[k][1] };
            md.vertex_data.insert(md.vertex_data.end(), v, v + 12);
        }
        const std::uint32_t base = static_cast<std::uint32_t>(f * 4);
        const std::uint32_t idx[6] = {base, base+1, base+2, base, base+2, base+3};
        md.indices.insert(md.indices.end(), idx, idx + 6);
    }
    md.bounds = Aabb{{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}};
    return md;
}

MeshDesc CrateObstacleSystem::make_marker_quad_mesh() const {
    MeshDesc md;
    md.topology = PrimitiveTopology::Triangles;
    md.layout.attributes = {
        {VertexSemantic::Position,  0},
        {VertexSemantic::TexCoord0, 3},
    };
    md.layout.stride_floats = 5;

    push_marker_rect(md, -0.5f, -0.5f, 0.5f, 0.5f);
    md.bounds = Aabb{{-0.5f, -0.5f, -0.01f}, {0.5f, 0.5f, 0.01f}};
    return md;
}

TextureDesc CrateObstacleSystem::make_digit_marker_texture(int digit) const {
    // The crate marker is a hi-res Japanese kanji numeral (一 二 三 四) baked from
    // a font into an embedded alpha glyph, expanded to dark ink over transparent.
    // Same path on every platform (native and WebGL2).
    const std::size_t gi = static_cast<std::size_t>(std::clamp(digit, 1, 4) - 1);
    const auto& glyph = k_crate_digit_glyphs[gi];
    const int k_size = k_crate_glyph_size;

    TextureDesc td;
    td.width = k_size;
    td.height = k_size;
    td.format = TextureFormat::RGBA8;
    td.generate_mips = true;
    td.srgb = true;
    td.pixels.assign(static_cast<std::size_t>(k_size * k_size * 4), 0U);

    // The glyph is stored top-down (row 0 = top), but the marker samples with the
    // texture origin at the bottom, so copy rows flipped vertically — otherwise
    // the numerals render upside down.
    for (int y = 0; y < k_size; ++y) {
        const int src_row = (k_size - 1 - y) * k_size;
        const int dst_row = y * k_size;
        for (int x = 0; x < k_size; ++x) {
            const std::size_t idx = static_cast<std::size_t>((dst_row + x) * 4);
            td.pixels[idx + 0] = 6U;
            td.pixels[idx + 1] = 6U;
            td.pixels[idx + 2] = 6U;
            td.pixels[idx + 3] = glyph[static_cast<std::size_t>(src_row + x)];
        }
    }

    return td;
}
