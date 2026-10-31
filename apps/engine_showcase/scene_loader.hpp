#pragma once

// ============================================================
// scene_loader.hpp — Data-driven scene manifest and loader
// (E6 Extension 4, showcase-internal)
//
// SceneLoader reads a JSON scene manifest and drives
// AssetSystem, SceneSystem, PathSystem, and AnimatorSystem
// to materialise the scene described by the data file.
// Nothing in here belongs to the mgl3d engine library.
// ============================================================

#include <mgl3d/mgl3d.hpp>

#include <string>
#include <unordered_map>
#include <vector>

using namespace mgl3d;

// ============================================================
// SceneEntityInstance — one logical entity from the manifest
// ============================================================

struct SceneEntityInstance {
    std::string                name;
    EntityHandle               entity_root{};       // top-level placement anchor
    std::vector<EntityHandle>  node_entities;       // one per ModelNode
    ModelHandle                model_handle{};
    bool                       has_skin{false};
    SkeletonHandle             skeleton{};
    AnimatorHandle             animator{};
    std::vector<AnimClipHandle> anim_clips;
    std::vector<std::string>    anim_clip_names;    // source name per clip (parallel to anim_clips)
    FollowerHandle             follower{};
    PathHandle                 follower_path{};     // path the follower is bound to
    float                      follower_speed{1.0f};// cached for reverse movement
    bool                       player_controlled{false};
    bool                       move_along_x{false};  // free X-axis locomotion (no path)
    bool                       tile_x{false};        // X-axis infinite-corridor segment
    bool                       anim_playing{false}; // actual playback state after load
};

// ============================================================
// ManifestCamera — camera parsed from manifest
// ============================================================

struct ManifestCamera {
    float azimuth{0.5f};
    float elevation{0.35f};
    float distance{5.0f};
    Vec3  target{0.0f, 1.0f, 0.0f};
    Vec3  position{0.0f, 0.0f, 0.0f};  // explicit eye position (optional)
    bool  has_position{false};         // overrides azimuth/elevation/distance
    bool  present{false};
};

// ============================================================
// SceneManifest — all handles and parsed data for one scene
// ============================================================

// A punctual light read from a loaded glTF/GLB (KHR_lights_punctual),
// resolved into world space via its owning scene-graph node.
struct ManifestLight {
    ModelLight::Type type{ModelLight::Type::Point};
    Color            color{Color::white()};
    float            intensity{1.0f};
    float            range{0.0f};           // 0 = infinite
    float            inner_cone{0.0f};       // radians (spot)
    float            outer_cone{0.7854f};    // radians (spot)
    Vec3             position{0.0f, 0.0f, 0.0f};   // world-space (point/spot)
    Vec3             direction{0.0f, -1.0f, 0.0f}; // world-space (directional/spot)
    bool             engine_supported{false};      // renderer can actually shade it
    std::string      name;
};

// Where and what particle effects a scene spawns (data-driven; no hardcoded
// origin source). Fire/smoke stacks are placed at the chosen anchor points.
struct ParticleSourcesConfig {
    bool at_spot_lights{false};  // place a source at every spot light position
    bool fire{false};            // emit the layered fire effect (off by default)
    bool smoke{false};           // emit the rising smoke effect (off by default)
};

struct SceneManifest {
    ManifestCamera   camera;
    DirectionalLight dir_light;
    AmbientLight     amb_light;
    bool             has_lights{false};

    // Shadow settings from the scene's "lights.shadows" block. Applied only when
    // has_shadow is set; otherwise the engine defaults stand.
    ShadowVolumeSettings shadow;
    bool             has_shadow{false};
    ParticleSourcesConfig particle_sources;  // data-driven fire/smoke placement

    // Punctual lights embedded in the loaded models (KHR_lights_punctual).
    std::vector<ManifestLight> embedded_lights;

    // Infinite-corridor tiling: how much adjacent tile segments overlap along X
    // (a "negative offset"). Subtracted from the measured tile length so pillar
    // columns at the seam meet instead of leaving a gap. 0 = butt-join at bounds.
    float segment_overlap{0.0f};

    // Spawn procedural obstacle crates along the route (blocks the hero).
    bool  spawn_crates{false};

    std::unordered_map<std::string, ModelHandle> assets;   // name → handle
    std::unordered_map<std::string, PathHandle>  paths;    // name → handle

    std::vector<SceneEntityInstance> entities;

    bool        valid{false};
    std::string error;
};

// ============================================================
// SceneRegistry — the set of selectable scenes from game.cfg
// ============================================================

struct SceneRegistryEntry {
    std::string name;   // display name shown in the UI
    std::string path;   // resolved manifest path
};

struct SceneRegistry {
    std::vector<SceneRegistryEntry> scenes;
    std::string startup_path;   // resolved path of the scene to load first
};

// ============================================================
// SceneLoader
// ============================================================

class SceneLoader {
public:
    // Parse the JSON manifest at manifest_path and load everything
    // it references into the engine systems.  All asset paths in
    // the manifest are resolved relative to the manifest's directory.
    SceneManifest load(const std::string& manifest_path, EngineServices& services);

    // Release every handle acquired during load().
    void unload(SceneManifest& manifest, EngineServices& services) noexcept;
};

// ============================================================
// resolve_startup_scene — reads game.cfg and returns the
// scene path, overridden by cli_scene when non-empty.
// ============================================================

std::string resolve_startup_scene(const std::string& config_path,
                                   const std::string& cli_scene);

// ============================================================
// load_scene_registry — reads game.cfg and returns the list of
// selectable scenes plus the startup scene. Paths are resolved
// relative to game.cfg's directory. A config with only a
// "startup_scene" key yields a single-entry registry.
// ============================================================

SceneRegistry load_scene_registry(const std::string& config_path);
