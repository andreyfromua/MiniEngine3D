#pragma once

#include <mgl3d/mgl3d.hpp>

#include "scene_loader.hpp"

#include <vector>

using namespace mgl3d;

class RenderSubmissionBuilder {
public:
    static void append_scene_entities(const SceneManifest& manifest,
                                      EngineServices& services,
                                      std::vector<RenderSubmission>& submissions);
};
