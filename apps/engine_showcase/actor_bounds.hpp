#pragma once

#include <mgl3d/mgl3d.hpp>

#include "scene_loader.hpp"

[[nodiscard]] bool compute_animated_actor_bounds(
    const SceneEntityInstance& actor,
    mgl3d::EngineServices& services,
    mgl3d::Aabb& out_bounds,
    float padding = 0.02f);

