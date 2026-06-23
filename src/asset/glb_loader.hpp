#pragma once

// ============================================================
// glb_loader.hpp — private GLB/glTF parsing interface (E3)
//
// Converts a raw GLB byte span into a populated ModelResource
// by registering meshes, textures, and materials with the
// RenderSystem.  Caller owns the returned resource.
//
// All cgltf, stb, and KTX types are confined to glb_loader.cpp.
// ============================================================

#include <cstddef>
#include <optional>
#include <span>
#include <string>

#include <mgl3d/asset.hpp>
#include <mgl3d/render.hpp>

namespace mgl3d::detail {

struct GlbLoadResult {
    ModelResource resource;
    std::string   error;  // non-empty on failure

    [[nodiscard]] bool ok() const noexcept { return error.empty(); }
};

// Parse a GLB binary from memory, register GPU resources with `render`,
// and return a fully populated ModelResource.
// On failure, result.error contains a human-readable reason.
[[nodiscard]] GlbLoadResult load_glb(
    std::span<const std::byte> bytes,
    RenderSystem&              render
);

}  // namespace mgl3d::detail
