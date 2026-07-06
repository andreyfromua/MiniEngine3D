# MiniEngine3D — Architecture and Feature Overview

A high-level map of the engine: what it can do, the architectural approach behind
it, and — for each feature — which algorithm or technique implements it. This
document deliberately stays above the source-code level.

- **This document** — architecture, feature-by-feature approaches, and the key
  ideas that make each system work.
- **Companion:** [implementation-milestones-and-details.md](implementation-milestones-and-details.md)
  — the granular milestone backlog (with done / planned markings) and the
  lower-level "better-to-have" implementation notes.
- **Contract of record:** [minimal-opengl-3d-engine-specification.md](minimal-opengl-3d-engine-specification.md).

---

## 1. Architecture at a Glance

### 1.1 Layering

The codebase is organized as a strict, acyclic dependency stack. Higher layers
depend only on the public interfaces of lower ones; third-party backends never
appear in a public signature.

| Layer | Responsibility |
| --- | --- |
| **Foundation** | Math/value types, typed status codes, logging, generation handles, timing. Depends only on the C++ standard library. |
| **Adapters** | Window/context, input, files, storage, audio device. Wrap GLFW/GLAD, Emscripten/WebGL2, miniaudio, stb, cgltf — kept strictly private. |
| **Runtime resources** | Renderer, assets, animation, particles, audio. Own resource creation, typed handles, queues, and backend lifetime. |
| **Spatial composition** | Scene graph, paths, curves/tweens, collision, quality. Compose public handles without owning backends. |
| **Presentation & apps** | UI/debug layer and standalone applications (showcase, laboratories). Use only public engine modules. |

### 1.2 Ownership & Lifetime

- The `Engine` object initializes services in order and shuts them down in
  reverse; the graphics/audio backend lifetime **encloses** every GPU/voice
  resource lifetime.
- Resources and entities are referenced by **typed generation handles** (index +
  generation counter), never raw pointers — stale handles are detected, not
  dereferenced.
- Shared immutable resources (meshes, clips, textures) are reference-counted and
  owned by resource managers; scenes own the entities/instances they spawn.
- GPU deletion is **deferred** and processed only while the owning context is
  current, so teardown ordering is always safe.

### 1.3 Frame & Update Model

A single-threaded loop (plus asynchronous I/O completion) with a clean split
between deterministic simulation and interpolated presentation:

1. **Poll** platform/input/resize/file/audio events; sync the renderer viewport
   to the true framebuffer size (HiDPI-correct).
2. **Fixed-step simulation** — a bounded accumulator drives zero-or-more fixed
   ticks per frame across independent **update groups** (Running / Paused /
   SingleStep). Each tick runs pre-motion → application/collision → post-motion
   commit phases. Paused groups retain time without generating catch-up work.
3. **Commit** asset/load completions at a documented safe boundary.
4. **Presentation** — produce interpolated transforms (previous↔current world
   matrices blended by an interpolation alpha), presentation tweens/particles,
   audio listener state, and immutable render descriptions.
5. **Render** — apply queued GPU uploads and safe deletions, run the passes,
   present.

### 1.4 Portability & Testability

- One code path targets **native (GLFW + GLAD, OpenGL 3.3 core)** and
  **browser (Emscripten + WebGL2 / GLES3)**; adapters normalize focus, resize,
  DPI, and context loss into identical engine events.
- Simulation systems are **headless-testable**: they run and are unit-tested
  without a live GL context; GPU work is isolated behind explicit "context
  ready / draw / shutdown" hooks.
- A fixed **coordinate contract** (+X right, +Y up, +Z toward viewer, meters) is
  preserved end-to-end with no backend-specific handedness flips.

---

## 2. Feature Systems and Their Approaches

### 2.1 Rendering & Materials

- **Portable baseline first.** A minimal clear/reference pass (ground grid + RGB
  coordinate axes + fallback triangle) underlies everything, so any scene has a
  spatial reference and the pipeline is always in a drawable state.
- **Physically-based shading.** The lit material uses a **Cook-Torrance BRDF** —
  GGX normal-distribution, Smith geometry term, Schlick Fresnel — over a
  metallic-roughness workflow, with sRGB→linear texture decode and a tonemap on
  output.
- **Render modes** are selectable at runtime: wireframe, flat Lambert "solid",
  textured-unlit, and full PBR — implemented as shader/uniform variants sharing
  one geometry pass.
- **Culling.** View-frustum planes are extracted from the view-projection matrix
  and tested against per-submission world-space AABBs; deforming (skinned)
  meshes opt out of culling because a static bind-pose box does not bound them.
- **Draw path.** The frame builds an immutable list of visible submissions (mesh
  + material + transform + optional joint palette), then dispatches it in one
  place. GL objects use RAII wrappers with deferred destruction.
- **Post-processing** profile: tonemap + exposure, FXAA, optional bloom
  (threshold/intensity), and distance fog.

### 2.2 Lighting

- **Global lights:** one directional light plus one ambient term, applied in the
  PBR pass. The UI can also express a directional light as a virtual world
  *position* (direction is derived from position → scene origin).
- **Punctual lights:** up to N **spot lights** uploaded as uniform arrays. Each
  spot uses a cone falloff (inner/outer cone cosines with a squared edge for a
  soft boundary) times **inverse-square distance attenuation** with an optional
  range cutoff. **Point lights** reuse the same path as a spot with a full 360°
  cone (a `cos(outer) = −1` sentinel collapses the cone term).
- **Torch-fire flicker.** Spot lights can animate like firelight: a cheap
  value-noise drives per-light **intensity flicker**, and a second noise sampled
  in the plane perpendicular to the cone axis **wobbles the cone edge**, so the
  lit pool "dances" on surfaces.
- **glTF light import.** `KHR_lights_punctual` lights are read from models and
  resolved to world space via their owning scene node. glTF stores luminous
  intensity in candela; it is normalized to a radiometric-scale value (dividing
  out the 683 lm/W luminous-efficacy constant) so Blender-authored brightness
  reads correctly under inverse-square + tonemapping.
- **Shadows.** A depth-map shadow pass with 3×3 PCF filtering is available as a
  shader variant.

### 2.3 Scene Graph

- **Entities** are generation handles backed by per-component contiguous storage.
- **Transform hierarchy:** each entity has a local TRS; a stable
  parent-before-child pass propagates world matrices. **Both previous and current
  world transforms are kept** so presentation can interpolate between fixed
  ticks. Visibility and world-space bounds inherit down the hierarchy; entity
  groups bind subtrees to update-group state.
- **Model instantiation** is atomic: a loaded model maps its glTF node hierarchy
  onto engine entities, wiring parents and local transforms while sharing the
  immutable mesh/skin/material subresources by handle.

### 2.4 Asset Loading (glTF / GLB)

- GLB is parsed **from memory** through a private cgltf adapter and converted to
  engine-owned CPU descriptions **before** any GPU work.
- Meshes, materials, skins, skeletal clips, node-transform clips, cameras, and
  punctual lights become **subresources** with deterministic local IDs and
  optional source names; lookup is typed and reports exact / not-found /
  ambiguous rather than leaking parser indices.
- The load path is a set of observable stages — I/O → container parse → image
  decode → CPU convert → GPU upload → **Ready** — so progress and failures are
  visible and cancellation is safe.
- Skeletal-animation channels and ordinary node-transform channels from the same
  GLB are treated as **distinct runtime resources**.

### 2.5 Skeletal & Node Animation

- Two animator kinds: a **skeletal animator** (drives a joint palette) and a
  **node-transform animator** (drives scene-node TRS).
- **GPU skinning:** joint matrices are uploaded as a palette; the skinning vertex
  shader blends up to four weighted joint influences per vertex. Because the
  palette is only computed for *playing* animators, the engine never pauses a
  skinned character on its rest pose (which would corrupt the mesh) — it keeps
  the idle clip looping instead.
- Sampling is independent from the scene, then bound to scene transforms and the
  renderer palette. Higher-level features: **cross-fade blending**, synchronized
  **locomotion blend**, two-phase **desired/achieved root motion**, timeline
  **events**, and **socket attachments** (e.g. a spark emitter parented to a
  joint).

### 2.6 Animation Smoothing (Blending)

- Transitions between cycles are smoothed with **cross-fades**: the animator
  linearly blends the outgoing and incoming poses over a short fade duration and
  reports a distinct *CrossFading* state during the blend.
- The showcase hero state machine uses this for Idle↔Run and jump transitions
  (longer blends for locomotion, snappier for jumps), with jump-completion
  detection that ignores the transient CrossFading state so an entering blend is
  never mistaken for a finished jump.

### 2.7 Paths & Curves

- **Paths** support polyline, Catmull-Rom, and cubic-Bezier types. An
  **arc-length table** makes constant-speed sampling by distance possible;
  **followers** move along a path with loop modes (once / loop / ping-pong) and
  optional tangent-aligned orientation. Bezier path data is imported from a
  Blender export format.
- **Curves & tweens.** Scalar / Vec3 / Color curves are immutable keyframed data
  with selectable interpolation; **tweens** are bounded runtime instances that
  animate targets with explicit fixed-step or presentation-time domains and loop
  modes.

### 2.8 Collision

- A **2D collision system** provides segment / AABB / circle / capsule / trigger
  shapes with narrow-phase overlap tests and ray/shape casts, stable conditional
  filters, one-way classification, and kinematic **sweep-and-slide** motion with
  step/slope/grounding assistance.
- A **3D spatial** layer provides frustum-vs-AABB/sphere classification
  (outside / intersects / inside), which the renderer uses for culling.

### 2.9 Particles

- Validated emitter descriptions compile into **fixed-capacity
  structure-of-arrays pools**; simulation is CPU-side and deterministic, and the
  result is emitted as **instanced render submissions**. Simulation and rendering
  are kept separate so fixed-step and presentation-time effects coexist.
- **Emission:** continuous or burst; spawn shapes point / segment / box / circle
  / sphere / shell. Per-particle drag and turbulence phase are sampled once at
  spawn; size-over-life and fade stay deterministic and allocation-free.
- **Appearance:** procedural **soft-disc / tapered-flame / irregular-smoke**
  coverage masks (no atlas required) or an authored atlas; blend modes cover
  additive and premultiplied-alpha (alpha smoke is sorted back-to-front within
  its batch); camera-facing / Y-constrained / world-fixed billboards.
- **Quality:** density tiers (Full / Reduced / Disabled), a rate scale, and
  decorative-culling for reduced-atmosphere mode.
- **Showcase usage:** fire + smoke sources are placed data-drivenly at spot-light
  positions, distance-culled when off-screen, and budget-scaled to bound total
  particle/fillrate cost.

### 2.10 Audio

- A private miniaudio + stb_vorbis adapter provides decoded **clips** and
  streamed sources, mixing **buses**, optional **spatial voices**, and audio-clock
  fades that are independent of frame rate. Browser autoplay restrictions are
  handled through an explicit device unlock/activation path.

### 2.11 UI & Diagnostics

- A small **retained UI** layer (elements, fonts, nine-slice panels, text) plus
  fixed-capacity immediate diagnostic controls and debug primitives (lines,
  AABBs, spheres). The showcase integrates **Dear ImGui** through an end-of-frame
  `on_imgui` hook while the GL context is current.

### 2.12 Input

- Raw keyboard / mouse / gamepad / touch events are normalized and **frozen into
  an immutable snapshot per fixed tick**, so simulation reads a stable input
  state. Higher-level input actions build on top of raw events.

### 2.13 Time, Update Groups & Quality

- A **bounded fixed-step accumulator** with a catch-up budget drives simulation;
  an interpolation alpha drives smooth presentation between ticks.
- **Update groups** carry independent clocks and Running / Paused / SingleStep
  transitions, letting subsystems pause without losing accumulated time.
- **Quality coordination** applies renderer/particle/audio changes through a
  staged transaction that builds replacement resources before swapping settings,
  so a quality change never leaves the frame in a half-applied state.

---

## 3. Cross-Cutting Approaches

- **Typed generation handles** everywhere — safe identity without ownership
  transfer or dangling pointers.
- **PIMPL + private backends** — no OpenGL/GLFW/GLAD/Emscripten/cgltf/miniaudio/
  stb/KTX type ever crosses a public boundary.
- **Deferred, context-scoped GPU deletion** — resource teardown always precedes
  backend destruction.
- **Data-driven scenes** — a `game.cfg` scene registry plus per-scene JSON
  manifests describe cameras, lights, entities, paths, particle sources, and
  tiling; the engine code configures *how* to load, the data files decide *what*.
- **Build-enforced architecture** — public headers compile without private
  include paths, the module graph is acyclic, and optional modules do zero work
  when disabled.

---

## 4. Related Documents

- [implementation-milestones-and-details.md](implementation-milestones-and-details.md)
  — milestone backlog with done/planned status and low-level implementation notes.
- [minimal-opengl-3d-engine-specification.md](minimal-opengl-3d-engine-specification.md)
  — the normative specification.
