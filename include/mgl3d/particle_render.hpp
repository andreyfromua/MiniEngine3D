#pragma once

#include <cstdint>

namespace mgl3d {

// Shared particle rendering values used by both the simulation and renderer
// public surfaces. Keeping them here avoids either module depending on the
// other's facade.
enum class ParticleBlend : std::uint8_t { Masked, Additive, PremultipliedAlpha };

enum class ParticleAppearance : std::uint8_t {
    SoftDisc, // Generic atlas-free particle with a smooth circular falloff.
    Flame,    // Procedural tapered flame mask; atlas alpha is still respected.
    Smoke,    // Procedural irregular cloud mask; atlas alpha is still respected.
    Textured  // Use atlas alpha unchanged.
};

} // namespace mgl3d
