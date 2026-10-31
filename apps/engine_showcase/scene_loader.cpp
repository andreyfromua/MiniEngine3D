// ============================================================
// scene_loader.cpp — implementation of SceneLoader
// ============================================================

#include "scene_loader.hpp"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// ============================================================
// Minimal JSON scanner — private to this translation unit.
//
// All functions take const char* p pointing into a buffer
// whose lifetime outlasts the call, and return a pointer
// advanced past whatever was consumed.  nullptr is never
// returned; the empty string pointer "" indicates end-of-input.
// ============================================================

static const char* jskip_ws(const char* p) {
    while (*p && (unsigned char)*p <= ' ') ++p;
    return p;
}

// Skip a quoted string starting at '"'. Returns pointer past closing '"'.
static const char* jskip_str(const char* p) {
    if (*p != '"') return p;
    ++p;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) ++p;
        ++p;
    }
    return *p ? p + 1 : p;
}

// Read a quoted string starting at '"'. Returns pointer past closing '"'.
static const char* jread_str(const char* p, std::string& out) {
    out.clear();
    if (*p != '"') return p;
    ++p;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) {
            ++p;
            switch (*p) {
                case 'n':  out += '\n'; break;
                case 't':  out += '\t'; break;
                case 'r':  out += '\r'; break;
                case '\\': out += '\\'; break;
                case '"':  out += '"';  break;
                case '/':  out += '/';  break;
                default:   out += *p;   break;
            }
        } else {
            out += *p;
        }
        ++p;
    }
    return *p ? p + 1 : p;
}

// Skip any JSON value (string, number, bool, null, object, array).
// Returns pointer past the value.
static const char* jskip_val(const char* p) {
    p = jskip_ws(p);
    if (!*p) return p;
    if (*p == '"') return jskip_str(p);
    if (*p == '{') {
        ++p;
        while (true) {
            p = jskip_ws(p);
            if (*p == '}' || !*p) { if (*p) ++p; break; }
            p = jskip_str(p);        // key
            p = jskip_ws(p);
            if (*p == ':') ++p;
            p = jskip_val(p);        // value
            p = jskip_ws(p);
            if (*p == ',') ++p;
        }
        return p;
    }
    if (*p == '[') {
        ++p;
        while (true) {
            p = jskip_ws(p);
            if (*p == ']' || !*p) { if (*p) ++p; break; }
            p = jskip_val(p);
            p = jskip_ws(p);
            if (*p == ',') ++p;
        }
        return p;
    }
    // number, bool, null — scan until delimiter
    while (*p && *p != ',' && *p != '}' && *p != ']' && (unsigned char)*p > ' ') ++p;
    return p;
}

// Locate an object/array value's content range.
// p must point to '{' or '['.
// Sets *cs/*ce to the range INSIDE the delimiters.
// Returns pointer past the closing delimiter.
static const char* jblock_bounds(const char* p, const char** cs, const char** ce) {
    *cs = *ce = p;
    if (*p != '{' && *p != '[') return p;
    *cs = ++p;
    int depth = 1;
    while (*p && depth > 0) {
        if (*p == '"') { p = jskip_str(p); continue; }
        if (*p == '{' || *p == '[') ++depth;
        else if (*p == '}' || *p == ']') {
            if (--depth == 0) { *ce = p; return p + 1; }
        }
        ++p;
    }
    *ce = p;
    return p;
}

// Find "key": within [p, end).
// Returns pointer to the value (whitespace-skipped after ':'), or nullptr.
static const char* jfind(const char* p, const char* end, const char* key) {
    while (p < end && *p) {
        p = jskip_ws(p);
        if (p >= end || !*p || *p == '}' || *p == ']') break;
        if (*p != '"') break;
        std::string k;
        p = jread_str(p, k);
        p = jskip_ws(p);
        if (p >= end || *p != ':') break;
        ++p;
        p = jskip_ws(p);
        if (k == key) return p;
        p = jskip_val(p);
        p = jskip_ws(p);
        if (*p == ',') ++p;
    }
    return nullptr;
}

// Read a float value from p. Returns pointer past value.
static const char* jread_float(const char* p, float& out) {
    char* end;
    out = std::strtof(p, &end);
    return (end != p) ? end : p;
}

// Read a bool (true/false) from p. Returns pointer past value.
static const char* jread_bool(const char* p, bool& out) {
    if (std::strncmp(p, "true",  4) == 0) { out = true;  return p + 4; }
    if (std::strncmp(p, "false", 5) == 0) { out = false; return p + 5; }
    out = false;
    return p;
}

// Read an int from p. Returns pointer past value.
static const char* jread_int(const char* p, int& out) {
    char* end;
    out = static_cast<int>(std::strtol(p, &end, 10));
    return (end != p) ? end : p;
}

// Read a [x, y, z] array into out[3]. Returns pointer past ']'.
static const char* jread_vec3(const char* p, float out[3]) {
    if (*p != '[') return p;
    ++p;
    for (int i = 0; i < 3; ++i) {
        p = jskip_ws(p);
        char* end;
        float v = std::strtof(p, &end);
        if (end != p) { out[i] = v; p = end; }
        p = jskip_ws(p);
        if (*p == ',') ++p;
    }
    p = jskip_ws(p);
    if (*p == ']') ++p;
    return p;
}

// ============================================================
// Path utilities (Bezier import from scene_paths.json)
// ============================================================

// Blender world space (+Y forward, +Z up) → engine space (+Y up, +Z toward viewer).
static Vec3 blender_to_engine(float bx, float by, float bz) {
    return Vec3{bx, bz, -by};
}

// Load a named Bezier path from a scene_paths.json file.
static PathHandle load_bezier_path(const std::string& file_path,
                                    const std::string& attribute,
                                    EngineServices& services)
{
    std::ifstream f(file_path);
    if (!f.is_open()) {
        std::fprintf(stderr, "[SceneLoader] Cannot open path file: %s\n", file_path.c_str());
        return {};
    }
    std::string text((std::istreambuf_iterator<char>(f)),
                      std::istreambuf_iterator<char>());

    // Find the named entry
    const std::string name_needle = "\"" + attribute + "\"";
    const char* entry = std::strstr(text.c_str(), name_needle.c_str());
    if (!entry) {
        std::fprintf(stderr, "[SceneLoader] Attribute '%s' not found in %s\n",
            attribute.c_str(), file_path.c_str());
        return {};
    }

    // Read closed flag
    bool closed = false;
    const char* closed_key = std::strstr(entry, "\"closed\"");
    if (closed_key) {
        const char* v = closed_key + std::strlen("\"closed\"");
        v = jskip_ws(v);
        if (*v == ':') { ++v; v = jskip_ws(v); }
        jread_bool(v, closed);
    }

    // Find the "points" array
    const char* pts_key = std::strstr(entry, "\"points\"");
    if (!pts_key) return {};
    const char* arr = std::strchr(pts_key, '[');
    if (!arr) return {};

    struct BezierAnchor { Vec3 co, handle_left, handle_right; };
    std::vector<BezierAnchor> anchors;

    const char* q = arr + 1;
    while (true) {
        q = jskip_ws(q);
        if (!*q || *q == ']') break;
        if (*q != '{') break;

        // Get object bounds
        const char *os, *oe;
        const char* after = jblock_bounds(q, &os, &oe);

        float co[3]{}, hl[3]{}, hr[3]{};
        const char* co_p = jfind(os, oe, "co");
        const char* hl_p = jfind(os, oe, "handle_left");
        const char* hr_p = jfind(os, oe, "handle_right");

        bool ok = co_p && hl_p && hr_p;
        if (ok) {
            jread_vec3(co_p, co);
            jread_vec3(hl_p, hl);
            jread_vec3(hr_p, hr);
        }

        if (!ok) { q = after; break; }

        BezierAnchor a;
        a.co           = blender_to_engine(co[0], co[1], co[2]);
        a.handle_left  = blender_to_engine(hl[0], hl[1], hl[2]);
        a.handle_right = blender_to_engine(hr[0], hr[1], hr[2]);
        anchors.push_back(a);

        q = jskip_ws(after);
        if (*q == ',') ++q;
    }

    if (anchors.empty()) {
        std::fprintf(stderr, "[SceneLoader] No anchors parsed for '%s'\n", attribute.c_str());
        return {};
    }

    // Build PathDesc — CubicBezier interleaved layout:
    // For N anchors the path_system reads segments as groups of 4 sharing endpoints:
    //   seg k uses pts[3k], pts[3k+1], pts[3k+2], pts[3k+3]
    // For N closed anchors we produce 3N+1 points:
    //   [A₀, R₀, L₁, A₁, R₁, L₂, …, Aₙ₋₁, Rₙ₋₁, L₀, A₀]
    // The repeated A₀ at the end closes the final Bezier segment.
    // segment_count = (3N+1 - 1) / 3 = N  ✓
    PathDesc pd;
    pd.type               = PathType::CubicBezier;
    pd.closed             = closed;
    pd.arc_length_samples = 256;
    const std::size_t n   = anchors.size();
    pd.points.reserve(3 * n + 1);
    for (std::size_t i = 0; i < n; ++i) {
        pd.points.push_back({ anchors[i].co });
        pd.points.push_back({ anchors[i].handle_right });
        pd.points.push_back({ anchors[(i + 1) % n].handle_left });
    }
    if (closed && n > 0) {
        pd.points.push_back({ anchors[0].co });
    }

    PathHandle ph = services.paths().register_path(std::move(pd));
    if (!services.paths().path_valid(ph)) {
        std::fprintf(stderr, "[SceneLoader] PathSystem rejected '%s'\n", attribute.c_str());
        return {};
    }
    std::fprintf(stdout, "[SceneLoader] Path '%s': %.1f m, %zu anchors\n",
        attribute.c_str(), services.paths().path_length(ph), n);
    return ph;
}

// ============================================================
// Filesystem helpers
// ============================================================

static std::string dir_of(const std::string& path) {
    auto pos = path.find_last_of("/\\");
    return pos != std::string::npos ? path.substr(0, pos + 1) : "";
}

static std::string resolve(const std::string& base, const std::string& rel) {
    // Relative asset paths are resolved against the manifest's own directory,
    // so a scene is self-contained and portable.  Absolute paths are used as-is.
    if (rel.empty()) return "";
    if (rel[0] == '/' || rel[0] == '\\') return rel;
    return base + rel;
}

// ============================================================
// Model file loader helper
// ============================================================

static ModelHandle load_model_file(const std::string& path, EngineServices& services) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f.is_open()) {
        std::fprintf(stderr, "[SceneLoader] Cannot open model: %s\n", path.c_str());
        return {};
    }
    const auto sz = f.tellg();
    f.seekg(0);
    std::vector<std::byte> bytes(static_cast<std::size_t>(sz));
    f.read(reinterpret_cast<char*>(bytes.data()), sz);
    if (!f) {
        std::fprintf(stderr, "[SceneLoader] Read error: %s\n", path.c_str());
        return {};
    }
    auto mh = services.assets().load_model_from_bytes(
        {bytes.data(), bytes.size()}, services.render());
    if (services.assets().model_state(mh) == AssetState::Failed) {
        std::fprintf(stderr, "[SceneLoader] Model load failed (%s): %s\n",
            services.assets().model_error(mh).c_str(), path.c_str());
        return {};
    }
    return mh;
}

// ============================================================
// Entity instantiation helper
// ============================================================

static SceneEntityInstance instantiate_entity(
    const std::string& name,
    ModelHandle         mh,
    const Vec3&         pos,
    EngineServices&     services)
{
    SceneEntityInstance inst;
    inst.name         = name;
    inst.model_handle = mh;

    const ModelResource* res = services.assets().model(mh);
    if (!res) return inst;

    auto& scene = services.scene();

    // Entity root — the scene-placement anchor for this logical entity.
    inst.entity_root = scene.create_entity();
    LocalTransform root_lt;
    root_lt.translation = pos;
    root_lt.rotation    = Quat::identity();
    root_lt.scale       = {1.0f, 1.0f, 1.0f};
    scene.set_local_transform(inst.entity_root, root_lt);

    // Create one EntityHandle per ModelNode.
    const std::size_t nc = res->nodes.size();
    inst.node_entities.resize(nc);
    for (std::size_t ni = 0; ni < nc; ++ni) {
        inst.node_entities[ni] = scene.create_entity();
    }

    // Wire model hierarchy; model-root nodes attach to entity_root.
    for (std::size_t ni = 0; ni < nc; ++ni) {
        const ModelNode& mn = res->nodes[ni];
        if (mn.parent_index >= 0
                && static_cast<std::size_t>(mn.parent_index) < nc) {
            scene.set_parent(inst.node_entities[ni],
                inst.node_entities[static_cast<std::size_t>(mn.parent_index)],
                ReparentPolicy::KeepLocalTransform);
        } else {
            scene.set_parent(inst.node_entities[ni],
                inst.entity_root,
                ReparentPolicy::KeepLocalTransform);
        }
        LocalTransform lt;
        lt.translation = mn.translation;
        lt.rotation    = mn.rotation;
        lt.scale       = mn.scale;
        scene.set_local_transform(inst.node_entities[ni], lt);
    }

    // Animator (skinned models only).
    inst.has_skin = !res->skins.empty();
    if (inst.has_skin) {
        inst.skeleton = services.animators().register_skeleton(res->skins[0]);
        inst.animator = services.animators().create_animator(inst.skeleton);
        for (const auto& clip : res->anim_clips) {
            inst.anim_clips.push_back(
                services.animators().register_anim_clip(clip, inst.skeleton));
            inst.anim_clip_names.push_back(clip.id.source_name);
        }
    }

    std::fprintf(stdout, "[SceneLoader] Entity '%s': %zu nodes%s\n",
        name.c_str(), nc, inst.has_skin ? ", skinned" : "");
    return inst;
}

// ============================================================
// read_embedded_lights — extract KHR_lights_punctual lights from
// the loaded models and resolve them into world space.
// ============================================================

static const char* light_type_name(ModelLight::Type t) {
    switch (t) {
        case ModelLight::Type::Directional: return "Directional";
        case ModelLight::Type::Point:       return "Point";
        case ModelLight::Type::Spot:        return "Spot";
    }
    return "Unknown";
}

static void read_embedded_lights(SceneManifest& m, EngineServices& services) {
    auto& scene  = services.scene();
    auto& assets = services.assets();

    // Ensure node world transforms are current before we sample them.
    scene.propagate_transforms();

    // For an infinite corridor the environment is instantiated as multiple
    // identical tiling segments; read the lights from only the FIRST segment so
    // we get one segment-relative base set (the app tiles copies at runtime).
    bool read_a_tile_segment = false;

    for (const auto& inst : m.entities) {
        const ModelResource* res = assets.model(inst.model_handle);
        if (!res || res->lights.empty()) { continue; }
        if (inst.tile_x) {
            if (read_a_tile_segment) { continue; }
            read_a_tile_segment = true;
        }

        for (const ModelLight& ml : res->lights) {
            ManifestLight out;
            out.type       = ml.type;
            out.color      = ml.color;
            out.intensity  = ml.intensity;
            out.range      = ml.range;
            out.inner_cone = ml.spot_inner_cone;
            out.outer_cone = ml.spot_outer_cone;
            out.name       = ml.id.source_name;

            // Resolve the light's world transform from its owning node.
            Mat4 world = Mat4::identity();
            if (ml.node_index >= 0
                    && static_cast<std::size_t>(ml.node_index) < inst.node_entities.size()
                    && scene.entity_valid(inst.node_entities[
                           static_cast<std::size_t>(ml.node_index)])) {
                world = scene.world_transform(
                    inst.node_entities[static_cast<std::size_t>(ml.node_index)]);
            }
            // Column-major: columns[3] = translation, columns[2] = local +Z axis.
            out.position  = {world.columns[3].x, world.columns[3].y, world.columns[3].z};
            out.direction = normalize(Vec3{-world.columns[2].x,
                                           -world.columns[2].y,
                                           -world.columns[2].z});

            // Capability: the renderer shades directional, spot, and point
            // lights (point = spot with a full 360-degree cone).
            out.engine_supported = true;

            std::fprintf(stdout,
                "[SceneLoader] Embedded light '%s' type=%s intensity=%.1f "
                "pos=(%.2f,%.2f,%.2f) — engine support: %s\n",
                out.name.empty() ? "(unnamed)" : out.name.c_str(),
                light_type_name(ml.type), out.intensity,
                out.position.x, out.position.y, out.position.z,
                out.engine_supported ? "YES" : "NO");

            m.embedded_lights.push_back(std::move(out));
        }
    }
}

// ============================================================
// SceneLoader::load
// ============================================================

SceneManifest SceneLoader::load(const std::string& manifest_path,
                                 EngineServices&    services)
{
    SceneManifest m;
    const std::string base = dir_of(manifest_path);

    // ---- Read file ----------------------------------------
    std::ifstream f(manifest_path);
    if (!f.is_open()) {
        m.error = "Cannot open manifest: " + manifest_path;
        std::fprintf(stderr, "[SceneLoader] %s\n", m.error.c_str());
        return m;
    }
    std::string text((std::istreambuf_iterator<char>(f)),
                      std::istreambuf_iterator<char>());
    f.close();

    const char* tp = text.c_str();
    tp = jskip_ws(tp);
    if (*tp != '{') {
        m.error = "Manifest is not a JSON object";
        return m;
    }
    const char *rs, *re;
    jblock_bounds(tp, &rs, &re);

    // ---- Particle sources (data-driven fire/smoke placement) ----
    {
        const char* psp = jfind(rs, re, "particle_sources");
        if (psp && *psp == '{') {
            const char *pss, *pse;
            jblock_bounds(psp, &pss, &pse);
            const char* vp;
            if ((vp = jfind(pss, pse, "at_spot_lights"))) {
                jread_bool(vp, m.particle_sources.at_spot_lights);
            }
            if ((vp = jfind(pss, pse, "fire")))  { jread_bool(vp, m.particle_sources.fire); }
            if ((vp = jfind(pss, pse, "smoke"))) { jread_bool(vp, m.particle_sources.smoke); }
        }
    }

    // ---- Infinite-corridor segment overlap (negative offset) ----
    {
        const char* sop = jfind(rs, re, "segment_overlap");
        if (sop) { jread_float(sop, m.segment_overlap); }
    }

    // ---- Procedural obstacle crates ----
    {
        const char* cp = jfind(rs, re, "crates");
        if (cp) { jread_bool(cp, m.spawn_crates); }
    }

    // ---- Assets -------------------------------------------
    const char* ap = jfind(rs, re, "assets");
    if (ap && *ap == '{') {
        const char *as, *ae;
        jblock_bounds(ap, &as, &ae);
        const char* q = as;
        while (q < ae && *q) {
            q = jskip_ws(q);
            if (q >= ae || *q == '}' || !*q) break;
            if (*q != '"') break;
            std::string aname, arel;
            q = jread_str(q, aname);
            q = jskip_ws(q);
            if (*q == ':') ++q;
            q = jskip_ws(q);
            q = jread_str(q, arel);
            q = jskip_ws(q);
            if (*q == ',') ++q;

            if (aname.empty() || arel.empty()) continue;
            const std::string full = resolve(base, arel);
            ModelHandle mh = load_model_file(full, services);
            if (mh.is_valid()) {
                m.assets[aname] = mh;
                std::fprintf(stdout, "[SceneLoader] Asset '%s' loaded\n", aname.c_str());
            }
        }
    }

    // ---- Lights -------------------------------------------
    const char* lp = jfind(rs, re, "lights");
    if (lp && *lp == '{') {
        const char *ls, *le;
        jblock_bounds(lp, &ls, &le);

        const char* dp = jfind(ls, le, "directional");
        if (dp && *dp == '{') {
            const char *ds, *de;
            jblock_bounds(dp, &ds, &de);
            float dir[3]{-0.5f, -1.0f, -0.7f}, col[3]{1,1,1}, intensity = 2.2f;
            const char* vp;
            if ((vp = jfind(ds, de, "direction"))) jread_vec3(vp, dir);
            if ((vp = jfind(ds, de, "color")))     jread_vec3(vp, col);
            if ((vp = jfind(ds, de, "intensity"))) jread_float(vp, intensity);
            m.dir_light.direction = {dir[0], dir[1], dir[2]};
            m.dir_light.color     = {col[0], col[1], col[2], 1.0f};
            m.dir_light.intensity = intensity;
            m.has_lights = true;
        }

        const char* ambp = jfind(ls, le, "ambient");
        if (ambp && *ambp == '{') {
            const char *as2, *ae2;
            jblock_bounds(ambp, &as2, &ae2);
            float col[3]{0.4f, 0.5f, 0.7f}, intensity = 0.25f;
            const char* vp;
            if ((vp = jfind(as2, ae2, "color")))     jread_vec3(vp, col);
            if ((vp = jfind(as2, ae2, "intensity"))) jread_float(vp, intensity);
            m.amb_light.color     = {col[0], col[1], col[2], 1.0f};
            m.amb_light.intensity = intensity;
        }

        const char* shp = jfind(ls, le, "shadows");
        if (shp && *shp == '{') {
            const char *ss2, *se2;
            jblock_bounds(shp, &ss2, &se2);
            const char* vp;
            m.shadow = ShadowVolumeSettings{};  // start from engine defaults
            if ((vp = jfind(ss2, se2, "enabled"))) { jread_bool(vp, m.shadow.enabled); }
            if ((vp = jfind(ss2, se2, "method"))) {
                std::string method;
                jread_str(vp, method);
                if (method == "planar" || method == "planar_projected") {
                    m.shadow.method = ShadowMethod::PlanarProjected;
                } else if (method == "shadowmap" || method == "shadow_map") {
                    m.shadow.method = ShadowMethod::ShadowMap;
                } else {
                    m.shadow.method = ShadowMethod::StencilVolumes;
                }
            }
            if ((vp = jfind(ss2, se2, "opacity"))) { jread_float(vp, m.shadow.opacity); }
            if ((vp = jfind(ss2, se2, "extrusion_distance"))) {
                jread_float(vp, m.shadow.extrusion_distance);
            }
            int spot_shadows = static_cast<int>(m.shadow.max_shadowed_spot_lights);
            if ((vp = jfind(ss2, se2, "spot_shadow_lights"))) {
                jread_int(vp, spot_shadows);
                m.shadow.max_shadowed_spot_lights =
                    static_cast<std::uint32_t>(std::max(spot_shadows, 0));
            }
            m.has_shadow = true;
        }
    }

    // ---- Camera -------------------------------------------
    const char* cp = jfind(rs, re, "camera");
    if (cp && *cp == '{') {
        const char *cs2, *ce2;
        jblock_bounds(cp, &cs2, &ce2);
        const char* vp;
        float tgt[3]{0,0,0};
        if ((vp = jfind(cs2, ce2, "target")))    jread_vec3(vp, tgt);
        if ((vp = jfind(cs2, ce2, "distance")))  jread_float(vp, m.camera.distance);
        if ((vp = jfind(cs2, ce2, "azimuth")))   jread_float(vp, m.camera.azimuth);
        if ((vp = jfind(cs2, ce2, "elevation"))) jread_float(vp, m.camera.elevation);
        m.camera.target  = {tgt[0], tgt[1], tgt[2]};
        // Optional explicit eye position — overrides azimuth/elevation/distance.
        float pos[3]{0, 0, 0};
        if ((vp = jfind(cs2, ce2, "position"))) {
            jread_vec3(vp, pos);
            m.camera.position     = {pos[0], pos[1], pos[2]};
            m.camera.has_position = true;
        }
        m.camera.present = true;
    }

    // ---- Paths --------------------------------------------
    const char* pp = jfind(rs, re, "paths");
    if (pp && *pp == '[') {
        const char *ps, *pe;
        jblock_bounds(pp, &ps, &pe);
        const char* q = ps;
        while (q < pe && *q) {
            q = jskip_ws(q);
            if (q >= pe || *q == ']' || !*q) break;
            if (*q != '{') break;
            const char *os, *oe;
            const char* after = jblock_bounds(q, &os, &oe);

            std::string pname, pfile, pattr;
            const char* vp;
            if ((vp = jfind(os, oe, "name")))      jread_str(vp, pname);
            if ((vp = jfind(os, oe, "file")))      jread_str(vp, pfile);
            if ((vp = jfind(os, oe, "attribute"))) jread_str(vp, pattr);

            if (!pname.empty() && !pfile.empty() && !pattr.empty()) {
                PathHandle ph = load_bezier_path(
                    resolve(base, pfile), pattr, services);
                if (ph.is_valid()) { m.paths[pname] = ph; }
            }

            q = jskip_ws(after);
            if (*q == ',') ++q;
        }
    }

    // ---- Entities -----------------------------------------
    const char* ep = jfind(rs, re, "entities");
    if (ep && *ep == '[') {
        const char *es, *ee;
        jblock_bounds(ep, &es, &ee);
        const char* q = es;
        while (q < ee && *q) {
            q = jskip_ws(q);
            if (q >= ee || *q == ']' || !*q) break;
            if (*q != '{') break;
            const char *os, *oe;
            const char* after = jblock_bounds(q, &os, &oe);

            std::string ename, emesh;
            const char* vp;
            if ((vp = jfind(os, oe, "name"))) jread_str(vp, ename);
            if ((vp = jfind(os, oe, "mesh"))) jread_str(vp, emesh);

            // transform.position
            Vec3 pos{0, 0, 0};
            const char* trnp = jfind(os, oe, "transform");
            if (trnp && *trnp == '{') {
                const char *ts, *te;
                jblock_bounds(trnp, &ts, &te);
                float pv[3]{0,0,0};
                if ((vp = jfind(ts, te, "position"))) jread_vec3(vp, pv);
                pos = {pv[0], pv[1], pv[2]};
            }

            // Resolve mesh asset
            ModelHandle mh{};
            auto it = m.assets.find(emesh);
            if (it != m.assets.end()) mh = it->second;

            SceneEntityInstance inst;
            if (!ename.empty() && mh.is_valid()) {
                inst = instantiate_entity(ename, mh, pos, services);
            } else {
                inst.name = ename;
                if (!mh.is_valid() && !emesh.empty()) {
                    std::fprintf(stderr,
                        "[SceneLoader] Entity '%s': asset '%s' not found\n",
                        ename.c_str(), emesh.c_str());
                }
            }

            // animation component
            const char* animp = jfind(os, oe, "animation");
            if (animp && *animp == '{' && inst.has_skin
                    && services.animators().animator_valid(inst.animator)) {
                const char *ans, *ane;
                jblock_bounds(animp, &ans, &ane);
                int  clip_idx = 0;
                bool loop = true, autoplay = true;
                if ((vp = jfind(ans, ane, "clip")))     jread_int(vp, clip_idx);
                if ((vp = jfind(ans, ane, "loop")))     jread_bool(vp, loop);
                if ((vp = jfind(ans, ane, "autoplay"))) jread_bool(vp, autoplay);

                if (!inst.anim_clips.empty()) {
                    const std::size_t ci = static_cast<std::size_t>(
                        std::max(0, clip_idx));
                    if (ci < inst.anim_clips.size()) {
                        PlaybackRequest req;
                        req.clip      = inst.anim_clips[ci];
                        req.loop_mode = loop ? LoopMode::Loop : LoopMode::Once;
                        req.speed     = 1.0f;
                        // Always start playing — never pause here. The AnimatorSystem
                        // only computes the joint palette during tick_skeletal, which
                        // skips Paused animators. Pausing before the first engine tick
                        // leaves local_pose at the skeleton's rest pose; if rest ≠ bind
                        // then rest_global × inverse_bind ≠ identity → corrupted mesh.
                        // The autoplay flag now only controls the path follower below.
                        services.animators().play(inst.animator, req);
                        inst.anim_playing = true;
                    }
                }
            }

            // path_follower component
            const char* pfp = jfind(os, oe, "path_follower");
            if (pfp && *pfp == '{') {
                const char *pfs, *pfe;
                jblock_bounds(pfp, &pfs, &pfe);
                std::string pfpath, pfloop;
                float pfspeed    = 1.0f;
                bool  pf_autoplay = true;
                if ((vp = jfind(pfs, pfe, "path")))     jread_str(vp, pfpath);
                if ((vp = jfind(pfs, pfe, "speed")))    jread_float(vp, pfspeed);
                if ((vp = jfind(pfs, pfe, "loop")))     jread_str(vp, pfloop);
                if ((vp = jfind(pfs, pfe, "autoplay"))) jread_bool(vp, pf_autoplay);

                auto pit = m.paths.find(pfpath);
                if (pit != m.paths.end() && services.paths().path_valid(pit->second)) {
                    FollowerDesc fd;
                    fd.speed      = pfspeed;
                    fd.loop_mode  = (pfloop == "once")      ? PathLoopMode::Once
                                  : (pfloop == "ping_pong") ? PathLoopMode::PingPong
                                  : PathLoopMode::Loop;
                    fd.forward    = true;
                    fd.orient_along_tangent = false;
                    inst.follower       = services.paths().create_follower(pit->second, fd);
                    inst.follower_path  = pit->second;
                    inst.follower_speed = pfspeed;
                    if (services.paths().follower_valid(inst.follower)) {
                        // Position entity at path start immediately (floor-clamped).
                        PathSample s0 = services.paths().sample_by_distance(
                            pit->second, 0.0f);
                        if (services.scene().entity_valid(inst.entity_root)) {
                            LocalTransform lt =
                                services.scene().local_transform(inst.entity_root);
                            lt.translation   = s0.position;
                            lt.translation.y = std::max(lt.translation.y, 0.0f);
                            services.scene().set_local_transform(inst.entity_root, lt);
                        }
                        if (pf_autoplay) {
                            services.paths().play_follower(inst.follower);
                        }
                    }
                } else if (!pfpath.empty()) {
                    std::fprintf(stderr,
                        "[SceneLoader] Entity '%s': path '%s' not found\n",
                        ename.c_str(), pfpath.c_str());
                }
            }

            // player_controlled flag
            bool player_ctrl = false;
            if ((vp = jfind(os, oe, "player_controlled"))) jread_bool(vp, player_ctrl);
            inst.player_controlled = player_ctrl;

            // movement mode: "x_axis" enables free forward/backward X locomotion
            // (used by pathless corridor scenes). Absent => stationary in place.
            if ((vp = jfind(os, oe, "movement"))) {
                std::string mv;
                jread_str(vp, mv);
                inst.move_along_x = (mv == "x_axis");
            }

            // tile: "x" marks this entity as a segment of an infinite corridor
            // that tiles along X (the app keeps two segments and recycles them).
            if ((vp = jfind(os, oe, "tile"))) {
                std::string tv;
                jread_str(vp, tv);
                inst.tile_x = (tv == "x");
            }

            m.entities.push_back(std::move(inst));
            q = jskip_ws(after);
            if (*q == ',') ++q;
        }
    }

    // ---- Embedded lights (KHR_lights_punctual) ------------
    // Read punctual lights authored inside the loaded models and resolve them
    // into world space via their owning scene-graph node. Also record whether
    // the renderer can actually shade each one (it supports a single
    // directional light + ambient only — no point/spot).
    read_embedded_lights(m, services);

    m.valid = true;
    std::fprintf(stdout,
        "[SceneLoader] Manifest loaded: %zu assets, %zu paths, %zu entities, %zu embedded lights\n",
        m.assets.size(), m.paths.size(), m.entities.size(), m.embedded_lights.size());
    return m;
}

// ============================================================
// SceneLoader::unload
// ============================================================

void SceneLoader::unload(SceneManifest& manifest,
                          EngineServices& services) noexcept
{
    if (!manifest.valid) return;

    auto& paths  = services.paths();
    auto& anim   = services.animators();
    auto& scene  = services.scene();
    auto& assets = services.assets();

    // Release per-entity resources
    for (auto& inst : manifest.entities) {
        if (paths.follower_valid(inst.follower)) {
            paths.destroy_follower(inst.follower);
            inst.follower = {};
        }
        if (anim.animator_valid(inst.animator)) {
            anim.destroy_animator(inst.animator);
            inst.animator = {};
        }
        // Destroy scene nodes: root-level nodes carry their children down.
        if (scene.entity_valid(inst.entity_root)) {
            if (!scene.parent(inst.entity_root).is_valid()) {
                scene.destroy_entity(inst.entity_root,
                    DestroyPolicy::DestroyChildren);
            }
        }
        // Also clean up any model-root nodes that might not be children
        // of entity_root (defensive — normally caught above).
        for (auto& e : inst.node_entities) {
            if (scene.entity_valid(e) && !scene.parent(e).is_valid()) {
                scene.destroy_entity(e, DestroyPolicy::DestroyChildren);
            }
        }
        inst.node_entities.clear();
        inst.entity_root = {};
    }
    manifest.entities.clear();

    // Release paths
    for (auto& [name, ph] : manifest.paths) {
        if (paths.path_valid(ph)) paths.release_path(ph);
    }
    manifest.paths.clear();

    // Release model assets
    for (auto& [name, mh] : manifest.assets) {
        if (mh.is_valid()) assets.release_model(mh);
    }
    manifest.assets.clear();

    manifest.valid = false;
    std::fprintf(stdout, "[SceneLoader] Scene unloaded.\n");
}

// ============================================================
// resolve_startup_scene
// ============================================================

std::string resolve_startup_scene(const std::string& config_path,
                                   const std::string& cli_scene)
{
    if (!cli_scene.empty()) return cli_scene;

    std::ifstream f(config_path);
    if (!f.is_open()) return "";
    std::string text((std::istreambuf_iterator<char>(f)),
                      std::istreambuf_iterator<char>());

    const char* p = text.c_str();
    p = jskip_ws(p);
    if (*p != '{') return "";
    const char *cs, *ce;
    jblock_bounds(p, &cs, &ce);
    const char* vp = jfind(cs, ce, "startup_scene");
    if (!vp || *vp != '"') return "";
    std::string scene_path;
    jread_str(vp, scene_path);
    // A relative startup_scene is resolved against game.cfg's own directory,
    // keeping the app config self-contained under apps/engine_showcase/.
    return resolve(dir_of(config_path), scene_path);
}

// ============================================================
// load_scene_registry
// ============================================================

SceneRegistry load_scene_registry(const std::string& config_path) {
    SceneRegistry reg;

    std::ifstream f(config_path);
    if (!f.is_open()) return reg;
    std::string text((std::istreambuf_iterator<char>(f)),
                      std::istreambuf_iterator<char>());

    const char* p = text.c_str();
    p = jskip_ws(p);
    if (*p != '{') return reg;
    const char *cs, *ce;
    jblock_bounds(p, &cs, &ce);

    const std::string dir = dir_of(config_path);

    // Optional startup_scene (resolved against the config directory).
    if (const char* sp = jfind(cs, ce, "startup_scene"); sp && *sp == '"') {
        std::string s;
        jread_str(sp, s);
        reg.startup_path = resolve(dir, s);
    }

    // Optional scenes array: [ { "name": ..., "file": ... }, ... ]
    if (const char* scp = jfind(cs, ce, "scenes"); scp && *scp == '[') {
        const char *ss, *se;
        jblock_bounds(scp, &ss, &se);
        const char* q = ss;
        while (q < se && *q) {
            q = jskip_ws(q);
            if (q >= se || *q == ']' || !*q) break;
            if (*q != '{') break;
            const char *os, *oe;
            const char* after = jblock_bounds(q, &os, &oe);

            std::string sname, sfile;
            if (const char* vp = jfind(os, oe, "name")) jread_str(vp, sname);
            if (const char* vp = jfind(os, oe, "file")) jread_str(vp, sfile);
            if (!sfile.empty()) {
                if (sname.empty()) { sname = sfile; }
                reg.scenes.push_back({sname, resolve(dir, sfile)});
            }

            q = jskip_ws(after);
            if (*q == ',') ++q;
        }
    }

    // Fallbacks so the registry always has at least one usable entry.
    if (reg.scenes.empty() && !reg.startup_path.empty()) {
        reg.scenes.push_back({"Default", reg.startup_path});
    }
    if (reg.startup_path.empty() && !reg.scenes.empty()) {
        reg.startup_path = reg.scenes.front().path;
    }
    return reg;
}
