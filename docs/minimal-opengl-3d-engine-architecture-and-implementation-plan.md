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
| **Presentation & apps** | UI/debug layer and standalone applications: the native `engine_showcase` laboratory, plus the planned single-scene `platformer_playable_demo` — the WebGL2/browser target, assembled by reusing showcase gameplay modules rather than forking them. Use only public engine modules. |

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

### 1.5 Design Discipline

The engine and its showcase applications follow the same standing rule of thumb:
feature work must preserve separation of concerns and avoid "God object" growth.
Systems, controllers, services, and data structures should have bounded
responsibilities, explicit ownership, and narrow public contracts.

- Apply OOP/OOD deliberately: encapsulate invariants, hide backend details behind
  interfaces, prefer composition over inheritance, and keep lifetime ownership
  obvious.
- Use SOLID, dependency inversion, acyclic dependencies, RAII, and data-oriented
  layouts where they serve clarity, performance, or testability.
- Use GoF patterns as a vocabulary for recurring design problems, not as ceremony:
  e.g. Strategy for selectable behavior, Facade for subsystem boundaries,
  Factory/Builder for validated resource construction, Observer/Event Queue for
  decoupled notifications, and State for explicit runtime modes.
- Keep application features isolated behind focused modules. Rendering
  submission, input handling, animation state, debug drawing, particles, lighting,
  scene loading, and gameplay/test fixtures should not accumulate in one class or
  translation unit.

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
- **Shadows.** Three interchangeable techniques sit behind one `IShadowTechnique`
  **Strategy**, picked from the active shadow method by a **factory** and
  selectable at runtime (UI) or per scene (JSON):
  - **Stencil shadow volumes** — silhouette extrusion darkened through the stencil
    buffer; casts on any surface but the most expensive.
  - **Planar projected shadows** — caster hulls flattened onto the ground plane;
    cheapest, but shadows land on the floor only.
  - **Shadow mapping** (default) — renders one depth map per shadow-casting light
    into a depth **texture-array atlas** and compares with 3×3 PCF in the lit
    shader, so every light shadows the casters it lights. The lights that receive
    a map are chosen **camera-independently** by proximity to the casters (a
    skinned character is located from its skinned hull, since its world position
    lives in the joint palette rather than a static bound).
  Shadowing is applied **multiplicatively**, so a shadowed surface darkens toward
  the same tone as an unlit one instead of a flat grey overlay. GLSL array sizes
  (max shadow maps, max spot lights) are injected from single authoritative C++
  constants at shader-preprocess time.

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
- The showcase hero state machine uses this for Idle↔Run and jump transitions:
  locomotion blends are moderate, jump-in is short for responsive takeoff, and
  jump-out/landing is longer so returning to Idle/Run remains visibly blended.
  Jump-completion detection ignores the transient CrossFading state so an
  entering blend is never mistaken for a finished jump.

### 2.6.1 Locomotion, Path, and Jump Synchronization

- **Problem.** Actor translation, path-follower distance, jump physics, and
  skeletal clip playback are separate clocks unless a controller explicitly
  synchronizes them. If the path follower advances by `dt` while the jump clip
  plays independently, the hero can keep sliding along the path during a jump,
  land at a different moment than the animation, and show visible foot sliding.
- **Rule.** Each controlled actor has one authoritative locomotion owner. The
  owner decides the desired state (`Idle`, `Run`, `JumpStart`, `Airborne`,
  `Land`), computes the achieved movement for the fixed tick, and then drives
  animation phase/speed from that movement or consumes animation root motion.
  Path followers, physics, and animation must not independently apply competing
  world translation to the same actor.
- **Strategy boundary.** The showcase uses a `HeroLocomotionController` with
  selectable synchronization strategies. `HeroController` owns high-level hero
  state and clip transitions; the locomotion controller owns translation,
  jump/path progress, and movement telemetry; concrete strategies decide how the
  desired movement is generated.
- **`PathDrivenSyncStrategy`.** When the path or X-axis motion is authoritative,
  the strategy measures the actual applied horizontal distance after
  collision/path/crate constraints and sets animation speed from
  `actual_speed / authored_clip_speed`. Jump clips are scaled to the physics
  flight time (`2 * jump_impulse / gravity`), and a running jump advances path
  distance from normalized jump phase plus achieved horizontal range instead of
  letting the follower tick freely until landing.
- **`PathRunRootJumpSyncStrategy`.** Running remains controller/path driven:
  root motion is disabled while the hero is grounded, so in-place run clips can
  scale cleanly from achieved movement speed. When a jump starts, the strategy
  temporarily enables request-clamped root motion and gives the clip an authored
  takeoff/anticipation phase before physics applies the upward impulse. Standing
  jumps hold physics until the measured `Jump_High` crouch point; running jumps
  keep a shorter response delay. During the jump, gameplay translation remains
  controller/path/physics owned; authored root translation is acknowledged only
  for the same-direction displacement the actor body actually accepted that
  tick. Unaccepted crouch, squash, torso lean, and lift cues remain in the
  rendered pose, while accepted displacement cannot linger as a visual-only root
  offset and snap away when the clip ends. Jump-down clips use the same contract
  with scaled vertical descent, consuming the authored root channel while moving
  the actor body to the measured landing height. The jump animation plays at
  authored speed, and airborne facing uses the locked takeoff direction rather
  than per-frame root-delta sign to avoid X/-X flicker. After landing, the
  strategy disables root motion again. The animator's request-clamped extraction
  preserves unconsumed selected-root pose instead of replacing it with identity,
  because imported skeletons may encode model-to-skeleton orientation and action
  pose on that joint.
- **Runtime selection.** The showcase exposes an ImGui control to switch between
  strategies at runtime; `PathRunRootJump` is the default. Switching strategies
  also switches the animator's root-motion policy so disabled strategies do not
  continue producing movement requests.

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
  particle/fillrate cost. Effects are **off by default** and turned on/off at
  runtime from the UI (a master toggle plus per-effect fire/smoke controls).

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
- **OOP/OOD design discipline** — separation of concerns is mandatory across
  engine and app code; use established software architecture principles and GoF
  patterns when they make ownership, dependency direction, or behavior selection
  clearer.
- **Build-enforced architecture** — public headers compile without private
  include paths, the module graph is acyclic, and optional modules do zero work
  when disabled.

---

## 4. Related Documents

- [implementation-milestones-and-details.md](implementation-milestones-and-details.md)
  — milestone backlog with done/planned status and low-level implementation notes.
- [minimal-opengl-3d-engine-specification.md](minimal-opengl-3d-engine-specification.md)
  — the normative specification.
