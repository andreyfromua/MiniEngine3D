#pragma once

// ============================================================
// GL device helpers — capability detection (§18.1) and an
// RAII self-check for the resource wrappers (§8.3).  These are
// private backend functions; they require a current context.
// ============================================================

#include <mgl3d/render.hpp>

namespace mgl3d::detail {

// Populate `report` from the current OpenGL/WebGL2 context.  Structural
// limits are clamped to the Portable Baseline profile (§18.1).
void detect_capabilities(CapabilityReport& report);

// Create and destroy one of every RAII wrapper type and report whether
// all objects were released (used as an E2 resource-clean signal).
[[nodiscard]] bool gl_resource_self_check();

}  // namespace mgl3d::detail
