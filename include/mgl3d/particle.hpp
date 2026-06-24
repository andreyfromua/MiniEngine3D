#pragma once
#include <mgl3d/export.hpp>
#include <mgl3d/handle.hpp>
#include <mgl3d/math.hpp>
#include <mgl3d/particle_render.hpp>
#include <cstdint>
#include <memory>
#include <vector>

namespace mgl3d {

// ---- Handle tags ----
struct EmitterResourceTag {}; using EmitterResourceHandle = Handle<EmitterResourceTag>;
struct EmitterTag {};          using EmitterHandle          = Handle<EmitterTag>;

// ---- Enumerations ----
enum class EmissionMode     : std::uint8_t { Continuous = 1, Burst = 2, ExplicitBurst = 4 };
enum class SpawnShape       : std::uint8_t { Point, Segment, Box, Circle, Sphere, Shell };
enum class SimulationSpace  : std::uint8_t { World, Local };
enum class OverflowPolicy   : std::uint8_t { DropNewest, DropOldest, ReduceEmission };
enum class BillboardMode    : std::uint8_t { CameraFacing, YAxisConstrained, WorldFixed };
enum class ParticleTimeDomain : std::uint8_t { Fixed, Presentation };
enum class ReadabilityTier  : std::uint8_t { Essential, Decorative };
enum class DensityTier      : std::uint8_t { Full, Reduced, Disabled };

// ---- Value types ----
struct RangeF { float min{0.0f}; float max{0.0f}; };

struct BurstEntry { float time{0.0f}; std::uint32_t count{1}; };

struct SpawnShapeDesc {
    SpawnShape type{SpawnShape::Point};
    Vec3  center{};           // local offset
    Vec3  half_extents{};     // Box: half size per axis
    float radius{0.5f};       // Circle/Sphere/Shell: outer radius
    float inner_radius{0.0f}; // Shell: inner radius (annulus)
    Vec3  seg_a{};            // Segment: endpoint A
    Vec3  seg_b{0.0f, 1.0f, 0.0f}; // Segment: endpoint B
};

struct AtlasDesc {
    std::uint32_t cols{1};
    std::uint32_t rows{1};
    std::uint32_t start_frame{0};
    float         frame_rate{12.0f};
    bool          sequential{false};  // false=fixed, true=sequential playback
    bool          randomize_start{false};
    bool          loop{true};
};

struct EmitterResourceDesc {
    // Emission
    std::uint8_t  emission_modes{1u};           // bitfield of EmissionMode flags
    float         emission_rate{10.0f};          // particles/second for Continuous
    std::vector<BurstEntry> bursts;              // timed bursts
    SpawnShapeDesc spawn_shape;
    SimulationSpace simulation_space{SimulationSpace::World};

    // Lifetime
    RangeF lifetime{1.0f, 2.0f};

    // Motion
    RangeF         speed{1.0f, 2.0f};
    Vec3           direction{0.0f, 1.0f, 0.0f};
    float          spread_angle{0.3926f};       // half-angle cone in radians (~22.5°)
    Vec3           acceleration{};
    RangeF         drag{0.0f, 0.0f};
    float          turbulence_strength{0.0f};   // deterministic lateral acceleration
    float          turbulence_frequency{1.0f};  // cycles/second-like angular frequency

    // Visual (linearly interpolated over lifetime)
    RangeF initial_size{0.1f, 0.2f};
    float  end_size_scale{1.0f};                // multiplier at normalized age 1
    float  fade_in_fraction{0.0f};              // normalized lifetime [0, 0.95]
    Color  color_start{Color::white()};
    Color  color_end{Color::white()};
    RangeF opacity_start{1.0f, 1.0f};
    RangeF opacity_end{0.0f, 0.0f};
    RangeF rotation_initial{0.0f, 0.0f};        // radians
    RangeF angular_velocity{0.0f, 0.0f};         // radians/sec

    // Atlas
    AtlasDesc atlas;

    // Capacity
    std::uint32_t  max_particles{256};
    OverflowPolicy overflow_policy{OverflowPolicy::DropNewest};

    // Rendering
    BillboardMode  billboard_mode{BillboardMode::CameraFacing};
    ParticleBlend  blend_mode{ParticleBlend::Additive};
    std::uint32_t  render_layer{0};
    ParticleAppearance appearance{ParticleAppearance::SoftDisc};
    float          aspect_ratio{1.0f};           // billboard width / height

    // Time domain and seed
    ParticleTimeDomain time_domain{ParticleTimeDomain::Fixed};
    std::uint32_t  seed{12345u};                // 0 = nondeterministic (uses time-based seed)

    // Quality
    ReadabilityTier readability{ReadabilityTier::Decorative};
};

// Per-particle render snapshot — written per update, read by renderer
struct ParticleRenderEntry {
    Vec3          position{};
    float         size{1.0f};
    Color         color{Color::white()};
    float         opacity{1.0f};
    float         rotation{0.0f};
    std::uint32_t atlas_frame{0};
};

// Per-emitter frame render description
struct EmitterRenderData {
    const ParticleRenderEntry* particles{nullptr}; // pointer into system-owned storage
    std::uint32_t              count{0};
    BillboardMode              billboard_mode{BillboardMode::CameraFacing};
    ParticleBlend              blend_mode{ParticleBlend::Additive};
    std::uint32_t              render_layer{0};
    Mat4                       world_transform{Mat4::identity()};
    ParticleAppearance         appearance{ParticleAppearance::SoftDisc};
    float                      aspect_ratio{1.0f};
    std::uint32_t              atlas_cols{1};
    std::uint32_t              atlas_rows{1};
    bool                       soft_depth{false};
};

// Quality settings applied globally to the particle system
struct ParticleQualitySettings {
    DensityTier   tier{DensityTier::Full};
    float         rate_scale{1.0f};            // multiplier on continuous emission rate
    float         burst_count_scale{1.0f};     // multiplier on burst counts
    float         capacity_scale{1.0f};        // multiplier on max_particles
    bool          soft_particles{true};
    bool          disable_decorative{false};   // for reduced-atmosphere mode
};

struct ParticleDiagnostics {
    std::uint32_t live_particles{0};
    std::uint32_t reserved_particles{0};
    std::uint32_t spawned_total{0};
    std::uint32_t dropped_total{0};
    std::uint32_t expired_total{0};
    std::uint32_t active_emitters{0};
    std::uint32_t paused_emitters{0};
    std::uint32_t submission_count{0};
};

class MGL3D_API ParticleSystem final {
public:
    ParticleSystem();
    ~ParticleSystem();
    void shutdown() noexcept;

    // -- Resource registration --
    [[nodiscard]] EmitterResourceHandle register_emitter_resource(EmitterResourceDesc desc);
    void release_emitter_resource(EmitterResourceHandle h) noexcept;
    [[nodiscard]] bool resource_valid(EmitterResourceHandle h) const noexcept;

    // -- Emitter instance lifecycle --
    [[nodiscard]] EmitterHandle create_emitter(EmitterResourceHandle resource);
    void destroy_emitter(EmitterHandle h) noexcept;
    [[nodiscard]] bool emitter_valid(EmitterHandle h) const noexcept;

    // -- Transform --
    void set_emitter_transform(EmitterHandle h, const Mat4& world_transform) noexcept;
    [[nodiscard]] Mat4 emitter_transform(EmitterHandle h) const noexcept;

    // -- Playback controls --
    void start(EmitterHandle h) noexcept;
    void stop_emitting(EmitterHandle h) noexcept;
    void stop_and_clear(EmitterHandle h) noexcept;
    void pause(EmitterHandle h) noexcept;
    void resume(EmitterHandle h) noexcept;
    void restart(EmitterHandle h) noexcept;
    void seek_to_zero(EmitterHandle h) noexcept;
    void burst(EmitterHandle h, std::uint32_t count = 0) noexcept;
    void set_enabled(EmitterHandle h, bool enabled) noexcept;
    [[nodiscard]] bool is_playing(EmitterHandle h) const noexcept;
    [[nodiscard]] bool is_paused(EmitterHandle h) const noexcept;

    // -- Quality --
    void apply_quality(const ParticleQualitySettings& settings) noexcept;
    [[nodiscard]] ParticleQualitySettings quality() const noexcept;

    // -- Update (call once per frame) --
    void update_fixed(float dt) noexcept;
    void update_presentation(float dt) noexcept;

    // -- Render data (pointer valid until next update) --
    [[nodiscard]] EmitterRenderData emitter_render_data(EmitterHandle h) const noexcept;

    // -- Diagnostics --
    [[nodiscard]] ParticleDiagnostics diagnostics() const noexcept;
    [[nodiscard]] std::uint32_t emitter_live_count(EmitterHandle h) const noexcept;
    [[nodiscard]] std::uint32_t emitter_dropped_count(EmitterHandle h) const noexcept;
    [[nodiscard]] std::uint32_t emitter_expired_count(EmitterHandle h) const noexcept;

    struct Impl;
private:
    std::unique_ptr<Impl> impl_;
};

} // namespace mgl3d
