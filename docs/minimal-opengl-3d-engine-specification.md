# Minimal High-Performance Multi-Purpose OpenGL 3D Engine Specification

## Introduction

This document is the authoritative specification for a small, high-performance, multi-purpose, reusable C++ 3D engine — an independent runtime library intended as the foundation for small 2D, 2.5D, and 3D real-time applications. It defines what the engine must do, where its boundaries lie, and what any conforming implementation is expected to deliver. Architecture realization, milestone sequencing, testing, and release evidence are covered separately in the [Engine Architecture and Implementation Plan](minimal-opengl-3d-engine-architecture-and-implementation-plan.md).

The engine targets OpenGL 3.3 Core Profile natively and compiles to WebAssembly/WebGL2 via Emscripten from the same codebase. It runs on a deterministic fixed-step simulation clock with render interpolation, delivers input as immutable per-tick snapshots, and maintains allocation-free steady-state hot paths. Its capabilities span a PBR forward renderer with shadow mapping and post-processing; runtime GLB asset loading; a scene graph with skeletal animation, spline paths, and 2D collision; spatial audio; particles; screen-space UI; and a built-in diagnostic layer — all observable in debug builds without release overhead.

Being application-agnostic, the engine carries no domain model or game rules. A 2D game uses the orthographic camera and instanced sprite renderer; a 2.5D title layers billboards over a perspective view; a full 3D scene brings in GLB models, skeletal characters, dynamic lights, and a post-process stack — all through the same public API and the same CMake toolchain for both native and browser targets.

**What the engine covers:**

| Responsibility | Engine coverage |
| --- | --- |
| **Rendering** | PBR forward renderer; opaque, masked, and transparent queues; GPU instancing and skeletal skinning; directional shadow maps; offscreen render targets; post-processing (fog, color grading, bloom-like glow, vignette, FXAA). |
| **Physics simulation** | 2D collision primitives, layer masks, one-way surfaces, ray casts, sweeps, triggers, broad phase, and a kinematic sweep-and-slide character controller. Rigid-body dynamics and fluid simulation are out of scope. |
| **Scene management** | Entity/component scene graph; parent/child transforms; cameras; update groups with independent clocks, pause, and single-step; visibility and bounds. |
| **Input handling** | Keyboard, mouse, gamepad, touch, and text/IME events; named action bindings; focus clearing; immutable per-tick snapshots. |
| **Animation** | Skeletal clips (STEP/LINEAR/CUBICSPLINE); cross-fades; locomotion blending; additive masked layers; root-motion extraction; spline-path followers; curves and tweens. |
| **Audio** | WAV/OGG playback; streamed music with gapless and loop-point support; 3D distance attenuation; bus mixing; browser audio-unlock handling. |
| **Game logic / scripting** | Out of scope — domain rules, progression, and behavior belong to the host application. |
| **Asset management** | Runtime GLB loading; typed asset states; dependency-aware cache; async GPU upload; cancellable grouped load sessions with aggregate progress. |
| **UI rendering** | Screen-space quads, nine-slice panels, baked-font text, clipping, layering, and DPI-aware layout; separate from 3D scene rendering. |
| **Profiling and diagnostics** | Per-frame counters for draws, triangles, state changes, memory, animations, collision, and allocations; debug drawing for bounds, skeletons, colliders, lights, and paths; standalone laboratory applications for animation, collision, particles, and shader validation. |
| **Networking** | Out of scope. |
| **Platform abstraction** | Native (macOS, Ubuntu, Windows) via OpenGL 3.3 + GLFW; browser via Emscripten/WebGL2 — same public API and CMake toolchain for both targets. |

## 0. Requirement Language and Baseline

| Term | Meaning |
| --- | --- |
| **Must** | Required for the engine baseline or an explicitly named capability profile |
| **Should** | Expected implementation; deviation requires a documented reason |

Baseline:

- Language: C++20.
- Build system: CMake 3.25 or newer.
- Native graphics: OpenGL 3.3 Core Profile.
- Portable graphics subset: features that map cleanly to OpenGL ES 3.0 and WebGL2.
- Native window/context/input/timing: GLFW 3.
- Native OpenGL loader: GLAD.
- Shaders: portable GLSL bodies compiled as GLSL 330 Core or GLSL ES 300.
- Runtime 3D interchange format: glTF 2.0 binary `.glb`.
- Initial execution model: single-threaded simulation and rendering with asynchronous file/network completion.
- Public naming: the implementation plan selects a domain-neutral library/package identifier and a dedicated domain-neutral C++ namespace.

## 1. Product Goals

The engine must be:

- **Small:** every runtime subsystem must have a demonstrated application or sample use case.
- **Fast:** predictable data ownership, batching, culling, instancing, GPU skinning, and allocation-free steady-state hot paths.
- **Simple:** one primary renderer, one primary model path, explicit lifecycle, shallow APIs, and visible failure handling.
- **Multi-purpose within scope:** the same runtime must support small 2D, 2.5D, and 3D applications through composition and reusable configuration.
- **Reusable:** public headers and engine source remain independent of application-domain types and assumptions.
- **Portable:** the same public API and engine modules build for native OpenGL and Emscripten/WebGL2.
- **Observable:** frame, asset, resource, animation, collision, audio, and memory behavior must be inspectable in debug builds.

The engine is a focused runtime with supporting asset tools for small real-time projects.

## 2. Supported Feature Set

The engine must implement every capability below. Priority indicates architectural significance and dependency order. Every listed capability is required; configurable capabilities support application-controlled enablement.

### Priority 1 — Foundation and Portability

- Core lifecycle, configuration, typed results/errors, logging, assertions, events, generation handles, deterministic cleanup, and fixed-step timing with render interpolation.
- Engine math/value types for vectors, matrices, quaternions, transforms, colors, rays, planes, and bounds.
- A stable public API based on engine-owned values, handles, spans, and interfaces.
- Native window, OpenGL context, and monotonic timing services.
- Browser canvas, WebGL2 context, frame callback, focus, visibility, fullscreen, resize, and context-recovery services.
- Keyboard, mouse, gamepad, touch, and text/IME events; named input actions; multiple bindings; focus handling; and immutable fixed-tick input snapshots.
- Asynchronous native-file and browser-network reads using logical URIs, integrity hashes, cancellation, and typed completion states.
- Asynchronous user-storage blobs with native user-data-directory and browser IndexedDB backends.
- Allocation-free steady-state runtime paths, explicit ownership, deterministic resource lifetime, diagnostics, and memory accounting.
- Reusable scalar, vector, and color curves; common easing functions; and fixed-time or presentation-time tween playback.
- Scene/update groups with explicit active, visible, paused, resumed, and single-step behavior that does not replay accumulated time or events.

### Priority 2 — Rendering and Visual Resources

- OpenGL 3.3 Core and WebGL2 forward rendering through the Portable Baseline capability profile.
- RAII-managed GPU buffers, vertex arrays, textures, samplers, renderbuffers, framebuffers, shader programs, meshes, materials, and typed public handles.
- GLSL 330 and GLSL ES 300 shaders with preprocessing, includes, variants, diagnostics, uniform blocks, native debug hot reload, and application-provided portable shader packages.
- Static, skinned, indexed, non-indexed, and instanced mesh rendering with opaque, masked, and transparent queues.
- Frustum/application culling, render sorting, GPU-state caching, render-to-texture, resize-safe targets, and directional shadow mapping.
- Application-described primary and offscreen camera views with bounded dependency ordering and render-target sampling.
- Directional, ambient, point, and spot/fill lights with per-object light selection.
- Base-color, metallic-roughness, normal, height/bump, baked ambient-occlusion, emissive, alpha, double-sided, and unlit material features.
- Shared base materials, material instances, typed per-instance parameters, per-object overrides, animated texture coordinates, and bounded custom shader parameters.
- PNG/JPEG development textures and KTX2/Basis compressed textures with sRGB/linear metadata, mipmaps, cubemaps, atlases, filtering, wrapping, and anisotropy.
- Fog/mist, color grading, bloom-like emissive glow, vignette, and FXAA-style post-processing controls.

### Priority 3 — Assets, Scenes, and Cameras

- Runtime GLB loading for scenes, nodes, transforms, meshes, materials, textures, cameras, punctual lights, skins, skeletal clips, and ordinary node-transform clips.
- Typed asset states, dependency-aware caching, shared requests, fallback resources, manifests, memory accounting, asynchronous GPU upload, and cancellable grouped load sessions with aggregate progress.
- A minimal scene graph with entity/component storage, roots, parent/child traversal, attach/detach/reparent operations, transform propagation, visibility inheritance, bounds, and destruction policies.
- Shared-resource model/scene instantiation with independent instance state, deterministic node/entity mapping, and atomic rollback.
- Orthographic and perspective cameras with viewport, layer, clear, and post-process settings.

### Priority 4 — Animation and Spatial Runtime

- Skeletons, node-transform clips, stable subresource identity, application-supplied playback metadata, explicit animator controls, STEP/LINEAR/CUBICSPLINE sampling, cross-fades, phase-synchronized locomotion blends, masked additive layers, collision-acknowledged root motion, events, named joint/socket attachments, and GPU skinning.
- Polyline, Catmull-Rom, and cubic Bézier paths with arc-length sampling, nearest-point queries, marker events, orientation, and once/loop/ping-pong followers.
- 2D collision primitives, layer masks, deterministic conditional filters, one-way surfaces, overlaps, rays, sweeps, closest points, triggers, broad phase, kinematic sweep-and-slide movement, and configurable step/slope/grounding assistance.
- Allocation-free 3D ray/plane, ray/AABB, ray/sphere, sphere/AABB, and frustum/bounds queries.

### Priority 5 — Supporting Runtime Services

- WAV/OGG clips, streamed music/ambience, gapless and authored-loop playback, source fades/cross-fades, buses, voice priority/stealing, pan, distance attenuation, listener state, browser unlock, and muted-continuation diagnostics.
- Reusable fixed-capacity emitter-based particles with burst/continuous emission, shape sampling, local/world simulation, deterministic seeds, lifetime curves, atlases, instanced rendering, quality scaling, and capacity policies.
- Immutable hardware capability reporting and mutable runtime quality settings with safe profile changes, dynamic render scale, and effect-density controls.
- Screen-space quads, nine-slice panels, baked-font text, clipping, layering, DPI-aware layout, and premultiplied-alpha UI rendering.
- Immediate diagnostic UI panels, labels, buttons, checkboxes, sliders, collapsible sections, mouse/keyboard navigation, scene inspection, subsystem controls, and health/error status.

### Priority 6 — Validation, Tooling, and Standalone Diagnostics

- Debug drawing for bounds, skeletons, paths, colliders, contacts, triggers, lights, and selected entities.
- Profiling counters and captures for frame phases, draws, triangles, state changes, assets, memory, animations, paths, collision, particles, audio, and allocations.
- Asset validation, packing, hashing, texture/font conversion integration, shader validation, and manifest-generation tools.
- Application-independent engine smoke, animation laboratory, path/collision laboratory, and particle laboratory applications for native and browser execution.

## 3. Responsibility Boundaries

### 3.1 Engine Responsibilities

The engine owns:

- Platform, context, timing, input, file, persistent user-storage, and audio adapters.
- GPU resource lifetime and render submission.
- Portable shader-package validation, program creation, typed material parameters, material instances, and safe renderer reconfiguration.
- Primary/offscreen render-view validation, dependency ordering, and render-target lifetime.
- Runtime `.glb` parsing and conversion into meshes, materials, skeletons, animation clips, and GPU resources.
- Texture and audio decoding/transcoding supported by engine modules.
- Asset cache, logical handles, fallback resources, asynchronous load state, grouped load sessions, and aggregate progress.
- Generic scene, transform, model instantiation, camera, update-group, path, animation, collision, particle, curve/tween, quality-control, and audio facilities.
- Engine-owned asset validation and standalone diagnostic tools.

### 3.2 Host Application Responsibilities

The host application owns:

- Domain entities, behavior rules, progression, interaction policy, and application state.
- Which logical assets to request and when to release them.
- Which assets form a loading group, their priorities, and the domain policy for preload, retry, cancellation, or blocked entry.
- Application data schemas and conversion from domain data into engine scene objects.
- Domain state transitions and authorization of application-specific actions.
- Animation graph configuration, clip selection, domain event responses, and root-motion acceptance.
- Application metadata schemas and the binding of validated loop, event, synchronization, and root-motion metadata to engine clips.
- Application shader sources, material parameter values, emitter definitions, effect placement, and artistic quality policy.
- Render-view composition choices such as whether and when to render a reflection, portal, preview, or other offscreen view.
- Collision layers, authored collision data, conditional-filter and one-way policy, controller acceleration/jump/ledge rules, domain responses, and application state.
- Path content and the behavior that decides when an actor follows or leaves a path.
- Audio content, logical sound identifiers, bus mix, and the domain decisions that start, stop, fade, or cross-fade playback.
- Authored uses of curves and tweens for camera, light, material, UI, or domain transitions.
- Application pause/menu flow and the assignment of scenes/components/audio to engine update or pause groups.

### 3.3 Tool Responsibilities

Offline tools own:

- glTF validation, mesh optimization, tangent generation, joint/influence validation, and bounds generation.
- Texture conversion to KTX2/Basis and audio conversion to approved formats.
- Shader preprocessing and validation.
- Asset manifests, hashes, transfer sizes, decoded-memory estimates, and dependency graphs.
- Font-atlas generation.

Runtime loading consumes validated runtime files directly and operates independently of DCC applications.

### 3.4 `.glb` Loading Decision

Runtime `.glb` loading is an engine responsibility. It is inherently coupled to engine mesh layouts, materials, skeletons, animation clips, textures, buffer uploads, caching, and GPU lifetime. Centralizing it in the engine preserves reuse across host applications.

The engine returns typed model and scene resources and instantiates them through the generic scene-resource contract in Section 12.4. Each host application assigns domain meaning to the resulting entities and components.

## 4. Target Platforms and Portability

### 4.1 Native Baseline

- macOS 13 or newer on Apple Silicon is the primary native and release-gating macOS target; Intel macOS builds are validated when a runner is available.
- Ubuntu 22.04 LTS or newer, x86-64, primary native target.
- Windows 10/11 remains a supported build target; release qualification requires a compatible build and runtime environment.
- The application requests OpenGL 3.3 Core or a compatible higher core profile and reports capability diagnostics during startup.

### 4.2 Browser-Ready Baseline

The initial native implementation must remain compatible with a future Emscripten/WebGL2 build:

- Use the OpenGL ES 3.0/WebGL2 Portable Baseline feature subset: vertex array objects, vertex/index buffers, color and depth textures, samplers, depth-compare samplers, framebuffer objects, instancing, uniform blocks, GLSL ES 300 shaders, and shadow-sampling functions.
- Use asynchronous byte-oriented file access, browser-owned frame callbacks, logical asset URIs, single-threaded baseline execution, and gesture-based audio activation.
- Represent browser services through engine-owned public types.
- Detect capabilities rather than selecting behavior from a user-agent string.
- Handle canvas resize, focus, suspension, fullscreen, device-pixel ratio, and WebGL context loss.

### 4.3 Browser Toolchain

When the browser target is enabled:

- Compile with Emscripten to WebAssembly.
- Require WebGL2 with minimum and maximum WebGL version set to 2.
- Use Emscripten's browser main-loop integration.
- Fetch hashed manifest assets asynchronously.
- Use the same single-threaded runtime model as the native baseline.
- Build both a standalone page and an embeddable form through the same engine entry point.

## 5. Architecture and Module Dependencies

| Module | Permitted dependencies |
| --- | --- |
| Platform | Core |
| Collision | Core |
| Path | Core |
| Animation | Core |
| Curve/tween | Core |
| Particle | Core and renderer |
| Audio | Core and Platform through the audio-adapter interface |
| Renderer | Core and Platform through the context-adapter interface |
| Assets | Core and renderer/audio upload interfaces |
| Scene | Core and assets plus renderer/animation/collision/path/curve/particle/audio handles |
| Quality | Core and renderer/particle/audio control interfaces |
| UI/debug | Core and renderer |
| Applications | Public engine modules |
| Standalone applications | Public engine modules |
| Tools | Asset formats and schema libraries |

Rules:

- Dependency direction is host application to public engine modules.
- Engine module dependencies form an acyclic graph.
- Shared value types live in `core`, and cross-module ownership remains singular and explicit.
- Raw GLFW, GLAD, OpenGL, Emscripten, miniaudio, cgltf, and third-party JSON types remain in implementation boundaries.
- Public resources are represented by engine-owned typed handles and value types.
- Optional modules support explicit initialization and zero update/render work while inactive.

Platform exposes typed adapter interfaces for graphics context, input, file access, timing, and audio-device integration.

Required logical modules:

| Module | Required responsibility |
| --- | --- |
| Core | Lifecycle, time, update groups, events, configuration, logging, results, and handles |
| Platform | Window/canvas, input events, timer, file access, persistent user storage, and graphics context |
| Renderer | Graphics device, resources, materials, cameras, queues, and passes |
| Assets | Asynchronous reads, loaders, manifests, cache, fallbacks, and stable subresource identity |
| Scene | Entity IDs, model/scene instantiation, scene graph, transforms, component storage, activation, visibility, and bounds |
| Animation | Skeletons, clips, metadata bindings, controls, sampling, blending, root-motion acknowledgement, events, and skinning |
| Path | Path resources, arc-length sampling, and followers |
| Curve/tween | Curve values, easing, fixed/presentation timelines, groups, and validated target bindings |
| Collision | 2D primitives/queries/filters/one-way surfaces/kinematic support and 3D queries |
| Particle | Emitter resources, fixed-capacity simulation, instanced submission, quality scaling, and diagnostics |
| Audio | Clips, streams, sources, buses, and backend commands |
| Quality | Immutable capability reporting and safe mutable presentation-setting transitions |
| UI/debug | Text, quads, diagnostic controls, debug drawing, counters, and inspection |

## 6. Core Runtime

### 6.1 Application Boundary

The application boundary must provide:

- Engine configuration containing application identity, initial display size, fixed-step duration, catch-up limit, audio enablement, and debug-service enablement.
- An initialization phase that receives public engine services and returns a typed result.
- A fixed-update phase that receives an immutable fixed-step context.
- A frame-construction phase that receives presentation context and produces an immutable render scene.
- A shutdown phase that releases application-owned state before engine devices are destroyed.
- One engine entry point that owns platform, rendering, audio, timing, and lifecycle orchestration.

Names may evolve while the responsibility contract remains stable: the engine owns platform/render/audio lifecycle; the host application owns domain state and render-scene composition.

### 6.2 Lifecycle

Lifecycle states are Uninitialized, Initializing, Ready, Running, Suspended, Shutting Down, Terminated, and Failed. Valid transitions are explicit and observable.

- Constructors create valid CPU-only objects.
- GPU/audio/file initialization reports explicit `Result<T>` failures.
- Partial initialization cleans up completed stages in reverse order.
- Shutdown order is application scene, assets, renderer/audio resources, devices, then platform/context.
- Fatal failures include a stable diagnostic code and readable message.

### 6.3 Time and Main Loop

- Fixed simulation timestep is configurable and defaults to 1/60 second.
- The catch-up budget equals the fixed-step duration multiplied by the maximum catch-up step count. The default maximum is five steps, approximately 83.33 ms at 60 Hz.
- Each display frame executes at most that many catch-up fixed ticks. Wall time and accumulator surplus beyond the budget are discarded; the engine records the discarded duration and increments the dropped-time diagnostic counter.
- Each fixed tick advances Running update groups and an explicitly requested SingleStep group according to Section 12.5; Paused groups do not accumulate independent catch-up time.
- Render transforms interpolate between previous and current fixed states.
- Collision, events, path progression, and authoritative simulation decisions use fixed state only.
- Simulation speed remains stable at display refresh rates from 30 to 144 Hz.

Each native frame performs these phases in order:

1. Poll platform events.
2. Accumulate wall-clock time.
3. Execute fixed updates for eligible update groups up to the configured catch-up limit.
4. Drain the engine-owned completion queue at a safe phase. Native I/O and browser event-loop callbacks populate this queue between frames.
5. Build the interpolated render scene.
6. Render and present the frame.

The browser loop executes the same phases from one browser-owned frame callback and continues rendering while outstanding I/O completes asynchronously.

### 6.4 Ownership and Handles

- Use value ownership and unique ownership for created objects. Shared resource lifetime is represented by generation-checked engine handles backed by one authoritative owner.
- Entities and resources use `{index, generation}` handles with explicit stale-handle diagnostics.
- OpenGL wrappers are movable and non-copyable.
- Non-owning references have lifetimes bounded by their authoritative owner.
- Engine services are passed explicitly through construction and initialization boundaries.
- Resource destruction waits until submitted frames release their references.

### 6.5 Events

- Events are small value objects or typed IDs.
- Dispatch occurs at defined safe phases.
- Structural event-driven changes are queued and applied at the next safe phase.
- Animation markers, collision triggers, input actions, asset completions, and lifecycle notifications use typed channels or queues rather than string-only global broadcasting.

### 6.6 Math and Geometry Values

- Public value types include `Vec2`, `Vec3`, `Vec4`, `Mat3`, `Mat4`, `Quat`, `Color`, `Rect`, `Ray`, `Plane`, `Aabb`, `Sphere`, and `Frustum`.
- The engine uses a right-handed world with +X right, +Y up, and +Z toward the viewer; angles use radians, world distance uses meters, and time uses seconds.
- Runtime GLB data uses the same right-handed, +Y-up coordinate basis and meter scale. The loader preserves this basis without a handedness flip; content requiring a different orientation or scale is converted by the offline asset pipeline or an explicit application root transform.
- Transform composition, inversion, decomposition, projection, unprojection, interpolation, and finite-value validation are provided.
- Debug builds validate finite public math inputs and intermediate transforms; detection produces an assertion and diagnostic containing the operation and offending value. Release builds use validated inputs and asset-boundary checks.
- Quaternion construction, normalization, multiplication, shortest-path interpolation, and vector rotation are provided.
- Geometry values support overlap, containment, transformation, union, closest-point, and distance operations where applicable.
- Public math semantics remain stable while GLM supplies the internal implementation.

## 7. Platform, Input, and File Services

### 7.1 Platform Services

- Window or canvas creation.
- OpenGL/WebGL-compatible context creation.
- High-resolution monotonic timing.
- Keyboard, mouse, gamepad, touch, and text/IME input.
- Resize, focus, visibility/suspension, fullscreen, and close events.

### 7.2 Input

- The engine input-binding layer maps platform events to named application actions.
- `InputSystem` produces an immutable `InputSnapshot` for each fixed tick.
- Snapshot data includes pressed, held, released, and analog values.
- Multiple bindings per action are supported even when a rebinding UI is absent.
- Gamepads expose stable device IDs, Standard Gamepad-compatible buttons/axes, dead-zone processing, connection events, and action binding.
- Touch exposes stable contact IDs, position, movement, pressure when available, and begin/move/end/cancel phases.
- Text input exposes UTF-8 committed text and composition start/update/commit/cancel events independently from physical-key actions.
- Losing focus clears held state to prevent stuck actions.
- Browser keys prevent page behavior only while the engine canvas owns focus.

### 7.3 File Access

The file service accepts a logical URI and completion callback, returns a typed cancellable request handle, and provides cancellation through that handle.

- Native implementation reads ordinary files initially but reports completion through the same queue as browser fetches.
- Browser implementation resolves logical IDs to hashed URLs and fetches bytes asynchronously.
- Parsers accept memory spans through the platform-independent byte API.
- Completion distinguishes success, cancellation, missing resource, I/O/HTTP failure, decode failure, and hash mismatch.
- Boot code can synchronously access embedded bytes; all runtime disk/network asset reads use asynchronous completion.

### 7.4 Persistent User Storage

- The engine provides asynchronous read, write, delete, existence, and quota/status operations for application-owned byte blobs.
- Native storage resolves to the platform-appropriate per-user application-data directory.
- Browser storage uses IndexedDB and exposes quota, permission, transaction, and unavailable-storage diagnostics.
- Writes use atomic replacement semantics where the platform provides them.
- Host applications own serialization schemas, version migration, slot naming, and domain-state interpretation.

## 8. Renderer

### 8.1 Rendering Model

Use a compact forward renderer optimized for small scenes, a limited number of lights, 3D actors, layered backgrounds, particles, and lightweight post-processing.

Required capabilities:

- Indexed and non-indexed mesh rendering.
- Static and skinned vertex formats.
- Instanced rendering.
- Opaque, masked, and transparent queues.
- Orthographic and perspective cameras.
- Frustum and application-visibility culling.
- Directional, ambient, point, and spot/fill lighting within fixed limits.
- Render-to-texture framebuffers and resize-safe attachments.
- Texture atlases and texture sampling controls.
- Debug lines, wire bounds, skeletons, contacts, paths, and text.
- GPU state caching and per-frame counters.

### 8.2 Frame Construction

The engine first validates and orders the frame's primary and offscreen render views. Each scheduled view is then constructed in this order:

1. Apply queued GPU uploads and safe deletions.
2. Resolve camera and view data.
3. Cull invisible submissions.
4. Sort opaque and masked items by pipeline, material, and mesh.
5. Render the background and opaque world.
6. Render skinned actors and masked foliage.
7. Sort transparent items by coarse layer and depth.
8. Render water, particles, and atmosphere.
9. Run configured post-processing.
10. Render UI/debug overlays when enabled for that view and publish counters.

The host application submits immutable render descriptions through engine APIs; the renderer owns OpenGL commands.

### 8.3 GPU Resource Types

Required RAII wrappers:

- `ShaderProgram`.
- `Buffer`.
- `VertexArray`.
- `Texture`.
- `Sampler`.
- `Framebuffer`.
- `Renderbuffer`.
- `Mesh`.
- `Material`/pipeline state.

Public APIs expose typed engine handles. Missing resources use obvious fallback textures, meshes, materials, and shaders.

### 8.4 GLSL Contract

Desktop and browser builds share shader bodies with generated platform prologues:

- Desktop: `#version 330 core`.
- Browser: `#version 300 es` plus required precision declarations.

A project shader preprocessor must:

- Expand project-owned `#include` directives.
- Inject platform version/precision and feature defines.
- Preserve source-file and expanded-line mappings for errors.
- Generate variant keys from an allowlisted set of features.
- Detect recursive includes and unknown variant options with mapped diagnostics.
- Accept engine and application shader packages through the same portable preprocessing, validation, and lifecycle contract.

Each shader package declares its stages, vertex contract, render queue, fixed pipeline state, required uniform blocks, typed material parameters, texture/sampler slots, and allowlisted variant dimensions. Registration validates that declaration before creating any program. Applications select registered packages and set declared parameters through engine handles; they do not issue OpenGL commands or depend on backend shader objects.

Shader rules:

- Explicit vertex attribute locations.
- Named `std140` uniform blocks for frame, view, object, material, light, and skin data.
- Cache uniforms and block bindings before frame traversal.
- Required shaders compile during loading rather than traversal.
- Parameter names, types, array limits, defaults, and required/optional status are available as engine-owned metadata for material creation, tools, and diagnostics.
- Unknown parameters, type mismatches, incompatible vertex formats, missing required blocks, and variant-budget overflow fail with actionable diagnostics.
- Release family budget: at most 48 linked programs unless an accepted profile records a revised budget.
- The canonical budget reserves up to 24 mesh/material programs, four shadow-caster programs, and 20 programs for particles, UI, debug drawing, water/foliage, post-processing, fallbacks, and measured additions. Height mapping and double-sided state share existing programs through uniforms/render state.
- Native debug builds support shader hot reload and retain the last valid program when a reload reports an error.

### 8.5 Mesh Vertex Contract

Supported vertex semantics:

| Semantic | Requirement |
| --- | --- |
| Position | Required for every mesh |
| Normal | Required for lit materials |
| Tangent | Required for tangent-space normal and height mapping |
| Primary texture coordinate | Required for textured materials |
| Vertex color | Supported per vertex |
| Joint indices | Required for skinned meshes |
| Joint weights | Required for skinned meshes |
| Instance attributes | Four world-transform rows, one color-tint value, and one custom-parameter value at fixed documented locations |

- Support unsigned 16-bit and 32-bit indices.
- Prefer 16-bit indices when an asset fits.
- Limit skinned vertices to four joint influences in the Portable Baseline profile.
- Offline tools generate release tangents; runtime tangent generation supports diagnostic and development loading.

### 8.6 Application-Described Render Views

- Every frame has one primary view and can request up to two additional offscreen views in the Portable Baseline profile.
- A render-view description contains a camera handle or immutable camera values, viewport, clear state, layer mask, destination render-target handle, post-process profile, UI/debug inclusion flags, and stable view ID.
- An offscreen target supports fixed pixel dimensions or dimensions relative to the primary internal resolution and recreates its attachments safely after a relevant resize or quality change.
- A later view may sample a texture produced by an earlier view through an ordinary validated texture/material binding.
- View dependencies form a directed acyclic graph. A cycle, duplicate writer, missing target, read/write alias, or attempt to sample a target before production rejects the frame description with an actionable diagnostic.
- The renderer preserves resource lifetime until every consuming view completes and prevents an attachment from being sampled while it is the active write target.
- View ordering is deterministic for equal dependencies and stable IDs. Offscreen views execute before the primary view when the primary samples their results.
- Applications decide whether to use offscreen views for reflections, portals, previews, surveillance views, or other effects; the engine supplies only generic cameras, targets, ordering, and sampling.
- Offscreen view counts, dimensions, draw submissions, and memory are included in renderer diagnostics and application performance budgets.

## 9. Materials, Textures, and Lighting

### 9.1 Material Model

The default lit material follows the useful glTF metallic-roughness subset:

| Property | Requirement |
| --- | --- |
| Base-color factor/texture | Required; texture sampled as sRGB |
| Metallic/roughness factor and texture | Required for default lit material; linear data |
| Normal texture and scale | Required support; tangent-space, linear data |
| Occlusion texture and strength | Required support; affects ambient/indirect term only |
| Emissive factor/texture | Required support; sRGB texture converted to linear |
| Alpha mode | Opaque, Mask, Blend |
| Alpha cutoff | Required for Mask |
| Double-sided | Required |
| Unlit | Required material variant |
| Height/bump texture | Engine extension; optional per material and quality settings |

### 9.2 Material Instances and Animated Parameters

- A material resource contains a shader-package handle, render state, default texture bindings, and an immutable default parameter block.
- A material instance references a base material and stores only validated texture or parameter overrides.
- Supported typed parameters include scalar, integer, Boolean, vector, color, matrix, texture, sampler, UV transform, and bounded arrays declared by the shader package.
- Per-object overrides support tint, opacity, emissive strength, UV offset/scale, and a bounded custom vector without cloning the base material.
- Presentation-time or fixed-time curve/tween bindings can drive declared scalar, vector, color, UV, time, wind, deformation, and normal-scroll parameters.
- Applications can implement portable foliage, water, atmosphere, dissolve, or other project visuals through registered shader packages and material parameters while the engine remains responsible for compilation, binding, resource lifetime, validation, and variant limits.
- Material instance updates are batched and allocation-free after creation. A failed update preserves the previous valid value.

### 9.3 Normal Mapping

- Use tangent-space normal maps and a TBN basis derived from normal, tangent, and handedness.
- Renormalize interpolated basis vectors in the fragment shader.
- Normal-map scale follows the material setting.
- Mirrored UVs must preserve tangent handedness.
- Missing or invalid tangents select the geometric-normal fallback and emit one diagnostic warning.

### 9.4 Height and Bump Mapping

"Bump mapping" is provided through two paths:

1. Tangent-space normal maps for the normal high-performance path.
2. An optional scalar height texture with scale/bias for low-cost parallax UV offset.

Requirements:

- Height mapping changes material UV sampling while preserving authored collision and mesh silhouette.
- Material and quality settings select Off, Low, or Standard height mapping with bounded sample counts.
- The offline asset pipeline should convert height detail into a normal map when dynamic parallax adds little visible value.

### 9.5 Ambient Occlusion

- Support glTF occlusion textures and material strength.
- Apply AO exclusively to the ambient/indirect lighting term.
- Support baked vertex-color AO as an asset convention where useful.

### 9.6 Texture System

- 2D textures, cubemaps, mipmaps, repeat/clamp wrapping, nearest/linear/trilinear filtering, and anisotropy when available.
- PNG/JPEG decoding for development/fallback through `stb_image` or equivalent implementation boundary.
- KTX2/Basis loading and transcoding through the optional KTX module for compressed release textures.
- Capability-driven compressed target selection with an uncompressed fallback.
- Explicit sRGB versus linear texture metadata.
- Complete mip chains for 3D material textures unless explicitly marked UI.
- Texture memory accounting from actual allocated format/mips.

### 9.7 Lighting

Baseline:

- One directional light.
- One ambient/environment color.
- Point and spot/fill lights with application-defined global cap.
- Renderer selects at most four local lights per object in the Portable Baseline profile.
- Baked light/ambient terms are preferred for dense scenes.
- Support one configurable directional shadow map with Off, Standard, and High quality settings.

### 9.8 Transparency

- Masked materials discard fragments through an alpha-cutoff comparison and render with opaque depth behavior.
- Transparent submissions sort back-to-front within coarse application layers.
- Premultiplied alpha is the standard for particles and UI.

### 9.9 Post-Processing

Portable baseline:

- Lighting and material evaluation operate in linear RGB.
- The scene framebuffer uses RGBA8 linear values and a depth attachment.
- Bloom uses a clamped emissive surrogate in a half-resolution buffer.
- Color matrix or small LUT.
- Fog/mist overlay.
- Optional subtle vignette and FXAA 3.11 pass.
- The baseline display mapping clamps final linear RGB to the 0–1 range, then applies the linear-to-sRGB transfer function; the color matrix/LUT supplies the artistic color transform.
- The final pass performs the canonical linear-to-sRGB conversion in shader code for consistent native and browser output.

## 10. Asset System and `.glb` Loading

### 10.1 Asset Handles and Cache

- Typed asset/resource handles: `ModelHandle`, `MeshHandle`, `MaterialHandle`, `MaterialInstanceHandle`, `TextureHandle`, `SkeletonHandle`, `AnimationClipHandle`, `TransformAnimationClipHandle`, `AudioClipHandle`, `ShaderPackageHandle`, `ParticleEmitterResourceHandle`, and `CurveHandle`.
- Handles contain generation data and reject stale use.
- Asset states: Unloaded, Queued, Reading, Decoding, UploadPending, Ready, Failed, Releasing.
- Duplicate requests share one cache entry and completion list.
- Dependencies load before the parent becomes Ready.
- Failed optional assets use fallbacks; required asset failure remains visible to the application.
- Cache records compressed bytes, decoded CPU size, GPU size, dependencies, source hash, and last use.

Deterministic engine-owned fallback resources are:

- A two-by-two magenta/black checker base-color texture.
- An identity tangent-space normal texture with components 0.5, 0.5, 1.0, 1.0.
- A white occlusion texture and black emissive texture.
- A unit-cube mesh with valid normals, tangents, texture coordinates, and bounds.
- A visible unlit error material and shader that render the checker texture.
- A silent audio clip and an empty animation clip with a valid zero pose.

### 10.2 `.glb` Loader

Use cgltf or an equivalent implementation hidden behind the engine loader. The engine must load `.glb` from a memory span.

Required glTF 2.0 support:

| Feature | Baseline |
| --- | --- |
| Binary GLB container | Required |
| Buffers, buffer views, accessors | Required with bounds validation, normalized integer conversion, byte stride, and sparse accessors |
| Scenes/nodes/transforms | Required; both TRS and matrix transforms |
| Triangle meshes/primitives | Required; multiple meshes and primitives per model |
| POSITION/NORMAL/TANGENT/TEXCOORD_0/COLOR_0 | Required as applicable |
| 16-bit and 32-bit indices | Required |
| Embedded images and texture samplers | Required; self-contained runtime GLB is the baseline |
| PBR metallic-roughness materials | Required subset |
| Base color, normal, occlusion, emissive textures | Required |
| Opaque/Mask/Blend and double-sided | Required |
| Skins and inverse-bind matrices | Required |
| JOINTS_0/WEIGHTS_0 | Required; four-influence baseline |
| Animation translation/rotation/scale channels | Required for skeleton joints and ordinary scene nodes |
| LINEAR, STEP, CUBICSPLINE interpolation | Required |
| KHR_materials_unlit | Required |
| KHR_texture_basisu | Required by compressed-texture module |
| Cameras embedded in model | Required; application selects instantiation |
| KHR_lights_punctual | Required; application selects instantiation and applies engine light caps |

Validation requirements:

- Detect out-of-bounds accessors, buffer views, integer overflows, and malformed container ranges.
- Require each sparse accessor count to be at most its accessor count and its reconstructed bytes to fit the configured per-asset decoded-memory cap.
- Validate component/type combinations and index ranges.
- Validate joint indices, inverse-bind count, hierarchy cycles, and weight normalization.
- Validate required vertex semantics for each material path.
- Compute or verify local/world bounds.
- Enforce configurable joint, influence, texture, and primitive limits.
- Preserve source names for application-visible subresource lookup, metadata binding, and diagnostics while typed handles remain runtime identity.
- Preserve the animation target-node identity and classify clips that affect joints, ordinary nodes, or both.
- Report extension compatibility and produce an actionable load error when a required extension lacks an enabled engine module.
- Basis Universal texture data encountered while the compressed-texture module is inactive transitions the asset to Failed with the stable reason “Missing compressed-texture module.”

### 10.3 Subresource Identity and Lookup

- A model resource exposes deterministic enumeration of its scenes, nodes, mesh primitives, materials, skins, skeletal clips, transform clips, cameras, and punctual lights.
- Every subresource has an immutable engine-owned resource-local ID, type, source index, and optional source name. The ID remains stable for the lifetime and content hash of the parent model.
- Lookup is available by resource-local ID. Lookup by source name returns exactly one match, NotFound, or Ambiguous; it never silently selects among duplicate names.
- Source names are preserved as application-visible metadata rather than diagnostics only. Missing names remain explicitly unnamed.
- Asset validation can require non-empty unique names for selected subresource types when an application manifest or metadata sidecar addresses them by name.
- A resolved subresource handle retains the parent model resource. After every retaining reference is released and the parent generation is retired, copied handles reject stale use.
- Applications can bind their own metadata schemas by logical model ID plus validated subresource ID/name without exposing cgltf indices or objects.

### 10.4 Load Pipeline

The load pipeline performs these stages in order:

1. Read the asset bytes.
2. Verify the content hash and integrity metadata.
3. Parse the GLB container and validate its structure.
4. Decode images or transcode compressed textures.
5. Convert accessors into engine-owned layouts.
6. Create CPU descriptions for models, materials, skeletons, skeletal clips, and node-transform clips.
7. Queue GPU uploads for the render/context phase.
8. Publish the Ready handle at a frame boundary.

Parsing produces CPU descriptions. The single-threaded baseline performs GPU upload and deletion only during the render/context phase on the thread that owns the OpenGL or WebGL context.

### 10.5 Asset Manifest

Each entry contains:

| Field | Purpose |
| --- | --- |
| Logical ID | Stable application-facing identity |
| Asset type | Selects validation and loading behavior |
| Hashed runtime URI | Identifies the packaged resource |
| Content hash | Supports integrity and cache invalidation |
| Transferred byte size | Supports delivery budgets |
| Decoded CPU estimate | Supports memory planning |
| GPU memory estimate | Supports residency planning |
| Dependencies | Orders and shares related loads |
| Required/optional classification | Selects failure or fallback policy |

Logical IDs are application-facing. Hashed paths are packaging details.

- Logical IDs are globally unique within one manifest and case-sensitive.
- IDs use lowercase ASCII letters, digits, periods, underscores, hyphens, and forward slashes.
- Forward slashes provide hierarchical namespacing; leading, trailing, and repeated slashes are invalid.
- Content hashes and runtime URIs can change while the logical ID remains stable.

### 10.6 Asset Load Sessions

- A load session groups asset handles under one application-defined request without changing cache ownership or deduplication.
- A session accepts required and optional items, item priorities, and an optional byte/upload budget.
- Session states are Queued, Loading, Ready, Failed, Cancelling, and Cancelled. A Ready session can report optional items that resolved to fallbacks; any failed required item produces Failed.
- It reports total and completed item counts; known total/read/decoded/uploaded bytes; current stage and state; and the stable IDs of failed required or optional items.
- Unknown transfer sizes are reported explicitly and excluded from percentage calculation until known; progress never moves backward after a total becomes known.
- Cancelling a session detaches its completion subscribers and releases only that session's references. Shared cache work continues when another live request needs it.
- Late I/O, decode, or upload completion after cancellation cannot publish callbacks to a destroyed session or revive released application state.
- A failed or cancelled session can be reset and retried; cache entries that are already Ready remain shared, while failed entries re-enter the normal validated load pipeline.
- Sessions expose resident CPU/GPU bytes attributable to their live handles without double-counting shared resources in global accounting.
- Progress and state changes are delivered at documented frame boundaries through typed events and can drive a host loading screen without polling backend objects.

### 10.7 Asset Tools

Engine-delivered tools should provide:

- `validate_assets`.
- glTF validator wrapper.
- Mesh/joint/influence/material checks.
- Tangent and bounds validation.
- Texture conversion and mip generation integration.
- Manifest and hash generation.
- Shader preprocessing and compilation validation.
- Deterministic output within a pinned toolchain/environment.

## 11. Skeletal and Transform Animation

### 11.1 Runtime Data

| Runtime resource | Required data |
| --- | --- |
| Skeleton | Joint parent indices, inverse-bind transforms, and diagnostic IDs |
| Animation clip | Duration, channels, samplers, and default loop policy |
| Transform animation clip | Duration and translation/rotation/scale channels targeting ordinary scene nodes |
| Animator | Active states, playback times, blend weights, parameters, and event cursor |

The guaranteed baseline is 128 joints per skinned draw and four influences per vertex. Host applications may impose smaller validated content limits.

### 11.2 Sampling

- Translation and scale use linear or cubic interpolation as authored.
- Rotation uses shortest-path normalized quaternion interpolation for linear data.
- STEP holds the previous key.
- CUBICSPLINE evaluates glTF Hermite tangents with correct duration scaling.
- Normalize sampled quaternions.
- Support looping, clamping, reverse sampling for tools, and zero/one-key channels.
- Advance animation events exactly once from fixed time; render interpolation updates presentation poses only.

### 11.3 Pose Evaluation

Pose evaluation performs these stages:

1. Sample local joint transforms.
2. Blend the required poses and additive layers.
3. Propagate the joint hierarchy.
4. Combine each animated global joint transform with its inverse-bind transform.
5. Upload the final palette as three four-component affine rows per joint through a `std140` uniform buffer.
6. Skin vertices in the vertex shader.

- One palette upload per visible animated instance per frame unless safely shared.
- The canonical palette layout uses 48 bytes per joint and 6,144 bytes for the 128-joint baseline, remaining within the WebGL2 minimum uniform-block capacity.
- Query hardware limits at startup and report the available joint-palette capacity with a clear baseline-capability result.

### 11.4 Blending

- Provide a pairwise cross-fade primitive between two animation states.
- One-dimensional locomotion blend for idle/walk/run.
- Provide synchronization groups with normalized phase and named markers so compatible cyclic clips preserve gait or mechanism phase while blending or changing speed.
- A synchronized blend samples its sources at a shared phase, preserves phase when a source enters or leaves, and defines deterministic fallback behavior for a clip with missing or invalid markers.
- Additive animation layers with configurable masks and weights.
- Compose locomotion blends and up to two additive layers over pairwise state transitions. The baseline evaluates at most six source clips per animated instance per fixed tick.
- Blend translation/scale linearly and rotation with normalized quaternion interpolation.
- Expose animation parameters and one-shot requests while the host application remains authoritative for domain transitions.

### 11.5 Root Motion and Events

- Import and expose root translation/rotation curves for an application-selected root node or joint identified by stable model subresource ID.
- Root selection is validated when playback metadata is created; a missing, ambiguous, non-ancestor, or incompatible root fails before playback.
- Policies: ignore, analyze-only, controller-owned, request-clamped.
- Ignore samples the authored pose without producing a motion request. Analyze-only exposes motion distance, speed, and rotation without moving the scene entity.
- Controller-owned and request-clamped extract translation/rotation from the visual root so entity motion is not applied twice. Controller-owned accepts an application-provided entity delta; request-clamped first produces an engine desired delta.
- Every request-clamped delta carries the animator handle and fixed-tick sequence. The application/collision layer returns the achieved translation/rotation for that same tick before pose commit.
- The application/collision authority applies the achieved delta to its authoritative body/entity transform. The engine consumes the acknowledgement, exposes desired/achieved/rejected values, and compensates the visual root so rejected motion does not accumulate or penetrate collision.
- A missing or stale acknowledgement is treated as zero achieved motion, emits a diagnostic, and cannot be applied to a later tick.
- Request-clamped root motion is submitted as desired displacement through the application/collision authority; controller-owned motion is supplied by that authority.
- Event markers support footsteps, contacts, attach/detach, interaction commit, and custom typed IDs.
- Loop wrap and large deltas preserve exactly-once event delivery.
- Root translation across a loop wrap is the sum of the end and start translation segments. Root rotation composes the end and start quaternion deltas in playback order and normalizes the result.

### 11.6 Ordinary Node-Transform Animation

- Load, retain, and play GLB translation, rotation, and scale channels that target non-joint scene nodes.
- A transform animator supports play, stop, pause, resume, seek, speed, once/loop/ping-pong mode, completion, cross-fade between compatible clips, and fixed-tick marker events.
- Playback writes local transforms through the scene transform system so hierarchy propagation, interpolation, visibility, bounds, and attachments remain consistent.
- Multiple channels in one clip update atomically at the fixed-step boundary; missing channels preserve the node's authored base component.
- The host application remains authoritative for when a door, mechanism, prop, environment element, or other animated hierarchy starts and what gameplay consequence follows.

### 11.7 Joint Queries and Socket Attachments

- An animator exposes named or stable-ID joint lookup and read-only current/previous presentation transforms for diagnostics, contact checks, and attachment placement.
- A socket resource identifies an animator joint plus a local offset transform and optional semantic ID.
- Scene entities can attach to or detach from a socket while preserving either local or world transform by explicit policy.
- Socket transforms use the evaluated presentation pose for rendering and the fixed pose for gameplay queries.
- Invalid joint/socket references fail visibly and leave the child under its previous valid parent.
- The engine supplies transform and lifetime mechanics; the host application decides what is attached, when attachment changes, and whether an animation event authorizes that change.

### 11.8 Clip Identity, Playback Metadata, and Animator Control

- Skeletal and transform clips are enumerated and resolved through the stable model subresource identity contract in Section 10.3.
- The engine accepts application-supplied immutable playback metadata referencing a resolved clip handle; it does not parse application-specific sidecar schemas.
- Playback metadata supports a stable application clip ID, loop/clamp policy, playback-rate default, event markers, synchronization group and phase markers, selected root node, root-motion policy, and optional authored locomotion speed.
- Metadata validation rejects duplicate application clip IDs, unresolved/ambiguous source clips, out-of-range or nonmonotonic markers, duplicate marker IDs where the descriptor requires uniqueness, invalid synchronization cycles, and invalid root selection.
- Multiple playback descriptors may reference the same immutable source clip with different event, loop, synchronization, or root-motion policies.
- Animator control supports play, stop, pause, resume, restart, seek by seconds or normalized time, playback rate, loop override, pairwise cross-fade, parameter changes, and one-shot requests.
- Controls are queued and applied in deterministic order at the next fixed-step boundary. A local animator pause composes with scene/update-group pause.
- Seeking suppresses event delivery by default. An explicit seek mode can deliver markers crossed by the seek range once in deterministic time/ID order.
- Animator queries expose current and next playback descriptor, state, fixed playback time, normalized time/phase, duration, rate, blend progress, pause state, root-motion request/result, and last delivered marker.
- Pausing or resuming never retroactively emits markers. Restart resets the event cursor and synchronization phase according to the selected playback descriptor.

## 12. Minimal Scene Graph and Entity Runtime

### 12.1 Entity Model

- `EntityId` uses index/generation.
- `Scene` owns entity lifetime and component storage.
- `SceneGraph` exposes root enumeration, parent/child traversal, attach, detach, and reparent operations.
- Reparenting supports keep-local-transform and keep-world-transform modes.
- Entity destruction supports recursive-child destruction or child detachment through an explicit policy.
- Required engine components: Transform, MeshRenderer, SkinnedMeshRenderer, Animator, TransformAnimator, Collider2D, Trigger2D, PathFollower, ParticleEmitter, Light, and AudioSource.
- Application-domain facades store entity/component handles rather than owning engine components.
- Component storage may use contiguous per-type arrays behind a small object-oriented API.

### 12.2 Transforms

- Local position, quaternion rotation, and scale.
- Parent/child hierarchy with cycle detection and actionable reparent diagnostics.
- Cached local/world matrices and dirty propagation.
- Iterative hierarchy propagation in stable parent-before-child order.
- Previous/current fixed world transform for render interpolation.
- Non-uniform scale is supported for static visuals; skinned/collision components validate their supported scale profile.

### 12.3 Visibility and Bounds

- Local and world AABB/sphere bounds.
- Camera-frustum culling.
- Separate application-provided active and visible flags for scene-partition streaming and presentation control.
- Inherited active and visible state through the scene graph.
- Debug rendering of bounds and culled/visible counts.

### 12.4 Model and Scene-Resource Instantiation

- A Ready model resource can instantiate a selected GLB scene or model root into an engine `Scene` under an optional parent entity and application-supplied root transform.
- Instantiation options select the source scene/root, camera and punctual-light creation, initial active/visible state, update group, and validated material overrides.
- Instantiation creates the required entity hierarchy, transforms, mesh/skinned renderers, skin/animator bindings, transform animators, cameras, and lights through public engine components.
- The operation returns a generation-checked runtime `ModelInstanceHandle`, root entity IDs, and deterministic lookup from model node/subresource IDs to created entity/component handles. A model-instance handle is scene-owned and is not an asset-cache handle.
- Multiple instances share immutable meshes, textures, base materials, skeleton definitions, and clips while owning independent transforms, animator playback, material-instance overrides, visibility, and component state.
- Creation is atomic at a safe scene boundary. Any invalid option, missing dependency, capacity failure, or component-creation failure destroys provisional entities and leaves the destination scene unchanged.
- Destroying an instance destroys or detaches its created hierarchy according to the selected policy and releases only that instance's resource references.
- Applications attach domain components and assign gameplay meaning after successful instantiation; they do not reconstruct GLB node hierarchies or backend resources.

### 12.5 Activation, Update Groups, and Pause Semantics

- Active and visible are independent. Visibility gates render submission only; an invisible active entity continues fixed updates, collision, triggers, animation, particles, and audio according to its component settings.
- An inactive entity and its inherited children do not advance engine animation, paths, fixed/presentation tweens, or particles; do not submit rendering/audio; and do not participate in collision, trigger, or spatial-query results.
- Activation changes apply atomically at a safe fixed-step boundary and preserve resident resource handles and component state unless the application explicitly resets them.
- Components can belong to an engine update group. Required group states are Running, Paused, and SingleStep.
- Pausing a group freezes its engine-owned simulation clocks and event cursors while platform events, asset I/O/completions, loading UI, diagnostics, and other running groups continue.
- Resuming a group continues from its preserved times without accumulating suspended wall time, catch-up ticks, retroactive markers, trigger events, particle bursts, or audio one-shots.
- SingleStep advances exactly one fixed tick for the selected group and then returns it to Paused.
- Audio sources declare whether group pause pauses playback, fades a selected bus, or leaves the source running; the application chooses the policy when assigning the source.
- Deactivation clears trigger-pair state through an explicit SilentClear or EmitExit policy selected by the application; reactivation starts from a fresh overlap evaluation.
- The host application owns pause/menu flow, screen activation decisions, group assignment, and domain-state changes.

## 13. Cameras and Path Following

### 13.1 Cameras

- Orthographic and perspective projections.
- Viewport/aspect updates on resize.
- Camera world transform, clear settings, layer mask, and optional post-process profile.
- Cameras can be referenced by primary or offscreen render-view descriptions without transferring camera or render-target ownership.
- Applications compose follow, rail, look-ahead, shake, and transition behavior from camera and path values.

### 13.2 Path Resources

The engine must support reusable paths for moving platforms, ambient actors, insects, camera rails, mechanisms, and scripted movement.

Path types:

- Polyline.
- Catmull-Rom spline.
- Cubic Bézier segments.

`Path3D` stores control points, optional point IDs/events, closed/open state, and an arc-length lookup table. A 2D path is a 3D path whose Z values remain constant.

### 13.3 Path Sampling

Required path operations:

- Sample by normalized path parameter.
- Sample by traveled world distance.
- Query total path length.
- Find the nearest traveled distance to a world-space point.

`PathSample` contains position, normalized tangent, optional normal/up, segment index, and local parameter.

- Build a configurable arc-length table when the path loads or changes.
- Distance sampling must produce approximately constant world speed on curved paths.
- Degenerate and duplicate points produce validation diagnostics and deterministic cleanup. The default collapses points separated by at most 0.00001 m and removes a colinear midpoint when its direction differs from a straight continuation by at most 0.0001 radians.
- Path evaluation is allocation-free.

### 13.4 Path Follower

`PathFollower` supports:

- Speed in meters/second.
- Once, loop, and ping-pong modes.
- Forward/reverse direction.
- Start distance and normalized start parameter.
- Pause/resume.
- Optional orientation along tangent with configurable up vector.
- Fixed-tick marker events.
- Completion notification.
- Kinematic displacement output rather than unconditional transform teleport.

For collision-aware moving platforms/actors, the follower produces the desired fixed-tick displacement; the collision or application layer applies it and reports the achieved transform.

### 13.5 Curves and Tweens

- Reusable curves support scalar, two/three/four-component vector, and color values with step, linear, smooth-step, cubic Bézier, and common ease-in/ease-out interpolation.
- Curves can be sampled directly by normalized parameter or elapsed time and are immutable after validation.
- A tween binds a start/end value or curve to an application-supplied target handle, duration, delay, playback rate, once/loop/ping-pong mode, and completion marker.
- Each tween explicitly uses fixed simulation time or presentation time. Fixed-time tweens are deterministic within a build; presentation-time tweens do not mutate gameplay-authoritative state.
- Tween groups support parallel and sequence playback, pause/resume, seek, cancellation, and deterministic completion ordering.
- The service can drive camera parameters, lights, material-instance parameters, UI values, and other declared engine values without embedding application-specific transitions in the engine.
- Invalid targets or destroyed handles cancel safely and produce a diagnostic without invoking stale callbacks.

## 14. Collision and Spatial Queries

### 14.1 Scope

The collision module provides deterministic-within-build lightweight spatial queries, trigger tracking, and kinematic movement for small 2D, 2.5D, and 3D applications.

The baseline 2D collision module includes primitives, conditional filters, one-way surfaces, broad phase, kinematic sweep-and-slide motion, and reusable step/slope/grounding assistance. The baseline 3D collision module provides the allocation-free query profile in Section 14.7.

### 14.2 2D Primitives

- Line segment.
- AABB.
- Circle.
- Vertical capsule.
- Trigger box/volume.
- Ray.
- Contact point and normal.

Required queries:

- Overlap.
- Ray cast.
- Shape cast/sweep.
- Closest point.
- Ground/surface probe.
- Layer/mask filtering.

### 14.3 Conditional Filters and One-Way Surfaces

- Every collider exposes an engine-owned stable ID, layer, mask, Solid/Trigger/OneWay response, enabled state, and bounded application tag/flags copied into query candidate metadata.
- A query filter contains layer/mask rules, trigger inclusion, ignored collider/body IDs, and an optional application callback receiving immutable query and candidate metadata.
- The callback returns Ignore, Overlap, or Block. It is invoked in stable collider-ID order, must be deterministic, allocation-free, non-mutating, and cannot issue a nested mutation or collision query.
- The same effective filter is applied during broad-phase candidate acceptance, narrow-phase contact selection, sweeps, ground/head probes, step evaluation, ground snap, and trigger tracking.
- A one-way surface declares a normalized blocking normal and tolerance. It blocks motion approaching against that normal when the moving shape starts on or above the blocking side within tolerance; it permits traversal from the non-blocking side.
- Resting support and downward ground probes can retain a previously accepted one-way contact within the configured tolerance without preventing upward departure.
- Drop-through or domain-specific exceptions are expressed through bounded ignored IDs/tags or the application filter for the relevant fixed ticks; the engine owns geometric evaluation while the host owns the policy.
- Initial penetration, near-parallel motion, moving one-way colliders, and tolerance boundaries produce deterministic documented results and contact classifications.

### 14.4 2D Broad Phase

- Static collision is baked into immutable per-scene or spatial-partition arrays.
- Baseline broad phase is a configurable uniform grid.
- Moving bodies update a small dynamic list or dynamic-grid entries.
- Queries return stable collider IDs rather than raw pointers.
- Trigger enter/stay/exit state is computed from stable IDs.

### 14.5 Kinematic Motion

Provide a reusable `KinematicBody2D`/sweep-and-slide primitive:

1. Gather broad-phase candidates from swept bounds.
2. Find earliest contact.
3. Move to contact minus skin width.
4. Remove motion into the contact normal.
5. Repeat up to a configurable iteration limit.

The module reports contacts and achieved displacement. An application-provided kinematic controller applies domain-specific acceleration, traversal rules, and animation decisions.

Moving kinematic platforms update before dependent bodies and provide their fixed-tick displacement.

### 14.6 Step, Slope, and Grounding Assistance

The collision module provides an optional reusable helper around kinematic sweep-and-slide motion:

- Configurable maximum step height, minimum step clearance, maximum walkable slope angle, skin width, ground-probe distance, ground-snap distance, and iteration budget.
- Step-up evaluation verifies upward clearance, forward clearance, and a walkable landing before accepting the step.
- Grounding distinguishes walkable ground, steep slope, wall, ceiling, moving platform, and airborne state using stable collider IDs and contact normals.
- Ground snap maintains contact across small descending discontinuities without snapping through one-way or filtered collision.
- Ceiling and head-clearance queries prevent upward motion or step acceptance into occupied space.
- Moving-platform displacement can be applied before body motion and is included in the reported achieved displacement and support identity.
- The result reports requested/achieved displacement, grounded state, support collider, ground normal, accepted step height, slope classification, ceiling contact, and all blocking contacts.
- The host application supplies acceleration, braking, jump, coyote time, input buffering, ledge/climb rules, one-way-platform policy, and animation decisions.

### 14.7 Baseline 3D Query Profile

The baseline 3D spatial capability consists of these allocation-free operations for cameras, picking, tools, and general small 3D uses:

- Ray-plane intersection.
- Ray-AABB intersection.
- Ray-sphere intersection.
- Sphere/AABB overlap.
- Frustum/AABB or frustum/sphere visibility classification.

### 14.8 Debugging

Debug drawing must show:

- Colliders and triggers.
- Broad-phase cells/candidates.
- Sweeps and achieved displacement.
- Contact points/normals.
- Ground/ledge/application probes.
- Conditional-filter decisions, ignored candidates, and one-way blocking normals/classifications.
- Path curves, tangents, follower position, and marker events.

## 15. Minimal Audio

### 15.1 Backend and Boundary

Use miniaudio behind the optional audio module. Use the pinned OGG/Vorbis decoder listed in Section 20.2 for memory-backed and streaming OGG data. Public code references engine clip/source/bus handles rather than backend or decoder objects.

### 15.2 Required Features

- Load/decode short WAV and OGG/Vorbis clips from memory.
- Stream long music and ambience from native files or browser-fetched byte streams.
- One-shot, ordinary looping, gapless looping, and explicit loop-region playback.
- Loop regions use validated sample-frame boundaries when decoded format information is available and time boundaries otherwise; invalid regions fail during asset validation.
- Per-source fade-in, fade-out, and equal-power or linear cross-fade with completion state and cancellation.
- Loop boundaries and fades are evaluated on the audio render clock rather than the frame clock and must not insert silent frames or a discontinuity above the documented source tolerance.
- Streams use bounded decode buffers, report underrun counts, and begin only after a configurable minimum buffered duration is available.
- Play, stop, pause, resume, and seek for streams.
- Master, Music, Effects, Ambient, and UI buses.
- Per-source gain, pitch, loop, priority, and bus.
- Simple stereo pan and distance attenuation for positional sources.
- Listener transform supplied by application/camera.
- Positional audio uses the right-handed world coordinates and meter units defined in Section 6.6. Sources can be marked non-positional for UI and 2D presentation playback.
- Voice cap of 32 in the Portable Baseline profile.
- Voice stealing by priority and quietness; UI/high-priority events are protected.
- Expose browser audio state and unlock Web Audio from an application-provided user gesture.
- Visibility/focus suspension fades or pauses appropriate buses and preserves exactly-once one-shot playback across resume.
- Audio initialization and stream errors produce typed diagnostics and a supported muted-continuation state.

## 16. Particle System

### 16.1 Emitter Resources and Authoring Contract

- An emitter resource is engine-neutral data containing emission mode, rate or burst list, spawn shape, simulation space, lifetime ranges, initial-motion ranges, visual ranges/curves, atlas settings, capacity, overflow policy, seed policy, and quality scaling.
- Emission modes are continuous rate, one or more timed bursts, and explicit application-triggered bursts; modes can be combined.
- Required spawn shapes are point, line segment, box, circle/disc, sphere/shell, and bounded volume, each with local transform and uniform-volume sampling where applicable.
- Initial values support bounded random ranges for lifetime, position offset, speed/direction, acceleration, drag, size, color, opacity, rotation, and angular velocity.
- Size, color, opacity, velocity multiplier, and atlas frame can vary over normalized particle lifetime through validated curves.
- Atlas animation supports fixed frame, sequential playback, randomized start frame, frame rate, once/loop behavior, and rectangular atlas dimensions.
- Emitter resources and application-authored presets are data; the engine owns validation, simulation, capacity, rendering, and diagnostics.

### 16.2 Emission and Simulation

- Emitters support start, stop-emitting, stop-and-clear, pause, resume, restart, seek-to-zero, enabled state, and an explicit burst command.
- Simulation space is world or emitter-local. Local-space particles follow subsequent emitter transforms; world-space particles retain their spawned world position.
- The fixed-capacity CPU simulation stores position, velocity, remaining/total lifetime, size, color, opacity, rotation, angular velocity, atlas state, and stable spawn sequence.
- Updates apply velocity, optional constant acceleration, bounded drag, lifetime curves, atlas animation, and expiration without steady-state allocation.
- A fixed deterministic seed produces repeatable spawn values and stable overflow selection for reproducible playback and diagnostics. A nondeterministic seed is available for presentation effects.
- Emitters can run on fixed simulation time or presentation time. Gameplay must not depend on presentation-time particle state, and neither mode changes authoritative collision.
- Large elapsed-time changes obey the engine catch-up policy and a configurable emitter substep/emission cap to avoid unbounded bursts after suspension.

### 16.3 Rendering, Capacity, and Quality

- Baseline particles render as instanced camera-facing quads with texture atlas sampling, premultiplied alpha, per-particle color/opacity, rotation, and configurable soft depth fade when the active capability supports depth sampling.
- Billboard modes are full camera-facing, Y-axis constrained, and fixed world orientation.
- Emitters select masked, additive, or premultiplied-alpha blend mode and a coarse render layer; transparent particles follow renderer sorting rules.
- Each emitter has a fixed maximum live-particle capacity, and the particle module has a profile-wide capacity. Storage is reserved during emitter creation.
- Overflow policy is DropNewest, DropOldest, or ReduceEmission. The selected policy is deterministic for a fixed seed and stable update sequence.
- Mutable quality settings scale continuous rate, burst count, maximum live capacity, soft-particle use, and optional emitter enablement through named density tiers.
- Reduced-atmosphere mode is a first-class density tier that preserves gameplay/readability emitters while scaling or disabling emitters marked decorative.
- A quality change never invalidates emitter handles; excess particles retire according to the configured quality-transition policy at a safe frame boundary.

### 16.4 Control and Diagnostics

- `ParticleEmitter` is an engine scene component referencing an emitter resource, material instance, local transform, enabled state, time domain, and quality/readability classification.
- The host application owns emitter preset values, placement, start/stop decisions, domain event bindings, and which effects are essential for readability.
- Diagnostics expose live/reserved particles, spawned/dropped/expired counts, active/paused emitter counts, simulation time, submission count, and per-emitter overflow reason.
- Debug drawing can show emitter bounds, spawn shape, local axes, and conservative live-particle bounds.
- The particle laboratory provides controls and inspection for every emission mode, spawn shape, simulation space, atlas mode, overflow policy, time domain, and quality tier.

## 17. UI and Debug Services

### 17.1 Minimal UI Rendering

The engine provides lightweight UI rendering primitives:

- Screen-space textured quads.
- Nine-slice panels.
- Baked font-atlas text.
- UTF-8 decoding, configurable Unicode codepoint ranges, replacement-glyph handling, kerning, line breaks, tabs, and left-to-right layout.
- Clipping/scissor rectangles.
- Layer/order and premultiplied-alpha blending.

The engine also provides a fixed-capacity immediate diagnostic UI with:

- Panels, labels, separators, buttons, checkboxes, sliders, and collapsible sections.
- Mouse and keyboard focus/navigation.
- Stable widget IDs, clipping, layout rows/columns, and DPI-aware sizing.
- Allocation-free frame construction after initialization.

Applications own their menu flow, prompts, layout policy, localization, and accessibility behavior.

### 17.2 Standalone Diagnostic UI

The engine smoke, animation laboratory, path/collision laboratory, and particle laboratory must run independently of host-application code and display a toggleable diagnostic UI containing:

- Engine version, build profile, platform, OpenGL/WebGL version, renderer, immutable capability report, and active quality preset/settings.
- Frame time, fixed-update time, draw calls, triangles, state changes, allocations, and CPU/GPU memory estimates.
- Loaded/queued/failed asset counts and selected-resource details.
- Scene graph hierarchy, selected entity transform, visibility, bounds, and attached components.
- Shader/material controls, primary/offscreen render views, camera/targets, lighting, animation clip/time/root request-result, update-group state, model-instance mapping, path follower state, collision contacts/filter decisions, particle count, and audio bus/voice state where applicable.
- Pause/resume or single-step a selected update group, reload sample assets, toggle debug drawing, select quality preset, mute audio, and reset sample controls.
- A visible subsystem health/error summary with stable diagnostic codes.

### 17.3 Debug Services

- Structured logging with severity/category.
- Assertions and stable error codes.
- Debug labels for GL objects when supported.
- Frame-time, fixed-update/update-group, render-view/build, draw-call, triangle, state-change, texture/target, buffer, model-instance, animation/root-motion, tween, collision/filter, path, particle/emitter, audio-voice/underrun, asset/load-session, quality-transition, and allocation counters.
- On-screen overlay and machine-readable capture.
- Resource-leak report on shutdown in debug builds.

## 18. Performance and Resource Requirements

### 18.1 Hardware Capabilities and Runtime Quality

A `CapabilityReport` is the immutable effective set of hardware, backend, structural-limit, and optional-module capabilities detected during engine initialization. It includes API/version limits, texture limits/formats, uniform capacity, program and joint limits, local-light caps, compressed formats, depth-sampling support, audio-device state, and enabled modules. Capability detection can clamp structural requests but cannot be changed by a runtime settings screen.

`QualitySettings` is the mutable presentation configuration. It includes shadow and height-map quality, render scale, particle density/capacity, soft-particle use, post-process toggles, effect-density tier, anisotropy, and audio voice target. Portable Baseline establishes the portability floor. Low, Standard, and High are named quality presets; they may change presentation and capacity settings but never structural limits such as program budget, joint count, influence count, or local-light cap.

| Preset/profile | Purpose | Settings or overrides |
| --- | --- | --- |
| Portable Baseline | Minimum capability profile shared by OpenGL 3.3 and WebGL2 | 48 linked programs, 128 joints, four influences, four local lights per object, 1,024×1,024 directional shadow map, Low height mapping, 2,000 particles, 32 audio voices, 1.0 render scale |
| Low | Reduced GPU, memory, and bandwidth load | Overrides: 0.75 render scale, shadows Off, height mapping Off, 1,000 particles, 24 audio voices |
| Standard | Default presentation profile | Inherits Portable Baseline; equivalent to Portable Baseline on portable hardware |
| High | Enhanced visual quality on measured hardware | Overrides: 2,048×2,048 directional shadow map, Standard height mapping, 4,000 particles |

- Engine initialization requests the Portable Baseline capability profile and an initial quality preset.
- Capability detection produces the immutable `CapabilityReport`; applying the preset produces effective mutable `QualitySettings` clamped to that report.
- Low, Standard, High, custom render scale values of 1.0, 0.875, or 0.75, and reduced-atmosphere/effect-density mode can be selected at runtime.
- A quality request is validated immediately and applied at a safe frame boundary. Render targets, shadow resources, material variants, particle limits, and voice limits are recreated or transitioned without exposing partial state.
- The quality service reports Requested, Applying, Active, or Failed state; a failed change retains the previous active settings and returns an actionable reason.
- The active settings, pending request, detected hardware limits, clamped values, and reasons are available to diagnostics and the standalone UI.
- Asset validation can evaluate declared content against a selected profile.
- The reference workload in Section 18.2 runs under the Standard preset.

### 18.2 Reference Workload and Performance Limits

Reference profile:

- Apple M1 with 8 GB RAM or better.
- 1280×720 internal resolution.
- Release build after warm-up.
- One camera, 100k visible triangles, 200 draw submissions before batching, one 80-joint skinned character, normal-mapped materials, and 2,000 particles.

Targets:

| Metric | Target |
| --- | ---: |
| Median frame time | ≤16.6 ms |
| 95th percentile | ≤20 ms |
| 99th percentile | ≤22 ms |
| Draw calls after batching | ≤200 target, <300 hard limit |
| Steady-state hot-path allocations | 0 per frame |
| Renderer/scene CPU submission | ≤3 ms reference scene |
| Animation sampling/palette for one 80-joint character | ≤0.5 ms CPU |
| Engine-only native memory before assets | ≤64 MiB target |
| Compressed browser engine/Wasm contribution | ≤6 MiB target; ≤4 MiB stretch target for the core profile before host-application code and assets |

### 18.3 Runtime Rules

- Object pools for particles, debug primitives, transient commands, and event nodes where needed.
- Contiguous arrays in renderer, animation, collision broad phase, and hot component storage.
- Stable handles instead of owning pointers in queues.
- Frustum/application culling before render sorting.
- Instancing for repeated meshes/materials.
- Runtime asset reads use asynchronous completion.
- Shader compilation and required pipeline creation during loading.
- Spread large GPU uploads across frames with an application-defined budget.
- Track CPU and GPU resource high-water marks.

### 18.4 Browser Budgets

- WebAssembly memory initial size and maximum are explicitly configured.
- MVP maximum: 512 MiB; engine/sample typical use must be substantially below it.
- The baseline WebAssembly runtime is single-threaded.
- Device-pixel ratio is application-capped.
- Dynamic render scales 1.0, 0.875, and 0.75 are supported by resize-safe targets.
- The required path uses WebGL2 core capabilities; detected extensions enable named quality enhancements.

## 19. Public API Principles

- Prefer small concrete types; use interfaces at multiple-implementation and adapter boundaries.
- Use interfaces for platform and device boundaries.
- Public APIs return `Result<T>`/status for recoverable failures.
- Engine public headers expose engine-owned value types, handles, and interfaces.
- Constructors create valid CPU state; explicit creation functions perform fallible device/resource work.
- Hot calls accept spans, handles, and value structs and remain allocation-free.
- Configuration is explicit and serializable where practical.
- Per-frame work is explicit in update, submission, and render phases.
- Document thread/context requirements on every resource operation.

Required stable boundaries:

| Boundary | Responsibility |
| --- | --- |
| Platform | Window/canvas, lifecycle events, context, and timing |
| Render device | Portable rendering resources and submission |
| Render view | Primary/offscreen camera descriptions, targets, dependency validation, ordering, and sampling |
| Input source | Action-oriented input snapshots |
| File system | Logical-URI asynchronous byte access |
| User storage | Asynchronous application-owned persistent byte blobs and quota/status reporting |
| Audio device | Audio commands, streams, voices, and device state |
| Asset loader | Type-specific decode, validation, conversion, and upload preparation |
| Asset load session | Grouped requests, cancellation, aggregate progress, retry, and residency reporting |
| Model instance | Atomic model/scene-resource instantiation, shared resources, node/entity mapping, and destruction |
| Shader/material extension | Portable shader packages, parameter metadata, material instances, and validated updates |
| Animation playback | Stable clip resolution, application metadata descriptors, controls, markers, and acknowledged root motion |
| Update group | Active/visible separation, pause/resume/single-step, time preservation, and component assignment |
| Collision filter | Layer/mask, ignored IDs, immutable candidate metadata, one-way policy, and response classification |
| Particle system | Emitter resources, scene components, control, simulation, rendering, and statistics |
| Quality service | Immutable capabilities plus safe mutable presentation settings |
| Curve/tween service | Validated curves and fixed-time or presentation-time playback |

### 19.1 Versioning and Compatibility

- Releases use semantic versioning.
- Public source compatibility is preserved within a major version; intentional source-breaking changes increment the major version.
- Binary compatibility is defined for artifacts built with the recorded toolchain, build profile, dependency set, and exact engine version; consumers rebuild when any of those inputs change.
- Handle representation and storage layout remain private implementation details.
- Asset manifests, shader interfaces, and serialized engine-owned formats carry independent schema versions with explicit compatibility checks.

## 20. Packaging, Dependencies, and Build Requirements

### 20.1 Packaged Products

| Product | Required contents |
| --- | --- |
| Engine library | Public headers and private implementation for core, platform, renderer, assets, scene, animation, path, collision, particle, audio, and UI/debug modules |
| Standalone samples | Engine smoke, animation laboratory, path/collision laboratory, and particle laboratory |
| Asset tools | Validator, packer, manifest generator, and shader preprocessor/validator |

### 20.2 Baseline Dependencies

| Dependency | Purpose | Public exposure |
| --- | --- | --- |
| GLFW 3 | Window/context/input/timing and compatible browser window abstraction | None |
| GLAD | Native GL loading | None |
| GLM | Math implementation | Prefer engine aliases/value boundary |
| cgltf | glTF/GLB parsing | None |
| stb_image at a pinned commit | Single-header development/fallback image decode | None |
| stb_truetype at a pinned commit | Single-header offline font-atlas generation | Tool only |
| miniaudio | Native and Emscripten audio backend | None |
| stb_vorbis at a pinned commit | OGG/Vorbis memory and stream decoding used by the audio module | None |
| KTX-Software/libktx | Optional KTX2/Basis runtime transcode | None |
| Emscripten SDK | WebAssembly/WebGL2 build | Browser only |

The engine owns parsing of its asset manifest. Host applications and their tools own domain-level data schemas.

Dependencies are pinned to reviewed revisions. A new runtime dependency requires a decision record covering size, license, portability, maintenance, and measured need.

### 20.3 Build Products and Profiles

The CMake project must provide:

| Build product | Purpose |
| --- | --- |
| Engine library | Reusable engine package |
| Native engine smoke | Native standalone diagnostics and subsystem inspection |
| Browser engine smoke | Browser standalone diagnostics and subsystem inspection |
| Animation laboratory | Animation import, playback, blending, skinning, and diagnostic controls |
| Path/collision laboratory | Path following, collision behavior, and diagnostic controls |
| Particle laboratory | Emitter, simulation, rendering, overflow, quality, and diagnostic controls |
| Asset validation | Runtime-asset compatibility and budget checks |

Supported build profiles are desktop debug, desktop release, browser debug, and browser release.

### 20.4 Build Rules

- Out-of-source builds only.
- Project warning policy is strict; third-party warnings remain isolated.
- Native debug uses assertions and resource tracking.
- Engine runtime uses `Result<T>`, explicit type tags, and explicit interface dispatch for errors and runtime type selection.
- Release optimization and LTO are enabled on supported native and browser targets.
- Public release builds use a configured source-map policy: controlled diagnostics upload or package exclusion.
- Third-party licenses are collected in release notices.

The browser release profile must enable release optimization and link-time optimization, require WebGL2, target the browser environment, allow controlled memory growth, start with 128 MiB of WebAssembly memory, and enforce a 512 MiB maximum. These requirements are encoded in versioned CMake profiles.

## 21. TODO — Open Design Decisions

- [ ] Decide whether to add extended 3D kinematic collision, including primitive/static-mesh sweeps, sweep-and-slide movement, dependency choice, and measured native/browser performance.
- [ ] Design non-shader asset hot reload for textures, materials, GLB assets, and audio, including dependency invalidation, safe replacement, rollback, and memory behavior.
- [ ] Evaluate complex text shaping, bidirectional layout, font fallback, and dynamic glyph atlases against localization needs and dependency/payload costs.

## 22. Sources

- OpenGL registry and specifications: https://registry.khronos.org/opengl/
- WebGL 2.0 specification: https://registry.khronos.org/webgl/specs/latest/2.0/
- glTF 2.0 specification: https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html
- Emscripten OpenGL support: https://emscripten.org/docs/porting/multimedia_and_graphics/OpenGL-support.html
- Emscripten compiler settings: https://emscripten.org/docs/tools_reference/settings_reference.html
- Emscripten file packaging: https://emscripten.org/docs/porting/files/packaging_files.html
- GLFW documentation: https://www.glfw.org/docs/latest/
- cgltf project: https://github.com/jkuhlmann/cgltf
- Khronos KTX: https://www.khronos.org/ktx/
- KTX-Software/libktx: https://github.com/KhronosGroup/KTX-Software
- miniaudio documentation: https://miniaud.io/docs/manual/index.html
- stb_vorbis source and documentation: https://github.com/nothings/stb/blob/master/stb_vorbis.c
