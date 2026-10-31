#include "lighting_controller.hpp"

#include <cstdio>

void LightingController::initialize(EngineServices& services) {
    dir_light_.direction = {-0.5f, -1.0f, -0.7f};
    dir_light_.color = Color::white();
    dir_light_.intensity = 2.2f;
    refresh_directional_source();
    services.render().set_directional_light(dir_light_);

    amb_light_.color = Color{0.4f, 0.5f, 0.7f, 1.0f};
    amb_light_.intensity = 0.25f;
    services.render().set_ambient_light(amb_light_);
    services.render().set_spot_flicker(spot_flicker_);

    post_profile_.tonemap = true;
    post_profile_.exposure = 1.0f;
    post_profile_.fxaa = true;
    post_profile_.bloom.enabled = false;
    post_profile_.bloom.threshold = 0.8f;
    post_profile_.bloom.intensity = 0.5f;
    services.render().set_post_profile(0, post_profile_);

    shadow_volume_settings_.enabled = false;
    shadow_volume_settings_.opacity = 0.42f;
    shadow_volume_settings_.extrusion_distance = 50.0f;
    shadow_volume_settings_.max_volume_vertices = 200000u;
    shadow_volume_settings_.max_shadowed_spot_lights = 4u;
    services.render().set_shadow_volume_settings(shadow_volume_settings_);
}

void LightingController::adopt_scene_lights(const SceneManifest& manifest, EngineServices& services) {
    if (manifest.has_lights) {
        dir_light_ = manifest.dir_light;
        amb_light_ = manifest.amb_light;
        refresh_directional_source();
        services.render().set_directional_light(dir_light_);
        services.render().set_ambient_light(amb_light_);
    } else {
        for (const auto& L : manifest.embedded_lights) {
            if (L.type != ModelLight::Type::Directional) { continue; }
            dir_light_.direction = L.direction;
            dir_light_.color = L.color;
            dir_light_.intensity = clamp(L.intensity, 0.0f, 10.0f);
            refresh_directional_source();
            services.render().set_directional_light(dir_light_);
            std::fprintf(stdout,
                "[ShowcaseApp] Applied embedded directional light '%s'\n",
                L.name.c_str());
            break;
        }
    }

    constexpr float k_lumens_per_watt = 683.0f;
    spot_lights_base_.clear();
    for (const auto& L : manifest.embedded_lights) {
        const bool is_spot = (L.type == ModelLight::Type::Spot);
        const bool is_point = (L.type == ModelLight::Type::Point);
        if (!is_spot && !is_point) { continue; }
        if (spot_lights_base_.size() >= kMaxSpotLights) { break; }

        SpotLight s;
        s.position = L.position;
        s.direction = is_spot ? L.direction : Vec3{0.0f, -1.0f, 0.0f};
        s.color = L.color;
        s.range = L.range;
        s.inner_cone = is_spot ? L.inner_cone : k_pi;
        s.outer_cone = is_spot ? L.outer_cone : k_pi;
        s.intensity = clamp(L.intensity / k_lumens_per_watt, 0.0f, 4000.0f);
        spot_lights_base_.push_back(s);

        std::fprintf(stdout,
            "[ShowcaseApp] Applied embedded %s light '%s' (%.0f cd -> intensity %.1f)\n",
            is_spot ? "spot" : "point", L.name.c_str(), L.intensity, s.intensity);
    }

    spot_lights_ = spot_lights_base_;
    services.render().set_spot_lights(spot_lights_);

    if (manifest.has_shadow) {
        shadow_volume_settings_ = manifest.shadow;
        services.render().set_shadow_volume_settings(shadow_volume_settings_);
    }
}

void LightingController::set_tiled_spot_lights(float first_offset,
                                               float second_offset,
                                               EngineServices& services) {
    spot_lights_.clear();
    for (const SpotLight& b : spot_lights_base_) {
        if (spot_lights_.size() + 2 > kMaxSpotLights) { break; }
        SpotLight a = b;
        a.position.x = b.position.x + first_offset;
        spot_lights_.push_back(a);

        SpotLight c = b;
        c.position.x = b.position.x + second_offset;
        spot_lights_.push_back(c);
    }
    services.render().set_spot_lights(spot_lights_);
}

void LightingController::refresh_directional_source() noexcept {
    dir_light_pos_ = normalize(dir_light_.direction) * (-dir_light_distance_);
}
