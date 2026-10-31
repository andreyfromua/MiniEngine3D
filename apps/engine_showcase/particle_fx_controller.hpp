#pragma once

#include <mgl3d/mgl3d.hpp>

#include "scene_loader.hpp"

#include <vector>

using namespace mgl3d;

class ParticleFxController {
public:
    void initialize(EngineServices& services);
    void shutdown(EngineServices& services) noexcept;

    void place_sources(const ParticleSourcesConfig& cfg,
                       const std::vector<SpotLight>& spot_lights,
                       EngineServices& services);
    void rebuild_pending(EngineServices& services);
    void cull_distant_sources(Vec3 focus, EngineServices& services);
    void bridge_to_renderer(EngineServices& services);
    void set_spark_transform(const Mat4& transform, EngineServices& services);
    void burst_sparks(std::uint32_t count, EngineServices& services);

    void cycle_density(int delta, EngineServices& services);
    void apply_density_index(EngineServices& services);

    [[nodiscard]] float& fire_intensity() noexcept { return fire_intensity_; }
    [[nodiscard]] float& smoke_density() noexcept { return smoke_density_; }
    [[nodiscard]] int& density_tier_index() noexcept { return density_tier_index_; }
    [[nodiscard]] const std::vector<Vec3>& source_positions() const noexcept {
        return particle_source_positions_;
    }

    void mark_fire_dirty() noexcept { fire_needs_rebuild_ = true; }
    void mark_smoke_dirty() noexcept { smoke_needs_rebuild_ = true; }

    // Runtime on/off for the fire/smoke source emitters. Toggling flags the stack
    // for rebuild, picked up by rebuild_pending() next frame.
    [[nodiscard]] bool fire_enabled() const noexcept { return src_emit_fire_; }
    [[nodiscard]] bool smoke_enabled() const noexcept { return src_emit_smoke_; }
    void set_fire_enabled(bool on) noexcept {
        if (on != src_emit_fire_) { src_emit_fire_ = on; fire_needs_rebuild_ = true; }
    }
    void set_smoke_enabled(bool on) noexcept {
        if (on != src_emit_smoke_) { src_emit_smoke_ = on; smoke_needs_rebuild_ = true; }
    }

    [[nodiscard]] unsigned fire_live_count(const ParticleSystem& particles) const;
    [[nodiscard]] unsigned smoke_live_count(const ParticleSystem& particles) const;

private:
    void rebuild_fire_emitters(EngineServices& services);
    void rebuild_smoke_emitters(EngineServices& services);
    void destroy_stack(std::vector<EmitterHandle>& emitters,
                       std::vector<EmitterResourceHandle>& resources,
                       ParticleSystem& particles) noexcept;

    std::vector<Vec3>                  particle_source_positions_;
    std::vector<EmitterResourceHandle> fire_resources_;
    std::vector<EmitterHandle>         fire_emitters_;
    std::vector<EmitterResourceHandle> smoke_resources_;
    std::vector<EmitterHandle>         smoke_emitters_;
    bool src_emit_fire_{false};
    bool src_emit_smoke_{false};
    std::vector<char> source_active_;

    EmitterResourceHandle spark_res_{};
    EmitterHandle         spark_emitter_{};

    float fire_intensity_{1.0f};
    float smoke_density_{1.0f};
    bool  fire_needs_rebuild_{false};
    bool  smoke_needs_rebuild_{false};
    int   density_tier_index_{0};
};
