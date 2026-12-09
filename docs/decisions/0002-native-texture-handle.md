# ADR-0002: Backend Texture Names for UI Integration

- Status: Accepted
- Date: 2026-12-09

## Context

Hosts draw their own user interface with Dear ImGui on top of the engine
(the `mgl3d_imgui` target). A host that shows a video feed in an ImGui
window has to hand ImGui a texture: `ImGui::Image` takes the backend's
texture name. The engine's public API keeps backend types out of its
signatures, and its textures were create-only, so a host could neither
change a texture's pixels nor show it in ImGui.

The engine already makes one exception for UI integration:
`EngineServices::native_window_handle()`, which the ImGui platform backend
needs.

## Decision

- `RenderSystem::update_texture(handle, pixels)` replaces all of a
  texture's pixels (CPU-uploadable formats only; same size and format).
- `RenderSystem::native_texture_handle(handle)` returns the backend's
  texture name as a `std::uint64_t` (an OpenGL texture name today), or 0
  when there is none.
- The return type is an integer, not a GL type, so the public headers stay
  free of backend includes; the meaning is documented as backend-specific,
  like `native_window_handle()`'s `void*`.

## Alternatives considered

- A texture field on the engine's retained `UiSystem` elements. It keeps the
  rule intact, but forces hosts that use ImGui to draw the video outside
  their ImGui layout.
- Hosts creating their own GL textures. They would need their own GL loader
  and would bypass the engine's resource accounting and shutdown cleanup.

## Consequences

- Code that uses the name is tied to the backend (OpenGL or WebGL2 today),
  which is already true of any ImGui renderer backend it pairs with.
- A future non-GL backend must document what the integer means, or return 0.
- The engine still owns the texture: hosts must not delete or resize it
  through the backend.
