# ADR-0001: Domain-Neutral Engine Identity

- Status: Accepted for E0
- Date: 2026-06-22

## Context

The engine must not carry an adventure-game name or namespace. It needs stable, neutral target, package, include, and C++ namespace identifiers before public headers and exported CMake targets are created.

## Decision

- Project and package name: `MGL3D`.
- CMake library target: `mgl3d`.
- Exported CMake target: `MGL3D::mgl3d`.
- Public include prefix: `mgl3d/`.
- Public C++ namespace: `mgl3d`.

The name abbreviates “Minimal OpenGL 3D.” It describes the reusable technical scope and contains no application-domain reference. It is a working project identifier, not a trademark or product-name claim.

## Consequences

- Public identifiers remain compact and domain-neutral.
- A future product rename requires a compatibility plan once public releases exist.
- Application code must not introduce aliases that make the engine appear game-specific.

