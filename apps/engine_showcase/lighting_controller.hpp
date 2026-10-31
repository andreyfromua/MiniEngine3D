#pragma once

#include <mgl3d/mgl3d.hpp>

#include "scene_loader.hpp"

#include <vector>

using namespace mgl3d;

class LightingController {
public:
    void initialize(EngineServices& services);
    void adopt_scene_lights(const SceneManifest& manifest, EngineServices& services);
    void set_tiled_spot_lights(float first_offset, float second_offset, EngineServices& services);
    void refresh_directional_source() noexcept;

    [[nodiscard]] DirectionalLight& directional() noexcept { return dir_light_; }
    [[nodiscard]] AmbientLight& ambient() noexcept { return amb_light_; }
    [[nodiscard]] Vec3& directional_source_position() noexcept { return dir_light_pos_; }
    [[nodiscard]] float& directional_source_distance() noexcept { return dir_light_distance_; }
    [[nodiscard]] std::vector<SpotLight>& spot_lights() noexcept { return spot_lights_; }
    [[nodiscard]] const std::vector<SpotLight>& spot_lights() const noexcept { return spot_lights_; }
    [[nodiscard]] float& spot_flicker() noexcept { return spot_flicker_; }
    [[nodiscard]] PostProcessingProfile& post_profile() noexcept { return post_profile_; }
    [[nodiscard]] ShadowVolumeSettings& shadow_volume_settings() noexcept { return shadow_volume_settings_; }

private:
    DirectionalLight dir_light_{};
    AmbientLight     amb_light_{};
    Vec3  dir_light_pos_{};
    float dir_light_distance_{10.0f};
    std::vector<SpotLight> spot_lights_;
    std::vector<SpotLight> spot_lights_base_;
    float spot_flicker_{0.5f};
    PostProcessingProfile post_profile_{};
    ShadowVolumeSettings shadow_volume_settings_{};
};
