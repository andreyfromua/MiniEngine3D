#pragma once

#include <mgl3d/input.hpp>

namespace mgl3d::detail {

// Raw per-frame event state collected by Platform callbacks before
// snapshot production.  Reset at the top of each fixed tick.

struct RawKeyEvent { mgl3d::KeyCode key; bool pressed; };
struct RawMouseButtonEvent { mgl3d::MouseButton button; bool pressed; };
struct RawTouchEvent { mgl3d::TouchContact contact; };
struct RawCharEvent { char32_t codepoint; };

}  // namespace mgl3d::detail
