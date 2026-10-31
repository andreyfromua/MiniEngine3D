#pragma once

// Web (Emscripten) runtime environment queries. Web-only; the declarations vanish
// on native builds so callers must guard usage with MGL3D_PLATFORM_WEB too.
#if defined(MGL3D_PLATFORM_WEB)

namespace mgl3d::detail {

// True on phones/tablets, false on desktop browsers. Evaluated once against the
// browser (user-agent + coarse-pointer/touch heuristic) and cached — the answer
// cannot change mid-session. Single source of truth for every mobile-only web
// downgrade (texture downsampling, HiDPI/DPR cap, …).
bool web_is_mobile() noexcept;

}  // namespace mgl3d::detail

#endif  // MGL3D_PLATFORM_WEB
