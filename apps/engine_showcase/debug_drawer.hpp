#pragma once

#include <mgl3d/mgl3d.hpp>

#include "crate_obstacle_system.hpp"
#include "hero_locomotion_controller.hpp"
#include "scene_loader.hpp"

using namespace mgl3d;

class DebugDrawer {
public:
    static void draw_paths(const SceneManifest& manifest, EngineServices& services);

    static void draw_actor_bounds(const SceneManifest& manifest,
                                  int controlled_entity_idx,
                                  float hero_height,
                                  const CrateObstacleSystem& crate_obstacles,
                                  EngineServices& services);

    static void draw_obstacle_test_vectors(const SceneManifest& manifest,
                                           int controlled_entity_idx,
                                           const HeroLocomotionTelemetry& telemetry,
                                           float hero_height,
                                           const CrateObstacleSystem& crate_obstacles,
                                           EngineServices& services);
};
