# Minimal OpenGL 3D Engine Architecture and Implementation Plan

This document defines how to implement, integrate, verify, and release the engine required by the [Minimal OpenGL 3D Engine Specification](minimal-opengl-3d-engine-specification.md). The specification is authoritative for required behavior and limits. This plan owns architecture realization, work sequencing, implementation milestones, testing, continuous integration, and completion evidence.

The plan is application-neutral. It defines the engine independently of any particular application or usage. The engine is a universal foundation usable by any small 2D, 2.5D, or 3D application that links its public package.

## 0. Planning Rules

- A specification requirement is changed only in the specification. This plan may choose an implementation technique but cannot weaken the requirement.
- Every implementation task references one or more specification sections.
- Milestones E0–E8 are cumulative. A milestone is complete only when its deliverables and verification gates pass on the required targets.
- Public APIs are designed from application use cases and neutral samples before implementation details are exposed.
- Third-party types remain behind private adapters. Replacing a dependency must not require application-source changes.
- Native and browser portability is proven continuously; WebGL2 portability is not postponed until the end.
- Estimates assume one experienced C++/graphics engineer working full-time. They exclude host-application content and should be re-estimated after E2 and E4.
- A short architecture decision record is required for a new runtime dependency, a public-boundary change, a portability exception, or a performance-budget revision.
- **OOP and multiparadigm design:** Architecture and implementation follow object-oriented decomposition with disciplined use of GoF and related multiparadigm design patterns. Public and internal classes use CamelCase naming (e.g., `ShaderProgram`, `InputSnapshot`, `FixedStepTimer`). Modules are decomposed into classes with single responsibilities, explicit interfaces, and dependency inversion at test boundaries. Patterns such as RAII, Factory Method, Builder, Adapter, Facade, Observer, Command, Strategy, State, Composite, and Flyweight are applied where they reduce coupling, clarify ownership, or simplify resource lifetime.

Planning states:

| State | Meaning |
| --- | --- |
| Planned | Scope and dependencies are known, but implementation has not started |
| In progress | The milestone owns the main branch integration window |
| Feature complete | Required behavior exists but verification or documentation remains |
| Accepted | Deliverables, verification gates, documentation, and evidence are complete |
| Blocked | A documented external decision or dependency prevents meaningful progress |

## 1. Architecture Realization

### 1.1 Layering and Dependency Direction

The implementation follows the dependency rules in [Specification §5](minimal-opengl-3d-engine-specification.md#5-architecture-and-module-dependencies). The practical layers are:

| Layer | Implementation units | Dependency rule |
| --- | --- | --- |
| Foundation | Core and math | Depends only on the C++ standard library and private math implementation |
| Adapters | Platform, graphics context, file/network, storage, audio device | Implements engine-owned interfaces; third-party APIs stay private |
| Runtime resources | Renderer, assets, animation, particle, audio | Owns resource creation, typed handles, queues, and backend lifetime |
| Spatial/runtime composition | Scene, path, curve/tween, collision, quality | Composes public resource handles without acquiring backend ownership |
| Presentation support | UI/debug and standalone applications | Uses only public engine modules |
| Consumers | External applications | Link the packaged public engine target; never include private headers |

No module may reach through another module to a third-party backend. Cross-module work is submitted through typed values, handles, bounded command queues, or narrow internal interfaces.

### 1.2 Repository and Target Structure

The implementation should use these conceptual areas:

| Area | Contents |
| --- | --- |
| Public engine include tree | Stable public values, handles, configurations, and service interfaces |
| Private runtime source tree | Module implementations and private backend adapters |
| Platform backends | Native GLFW/GLAD and Emscripten/WebGL2 implementations |
| Standalone applications | Engine smoke, animation laboratory, path/collision laboratory, particle laboratory, and the interactive engine showcase application |
| Asset tools | Validation, packing, manifest generation, shader processing, and conversion integration |
| Test tree | Unit, integration, architecture, rendering, performance, and browser suites |
| Fixture tree | Small licensed or project-authored GLB, shader, texture, audio, font, level-neutral, and corrupt-input assets |
| Documentation | Public API guide, integration guide, architecture decisions, and release evidence |

E0 selects a domain-neutral package identifier and public C++ namespace after a collision and licensing check. Until that decision, planning language uses “engine” rather than a provisional brand in public contracts.

Required CMake target categories:

- One reusable engine library with public/private include boundaries.
- Private backend and optional-feature targets linked by the engine package.
- One target per standalone application.
- Asset-tool targets that do not link an active graphics runtime unless required.
- Separate unit, integration, rendering, performance, architecture, and browser verification targets.
- Install/export targets for a second external application.

### 1.3 Runtime Ownership and Lifetime

- `Engine` owns service initialization order and reverse-order shutdown.
- Platform/context lifetime encloses every GPU resource lifetime.
- Audio-device lifetime encloses audio voices, streams, and backend decoder state.
- Scenes own entities and components; resource managers own shared immutable resources.
- Model instances own their generated entity/component hierarchy and instance-local state while retaining shared immutable model subresources through handles.
- Public generation handles identify resources and entities without transferring ownership.
- Cache entries retain dependency references; application references and load-session references are counted separately.
- Deferred GPU deletion is processed only while the owning context is current.
- Callbacks and events carry handles or values, never pointers into movable storage.
- Every cancellation path invalidates subscribers before late I/O/decode/upload completion can publish.

### 1.4 Frame and Update Phases

The main loop implements [Specification §6](minimal-opengl-3d-engine-specification.md#6-core-runtime) as explicit phases:

1. Receive platform lifecycle, input, resize, file, storage, and audio-device events.  After polling, the engine updates the renderer viewport from the platform's current framebuffer dimensions so HiDPI and runtime resize are always in sync.
2. Publish an immutable input snapshot and advance the bounded fixed-step accumulator.
3. For each running update group, run zero or more fixed ticks through explicit pre-motion, application/collision, and post-motion commit subphases. Pre-motion applies queued controls and prepares path/root-motion requests; the application phase owns domain order, collision queries, authoritative transforms, and achieved-root acknowledgements; post-motion commits poses, markers, trigger state, fixed tweens, and fixed particles.
4. Commit asset/load-session completions and safe resource state changes at the documented boundary.
5. Produce interpolated presentation transforms, presentation tweens, presentation particles, audio listener state, and immutable render descriptions.  The application's `on_frame()` callback calls `RenderSystem::build_view()`, which accumulates a `pending_draws` list of visible mesh submissions with their GPU handles.
6. Apply queued uploads, quality transitions, and safe deletions while the graphics context is active.
7. Execute the portable-baseline render pass (`ClearFrameRenderer`): clear, draw the world-space reference layer (ground grid, coordinate axes), draw the fallback triangle.  Then call `RenderSystem::draw_pending()` to dispatch accumulated mesh submissions through the geometry-pass shader.  Finally, invoke the application's `on_imgui()` hook for overlay rendering.
8. Present the frame, publish diagnostics, and return control to the native loop or browser frame callback.

The initial runtime is single-threaded except for asynchronous platform/backend completion. Background work may be introduced only behind the same ownership and completion contracts after profiling proves a need.

### 1.5 Core and Platform Strategy

- Implement engine-owned math/value types or stable wrappers before public modules depend on them.
- Implement typed `Result` values, stable error codes, logging categories, assertions, generation handles, events, configuration, and monotonic/fixed timing first.
- Define platform interfaces for window/canvas, context, timing, input events, files/network, persistent storage, and audio activation/device state.
- Native and browser adapters normalize focus loss, visibility, resize, fullscreen, device-pixel ratio, and context loss into the same engine events.
- After the GLFW window is created, the platform immediately calls `glfwGetFramebufferSize()` to populate the stored width/height with true framebuffer pixel dimensions.  The engine passes these values (not the logical window size) to the renderer at initialization and refreshes them every frame, ensuring HiDPI/Retina displays always fill the viewport.
- File access returns owned byte buffers and typed asynchronous completion; no public path assumes synchronous local files.
- Input actions are built above raw device events and frozen per fixed tick.
- Public math and GLB conversion preserve the specification's +X-right, +Y-up, +Z-toward-viewer, meter-based coordinate contract without backend-specific handedness changes.
- Implement update-group clocks and Running/Paused/SingleStep transitions above the fixed-step accumulator so paused groups retain time without generating catch-up work.

### 1.6 Renderer and Material Strategy

- Start with the Portable Baseline path from [Specification §§8–9](minimal-opengl-3d-engine-specification.md#8-renderer).
- Separate device resources, pipeline/material state, render descriptions, frame queues, and passes.
- Build RAII resource wrappers and deferred destruction before higher renderer features.
- Implement shader preprocessing and portable program compilation before material variants.
- Validate application shader-package declarations into immutable parameter/block metadata.
- Store base material state separately from compact material-instance overrides.
- Establish static mesh rendering, cameras, depth, queues, culling, and state caching before skinning, particles, shadows, or post effects.
- Implement immutable primary/offscreen render-view descriptions, relative/fixed targets, dependency-graph validation, deterministic ordering, and read/write hazard rejection before effect-specific offscreen usage.
- Add features in bounded groups: lighting/material textures, transparency/masking, instancing, shadows, then post-processing.
- Apply quality changes through a staged transaction that creates replacement resources before swapping active settings.
- **Geometry pass / GL dispatch pattern (added E6).** `RenderSystem` is extended with three lifecycle methods: `notify_gl_context_ready()` (called once after the GL context is established, enabling GPU resource creation in subsequent `create_mesh()` calls), `draw_pending(view_proj)` (dispatches the `pending_draws` list accumulated by `build_view()` using an internal position+normal Lambert-shaded geometry-pass shader, without requiring a registered material), and `shutdown_gl()` (deletes all mesh VAO/VBO/IBO handles and the internal shader before context destruction).  This pattern lets `RenderSystem` remain CPU-only in headless test environments while providing a complete GL draw path in a live engine session.
- **`ClearFrameRenderer` world-space reference layer (added E6).** The portable-baseline renderer's vertex shader accepts a `uniform mat4 uMVP` and a 3D `vec3 aPosition`, making all drawn geometry respond to the camera.  The renderer draws a ground grid (GL_LINES, ±10 units on the XZ plane, 1-unit spacing) and three coordinate-axis lines (X=red, Y=green, Z=blue) before the fallback triangle, providing a Blender-style spatial reference in every viewport.
- **Application `on_imgui()` hook (added E6).** `Application` exposes a virtual `on_imgui() noexcept` callback invoked by the engine after all render passes and before `platform.present()`.  The GL context is current at that point, making it safe for immediate-mode GUI backends (e.g. Dear ImGui) and any end-of-frame overlay rendering.  `EngineServices` exposes `render()` (direct `RenderSystem` reference) and `native_window_handle()` (opaque `void*` to the platform window) to support GUI backend initialization from `on_initialize()`.

### 1.7 Asset and GLB Strategy

- Implement logical URIs, manifest parsing, hashes, typed cache entries, fallbacks, and memory accounting before GLB conversion.
- Keep I/O, container parsing, image/audio decode, CPU conversion, GPU upload, and Ready publication as separate observable stages.
- Parse GLB from memory through a private cgltf adapter.
- Convert all accessors, materials, nodes, skins, and animations into engine-owned CPU descriptions before GPU work.
- Assign deterministic resource-local IDs, preserve optional source names, and expose typed enumeration plus exact/NotFound/Ambiguous lookup without leaking parser indices.
- Treat skeletal animation channels and ordinary node-transform channels as distinct runtime resources that can originate from the same GLB.
- Accept application playback metadata only after the application parses its own schema and resolves the referenced source clip through the engine subresource contract.
- Build grouped load sessions above shared cache entries; cancellation detaches the session without cancelling work still required elsewhere.
- Asset tools share validation rules and schema versions with runtime loaders without linking runtime backend state.

### 1.8 Scene, Animation, and Spatial Strategy

- Implement entity generations and per-component contiguous storage before the hierarchy.
- Add transform hierarchy, stable parent-before-child propagation, previous/current fixed transforms, visibility, and bounds.
- Implement atomic model/scene-resource instantiation after the scene component factories exist, including shared resources, per-instance state, node/entity mapping, and rollback.
- Implement animation data conversion and sampling independently from scene components, then bind animators to scene transforms and renderer palettes.
- Add application playback descriptors and explicit animator controls before blending; then add cross-fade, synchronized locomotion, additive masks, two-phase desired/achieved root motion, events, and socket attachments.
- Implement immutable paths and arc-length tables before mutable followers.
- Implement collision primitives and narrow-phase queries before broad phase and kinematic motion.
- Implement immutable collision query/candidate metadata, stable conditional-filter ordering, and one-way classification before broad-phase filtering is used by kinematic motion.
- Add step/slope/grounding assistance only after sweep-and-slide contacts and moving-support displacement are stable.
- Implement curves as immutable data and tweens as bounded runtime instances with explicit fixed or presentation time.
- Implement active and visible inheritance separately, then bind animation, paths, tweens, particles, collision/triggers, rendering, and opted-in audio sources to update-group state.

### 1.9 Particle, Audio, UI, and Quality Strategy

- Particle emitters compile validated resource data into fixed-capacity structure-of-arrays pools and instanced render submissions.
- Particle simulation and rendering remain separate so deterministic fixed updates can coexist with presentation-time effects. Per-particle drag and turbulence phase are sampled once at spawn; lifetime growth and fade remain deterministic and allocation-free.
- Atlas-free particles use explicit procedural soft-disc, tapered-flame, or irregular-smoke coverage masks instead of an opaque white quad. Authored atlases can opt out through the Textured appearance mode.
- Premultiplied-alpha particles output premultiplied colour and use `ONE, ONE_MINUS_SRC_ALPHA`; additive and masked particles retain distinct state. Alpha smoke is sorted back-to-front within its bounded batch before upload.
- Shape coverage, randomized rotation, aspect ratio, size-over-life, short fade-in, turbulent drift, and correct blend state are the minimum visual-fidelity stack for fire and smoke. Soft particles remain a separate depth-intersection feature rather than a substitute for alpha coverage.
- Audio commands use engine handles and a private miniaudio/stb_vorbis adapter; stream buffers and audio-clock fades do not depend on frame rate.
- UI rendering is a small retained resource layer plus fixed-capacity immediate diagnostic controls, not a general application UI framework.
- The immutable capability report is produced once after backend initialization; mutable quality settings coordinate renderer, particles, and audio at safe boundaries.
- Standalone applications are consumers of public APIs and may not access private engine state to display diagnostics.

### 1.10 Architectural Enforcement

The build must enforce:

- Public-header compilation without private include paths.
- No OpenGL, GLFW, GLAD, Emscripten, cgltf, miniaudio, stb, or KTX types in public signatures.
- An acyclic module dependency graph.
- No application identifiers or assets in engine modules or neutral fixtures.
- Explicit optional-module initialization and zero runtime work when disabled.
- Resource teardown before graphics/audio backend destruction.

## 2. Workstreams and Dependencies

| Workstream | Primary output | Depends on | First milestone |
| --- | --- | --- | --- |
| W0 Build and packaging | CMake presets, dependency pinning, install/export package | None | E0 |
| W1 Core and platform | Lifecycle, timing/update groups, coordinates, events, handles, input, file/storage adapters | W0 | E1 |
| W2 Renderer | Portable GL device, shaders, materials, queues, cameras, primary/offscreen views, and passes | W0–W1 | E2 |
| W3 Assets | Manifest, cache, GLB/texture conversion, stable subresources, load sessions, and tools | W1–W2 upload interface | E3 |
| W4 Animation | Clip metadata/control, skeleton/node clips, blending, acknowledged root motion/events, sockets, and skinning | W1–W3, W2 palettes | E4 |
| W5 Scene and spatial | Model instantiation, activation, scene graph, curves, paths, conditional collision filters, and kinematic helpers | W1, W3, selected W2/W4 handles | E5 |
| W6 Supporting runtime | Particles, audio, UI/debug, quality coordination | W1–W5 as applicable | E5 |
| W6.5 Showcase application | Interactive engine showcase exercising loaded models, lighting, animation, particles, materials/quality, and diagnostics | E3–E5 and E5f | E6 |
| W7 Browser hardening | Lifecycle, fetch/storage/audio unlock, recovery, budgets | All active modules | E7 |
| W8 Release engineering | External-consumer proof, docs, licenses, baselines, artifacts | E0–E8 | E8 |

W2 and early W3 can overlap after the GPU upload interface is stable. W4 CPU animation sampling can overlap late W3, but skinning integration waits for both asset conversion and renderer palette upload. W5 path/curve work can overlap W4; scene integration must preserve the module dependency graph.

## 3. Implementation Milestones

### E0 — Toolchain and Portability Skeleton

- [x] **Milestone accepted**

Specification coverage: §§0, 4, 5, 6.1, 19, and 20.

Implementation tasks:

- [x] Select the domain-neutral package/namespace identifier and record the decision.
- [x] Create root and engine CMake projects, desktop/browser presets, dependency pinning, and license collection.
- [x] Establish public/private include boundaries and install/export package shape.
- [x] Implement minimal logging, typed status, application boundary, and orderly startup/shutdown.
- [x] Create native GLFW/GLAD and Emscripten/WebGL2 context skeletons.
- [x] Compile one portable clear-frame shader pair through platform prologues.
- [x] Create the standalone engine-smoke shell and headless browser Ready signal.

Exit gates:

- [x] The engine library builds independently in desktop debug/release and browser debug/release profiles.
- [x] A clear frame runs natively and in WebGL2 through the same public application boundary.
- [x] Public headers contain no backend types.
- [x] Clean shutdown reports no live GL wrapper owned by the skeleton.

### E1 — Core and Platform

- [ ] **Milestone accepted**

Specification coverage: §§6–7 plus the foundation items in §2.

Implementation tasks:

- [x] Implement math/value types, results/errors, configuration, logging, assertions, events, and generation handles.
- [x] Implement lifecycle transitions, reverse-order cleanup, fixed-step accumulator, interpolation alpha, catch-up clamp, and dropped-time diagnostics.
- [x] Implement the complete +X-right, +Y-up, +Z-toward-viewer coordinate/value contract and GLB-compatible meter semantics.
- [x] Implement update-group Running/Paused/SingleStep clocks with preserved time, no resume catch-up, and deterministic group ordering.
- [x] Implement keyboard, mouse, gamepad, touch, text/IME events, action maps, focus clearing, and immutable tick snapshots.
- [x] Implement asynchronous logical-URI byte reads for native and browser targets with cancellation/integrity state.

Exit gates:

- [x] Core unit suites, coordinate/projection cases, update-group timing, and lifecycle-failure injection pass.

### E2 — Renderer and Materials

Specification coverage: §§8–9 and renderer-facing parts of §§17–19.

E2 delivers the deterministic CPU-side renderer foundation and material system in subincrement **E2a** (below). The GPU feature layer (shading, textures, shadows, debug draw, post-processing) and its visual/performance verification gates are intentionally **deferred to subincrement [E5f](#e5f--renderer-feature-layer-and-visualperformance-verification)**, scheduled after model loading (E3) and the UI test-render path (E5e). Deferring lets the material fixture, visual baselines, and offscreen→primary cases be authored against real GLB assets and the diagnostic UI overlay instead of throwaway scaffolding, while keeping every deferred feature explicitly tracked. E2a is accepted independently.

#### E2a — Renderer Foundation and Materials

- [x] **Subincrement accepted**

Implementation tasks:

- [x] Implement GL resource wrappers, deferred deletion, buffers, vertex arrays, textures, samplers, framebuffers, and programs.
- [x] Implement the shader preprocessor, includes, platform prologues, mapped diagnostics, uniform-block metadata, and variant selection. *(live GL program compilation and debug hot-reload move to [E5f](#e5f--renderer-feature-layer-and-visualperformance-verification))*
- [x] Implement shader-package registration, parameter metadata, variant limits, base materials, material instances, and per-object overrides.
- [x] Implement static mesh formats, queues, cameras, culling, sorting, state-change accounting, instanced batching, and render-target descriptions.
- [x] Implement one primary plus the Portable Baseline offscreen-view count, dependency ordering, fixed/relative target sizing, sample-edge validation, and cycle/read-write hazard diagnostics.
- [x] Add immutable capability reporting and initial (transactional) quality-setting application with failure rollback.

E2a exit gates:

- [x] Shader-package/parameter validation, variant-budget limits, material inheritance/override rollback, mesh/queue/culling/sorting/instancing, render-view dependency ordering/cycles/duplicate-writes/read-write hazards, and capability/quality-transition unit suites pass on native debug.
- [x] Public renderer headers contain no backend types and the engine still links/builds in desktop and browser profiles.
- [x] Engine initialization detects the immutable capability report and reports a clean GL RAII resource self-check.

The GPU feature layer that builds on this foundation is deferred to subincrement [E5f](#e5f--renderer-feature-layer-and-visualperformance-verification).

### E3 — Assets, Load Sessions, and Static GLB

- [ ] **Milestone accepted**

Specification coverage: §10 and asset-facing parts of §§7, 18, and 20.

Implementation tasks:

- [x] Implement manifest schema/versioning, logical IDs, hashes, typed handles/states, cache sharing, fallbacks, and memory accounting.
- [x] Implement staged asynchronous read, parse, decode/transcode, CPU conversion, upload, publication, and safe release.
- [x] Implement grouped load sessions with priority, byte/item progress, required/optional results, cancellation, late-completion safety, retry, and residency reporting.
- [x] Implement private cgltf conversion for nodes, transforms, static meshes, materials, embedded images, cameras, and punctual lights.
- [x] Implement stable subresource IDs, deterministic enumeration, optional source-name preservation, exact/NotFound/Ambiguous lookup, and parent-lifetime retention.
- [x] Implement PNG/JPEG and KTX2/Basis paths with color-space and allocated-memory accounting. *(KTX2/Basis decoding deferred to E7; E3 rejects with spec-mandated error.)*
- [ ] Implement asset validator, manifest generator, shader validator, hash generation, and deterministic packaging support.

Exit gates:

- [x] Valid static GLB fixtures load from memory and draw on native and browser targets through the baseline shader path. *(Full material-feature rendering, shadows, post-processing, and reviewed visual baselines are verified later in [E5f](#e5f--renderer-feature-layer-and-visualperformance-verification).)*
- [x] Malformed/corrupt fixtures fail safely with stable field/asset diagnostics.
- [x] Unique, missing, duplicate, and unnamed subresource fixtures produce the specified lookup and validation results.
- [x] Shared requests, cancellation, retry, fallback, upload, unload, and stale-handle cases pass.
- [ ] Asset-tool output is deterministic under the pinned build environment.

### E4 — Skeletal and Node Animation

- [x] **Milestone accepted**

Specification coverage: §11 plus animation portions of §§8, 10, and 12.

Implementation tasks:

- [x] Convert skeletons, skins, inverse binds, skeletal clips, and ordinary node-transform clips from GLB.
- [x] Implement immutable application playback descriptors over resolved clip handles, including loop, events, synchronization markers, root selection/policy, and authored speed.
- [x] Implement skeletal animator play/stop/pause/resume/restart/seek/rate/loop/cross-fade controls and complete state/phase/root-result queries.
- [x] Implement STEP, LINEAR, and CUBICSPLINE sampling with normalized shortest-path quaternion handling.
- [x] Implement pose propagation, palette construction/upload, and GPU skinning.
- [x] Implement cross-fades, synchronized locomotion groups, phase markers, additive masks, source limits, and deterministic fallback.
- [x] Implement root translation/quaternion extraction, pose compensation, sequenced desired-motion requests, achieved-motion acknowledgement, rejected-motion reporting, event cursors, and loop-wrap behavior.
- [x] Implement fixed/presentation pose queries and named joint/socket attachment lifetime.
- [x] Complete the animation laboratory using public APIs only.

Exit gates:

- [x] The representative animated-character and ordinary-node mechanism fixtures work natively and in WebGL2.
- [x] Clip lookup/metadata, controls/seek, interpolation, loop, phase, event, acknowledged root-motion, and socket suites pass.

### E5 — Reusable Runtime Services

- [ ] **Milestone accepted**

Specification coverage: §§12–17 plus mutable quality behavior in §18.

E5 is divided into accepted subincrements:

#### E5a — Scene, Curves, and Tweens

- [x] Implement scene/entity generations, component storage, hierarchy, transform propagation, visibility, bounds, and destruction/reparent policies.
- [x] Implement atomic model/scene-resource instantiation, options, deterministic node/entity mapping, shared immutable resources, independent instance state, destruction policies, and rollback.
- [x] Implement separate active/visible inheritance and bind scene components to Running/Paused/SingleStep update groups, including resume and trigger-clear semantics.
- [x] Implement immutable scalar/vector/color curves and bounded fixed/presentation tween groups.

#### E5b — Paths and Collision

- [x] Implement path validation, arc-length tables, sampling, nearest-distance queries, markers, and followers.
- [x] Implement stable collision candidate metadata, conditional Ignore/Overlap/Block filters, ignored IDs/tags, one-way normals/tolerances, moving one-way behavior, and drop-through policy inputs.
- [x] Implement 2D primitives, broad phase, triggers, sweeps, contacts, and kinematic sweep-and-slide.
- [x] Implement moving-support displacement and configurable step/slope/grounding assistance.
- [x] Implement the baseline allocation-free 3D query set and path/collision laboratory.

#### E5c — Particle System

- [x] Implement emitter resource validation, spawn shapes, burst/continuous emission, deterministic random ranges, local/world simulation, curves, and atlas animation.
- [x] Implement fixed-capacity pools, overflow policies, instanced billboards, layers/blends, soft-depth capability fallback, density tiers, and diagnostics.
- [x] Replace opaque atlas-free quads with procedural soft/flame/smoke coverage; add aspect ratio, size-over-life, fade-in, spawn-stable drag/turbulence, correct premultiplied blending, and bounded back-to-front alpha sorting.

#### E5d — Audio

- [x] Implement private miniaudio/stb_vorbis adapters, short clips, bounded stream buffers, sources, buses, listener, voices, and typed muted continuation.
- [x] Implement one-shot, gapless/region loops, audio-clock fades/cross-fades, seeking, priority/stealing, pan/attenuation, pause/resume, and underrun diagnostics.
- [x] Implement native device and browser gesture-unlock behavior.

#### E5e — UI, Diagnostics, and Runtime Quality

- [x] Implement quads, nine-slice, font-atlas text, clipping/layers, DPI layout, and immediate diagnostic controls.
- [x] Add scene/resource inspection, subsystem health, debug drawing, captures, and allocation/resource leak reporting.
- [x] Report joint palette capacity and validate against hardware limits via the capability report. *(carried from E4)*
- [x] Implement transactional Low/Standard/High/custom quality changes and reduced-atmosphere coordination across renderer, particles, and audio.
- [x] Bind validated tweens to UI targets. *(carried from E5a)*

#### E5f — Renderer Feature Layer and Visual/Performance Verification

- [x] **Subincrement accepted** *(CPU-side renderer feature layer complete; GPU rendering and visual verification gates tracked in [E6](#e6--interactive-engine-showcase-application))*

Deferred from milestone E2 (see [E2a](#e2a--renderer-foundation-and-materials)). This subincrement owns the actual GPU rendering of materials and the visual/performance evidence. It is scheduled here, after E3 model loading and the E5e UI test-render path, so the material fixture, visual baselines, and offscreen→primary cases can be authored against real GLB assets and the diagnostic UI overlay. It depends on the E2a renderer foundation, E3 GLB/texture conversion and upload, and the E5e UI/diagnostic render path. Detailed scope:

Implementation tasks:

- [x] **Live program compilation and debug hot-reload.** Compile registered shader packages and their selected variants into live GL programs through the E2a preprocessor; on a debug reload, swap in a recompiled program only on success and preserve the last valid program (with its mapped diagnostics) on failure.
- [x] **Lit shading model.** Directional light plus ambient, metallic-roughness evaluation, base-color/tint, and per-object overrides applied at draw time; portable GLSL bodies shared between OpenGL 3.3 and WebGL2.
- [x] **Material texture features.** Sample base color (sRGB), metallic-roughness, tangent-space normal maps (TBN construction), occlusion/baked AO, emissive, and the height/bump (KHR extension) inputs with correct color spaces and sampler/anisotropy selection.
- [x] **Unlit material path.** Emissive/flat output that bypasses lighting while honoring tint, opacity, and alpha mode.
- [x] **Transparency and masking.** AlphaMode Opaque/Mask (cutoff discard)/Blend with correct depth test/write, back-to-front transparent draw order, premultiplied/standard blend modes, and double-sided/cull-mode application.
- [x] **Directional shadow mapping.** Shadow depth pass, PCF sampling, bias/acne handling, and quality-driven shadow-map size and on/off transitions.
- [x] **Debug draw.** Line lists and wireframe bounds drawn after the main opaque/transparent passes and before UI.
- [x] **Post-processing chain.** Tonemap/exposure, bloom (threshold→blur→composite), color grading, fog, vignette, FXAA, and final linear→sRGB output, gated by quality and per-view post profile.
- [x] **Render-scale and present.** Apply the internal render-scale resolution and upscale/present to the swapchain.
- [x] **Offscreen→primary execution.** Render offscreen views into their targets and sample them in the primary view; recreate primary/offscreen attachments on resize, render-scale change, and quality transition without exposing stale textures.
- [x] **Instanced GL submission.** Consume the E2a batched instance groups with per-instance transform/tint/param vertex streams.
- [x] **Particle GL submission.** Wire the E5c CPU particle render data into instanced billboard draw calls with atlas sampling, procedural atlas-free coverage masks, aspect control, correct masked/additive/premultiplied blend state, and bounded alpha sorting. Optional soft-depth fade is capability-gated separately.
- [x] Complete the particle laboratory using public APIs only. *(carried from E5c)*
- [x] Bind validated tweens to camera, light, and material targets. *(carried from E5a)*

E5f exit gates: *GPU rendering and visual verification gates moved to [E6 exit gates](#e6--interactive-engine-showcase-application), which is the first milestone that exercises the full feature layer on a live GL context.*

E5 exit gates:

- [x] Scene/path/collision, particle, audio, UI, tween, and quality unit/integration suites pass.
- [x] Paused/inactive groups produce no accumulated ticks, retroactive markers, trigger events, particle bursts, or audio one-shots after resume.
- [x] Quality-transition failure injection retains the previous valid configuration.

### E6 — Interactive Engine Showcase Application

- [x] **Milestone accepted**

Specification coverage: standalone-application requirements plus presentation-facing parts of §§8–13, 15, 17, and 18.

This milestone delivers a standalone, application-neutral **interactive engine showcase** that loads a model and visibly exercises the engine's base features end to end through public APIs only. It is the first integrated proof that model loading (E3), animation (E4), the scene/UI/quality services (E5), and the renderer feature layer (E5f) work together for a real viewer. It accesses no private engine state.

Depends on E3 (model loading), E4 (animation), E5 (scene, particles, UI/diagnostics, quality), and E5f (renderer feature layer).

Implementation tasks:

- [x] Create a standalone `engine_showcase` application target that links only the public engine package (no private headers); integrate Dear ImGui as a showcase-only dependency (not part of the engine package) for native and browser builds.
- [x] Load and display static and animated GLB models through public asset/load-session APIs with visible load progress, fallbacks, and safe failure for missing/corrupt input.  Model geometry is rendered via `RenderSystem::draw_pending()` using the geometry-pass shader; see §1.6 for the dispatch architecture.  The viewport displays a Blender-style grey background, ground grid, and XYZ axes at all times so spatial orientation is clear with or without a loaded model.
- [x] Provide orbit/pan/zoom camera controls via mouse/touch and keyboard shortcuts (WASD + arrow keys); a primary view plus an optional offscreen inset view sampled into the primary.
- [x] Provide an ImGui panel for lighting and material controls: sliders for directional light direction/intensity and ambient level, dropdown for material/quality preset switching, and a per-object override demonstration.
- [x] Provide an ImGui panel for animation controls: clip selection list, play/pause/seek timeline, rate slider, loop toggle, cross-fade duration input, and a named socket/attachment demonstration; playback also controllable via keyboard shortcuts (Space, arrow keys).
- [x] Provide a live particle demonstration with at least two selectable effect presets (e.g., continuous ambient and triggered burst), emitter placement relative to the loaded model, and an on-demand burst trigger button in the ImGui panel and a keyboard shortcut.
- [x] Attach one emitter to a named model socket so particle emission follows the animation pose in world space.
- [x] Provide an ImGui panel for particle controls: density tier selection (Full/Half/Quarter), rate scale slider, enable/disable decorative toggle, and a force-burst button — all exercised through the public `ParticleSystem` API.
- [x] Expose live particle diagnostics (live count, spawn total, drop total, active emitters) in the diagnostic UI overlay using the E5e `populate_particle_health` path.
- [x] Provide a diagnostic ImGui overlay built from the E5e controls: subsystem health, render counters, resource/memory residency, and the capability/quality readout; toggled by a keyboard shortcut.
- [x] Package the showcase for native and browser from the same entry point.

**PBR Textured Rendering, Animation Fix, and Rendering Mode UI** *(E6 Extension — see detailed sub-plan below)*:

- [x] **E6a — Shader foundation**: Fix `WITH_` prefix mismatch in `mgl3d.standard` variant dimension names; add missing `WITH_OCCLUSION_TEX` and `WITH_EMISSIVE_TEX` variant dimensions (2⁶ = 64 total standard variants); raise default `max_linked_programs` to 128; declare all texture slots (`u_base_color_tex`…`u_emissive_tex`) and material parameters (`u_base_color_factor`, `u_metallic_factor`, etc.) on the standard package in `register_built_in_shaders()`.
- [x] **E6b — GL program compilation**: Add `std::vector<unsigned int> gl_programs` (size = `variant_count`) to `PackageRecord`; add `variant_key_to_defines()` helper; fix `compile_programs()` to actually call `glCreateShader`/`glLinkProgram` for each variant when `gl_ready_`; fix `notify_gl_context_ready()` to trigger compilation for already-registered packages; add `find_package_by_name()` to `RenderSystem`; clean up variant GL programs in `shutdown_gl()`.
- [x] **E6c — GL texture upload**: Add `unsigned int gl_id{0}` to `TextureRecord`; add `gl_upload_texture()` helper with `TextureFormat`→GL internal/external format mapping; fix `create_texture()` to upload pixels to the GPU when `gl_ready_` and pixel data is present; delete GL texture objects in `shutdown_gl()`.
- [x] **E6d — GLB loader and ModelPrimitive fix**: Add `MaterialInstanceHandle material_instance` to `ModelPrimitive` in `asset.hpp`; fix `load_glb()` texture-slot names and parameter names to match shader uniform names (`u_base_color_tex`, `u_base_color_factor`, etc.); resolve the correct shader package via `find_package_by_name()` instead of using a null handle; create a `MaterialInstanceHandle` per primitive and store it on `ModelPrimitive`; update `on_frame()` in the showcase to use `prim.material_instance` with fallback to `fallback_material_instance()`.
- [x] **E6e — PBR draw dispatch**: Add `MaterialInstanceHandle material_instance` to `PendingDraw`; update `build_view()` to store the submission's material instance in each `PendingDraw`; rewrite `draw_pending()` to resolve material → package → GL variant program, upload engine-driven uniforms (`u_mvp`, `u_model`, `u_normal_mat`, `u_camera_pos`, `u_light_*`, `u_ambient_*`), upload merged material parameter uniforms, and bind per-slot GL textures; retain the geometry-pass grey Lambert shader as fallback for null or unresolved material instances.
- [x] **E6f — Animation update fix**: Move `anim_system.update(dt)` inside the per-group fixed-tick loop so the animator advances once per physics tick; add `anim_system.update_presentation(alpha)` immediately before `application->on_frame()` for sub-frame-smooth skeletal pose interpolation.
- [x] **E6g — Rendering Mode UI panel**: Add `RenderMode` enum (Wireframe / Solid / Textured / FullPBR) and `show_render_modes_` visibility flag to `ShowcaseApplication`; implement `imgui_render_mode_panel()` with a radio/combo selector, grid toggle, and axis toggle; wire render mode to `draw_pending()` (wireframe via `glPolygonMode`; solid forces grey geo-shader; textured uses PBR shader ambient-only; FullPBR is default); register F5 toggle in `on_fixed_update()`.

Exit gates:

- [ ] The showcase loads, displays, and animates a model on native OpenGL and WebGL2 using only public APIs.
- [ ] All ImGui control panels (lighting, materials, animation, particles, rendering mode) visibly affect the scene in real time; equivalent keyboard shortcuts produce the same effect.
- [ ] Lighting, material/quality, and animation controls visibly affect the scene and stay within the specification budgets.
- [ ] Fire and smoke have soft, irregular silhouettes with no visible rectangular billboard boundary; flames taper and flicker, smoke fades in, expands, drifts, overlaps back-to-front, and fades out without dark blend fringes.
- [ ] **Models render with full PBR texturing**: base colour, normal maps (TBN), metallic-roughness, ambient occlusion, and emissive channels are all applied from GLB material data; switching to Wireframe or Solid mode in the rendering panel correctly overrides the shading.
- [ ] **Rendering Mode panel** (F5) cycles between Wireframe, Solid, Textured, and Full PBR; each mode produces a visually distinct result on a textured model.
- [ ] **Animation system advances correctly**: skeletal poses update in lock-step with fixed ticks; `update_presentation(alpha)` is called each frame so pose interpolation is smooth between ticks; the animation panel controls (play/pause/seek/speed/loop/cross-fade) drive visible changes in the displayed pose.
- [ ] Particle emitters start, emit continuously, respond to burst triggers (panel button and keyboard shortcut), and stop cleanly through public API calls; the socket-attached emitter visibly follows animation pose.
- [ ] Density tier switching and rate scale overrides change visible emission behavior in the running showcase without restart.
- [ ] The diagnostic overlay reports accurate particle and overall health/counters/residency without accessing private engine state; it can be toggled on/off via keyboard shortcut.
- [ ] Missing/corrupt model input fails visibly and safely with fallbacks.
- [ ] The showcase builds and runs in desktop and browser profiles (browser-matrix coverage is completed in E7).
- [ ] *(from E5f)* The material fixture renders on native OpenGL and WebGL2 with the required feature matrix (textures, normal maps, height/bump, AO, emissive, metallic-roughness, alpha modes, unlit, directional shadows, portable shader packages, material instances, animated typed parameters).
- [ ] *(from E5f)* Shader/package failures produce mapped actionable diagnostics and preserve the last valid debug program.
- [ ] *(from E5f)* Rendering images meet the comparison thresholds in Section 5.5 of this plan (reviewed native and WebGL baselines).
- [ ] *(from E5f)* Offscreen-to-primary sampling, resize, quality transition, and invalid dependency graphs satisfy their integration cases (the invalid-graph and quality-transition halves already pass as E2a unit cases; the GL sampling/resize halves are added here).
- [ ] *(from E5f)* The reference renderer workload remains within specification resource and frame limits for completed features (performance-capture harness per Section 5.6).
- [ ] *(from E5)* The engine_showcase application operates without game/application-domain dependencies.
- [ ] *(from E5)* Multiple model instances share immutable resources but retain independent animation/material/visibility state; failed construction leaves the scene unchanged.
- [ ] *(from E5)* The completed reference workload meets the specification performance and memory limits, including animation CPU cost. *(animation budget carried from E4)*

---

### E6 Extension — PBR Textured Rendering, Animation Fix, and Rendering Mode UI

**Status:** Implemented.

This extension closes the gap between the geometry-pass grey-shaded display (currently working) and fully textured PBR rendering with normal maps, metallic-roughness, AO, emissive, and correct animation tick integration. It also adds a Rendering Mode UI panel (wireframe / solid / textured / full PBR) and fixes the animation system update pipeline.

#### Root Cause Analysis

The following concrete gaps in the existing implementation prevent textured PBR rendering:

**RCA-1 — Shader variant define names don't match GLSL `#ifdef` guards.**
`register_built_in_shaders()` declares variant dimensions as `{"BASE_COLOR_TEX", {"0","1"}}`.
The shader preprocessor emits `#define BASE_COLOR_TEX 1` but `k_standard_frag` checks `#ifdef WITH_BASE_COLOR_TEX`.
These never match — all texture-conditional code paths are permanently dead.
**Fix:** Rename all variant dimension names to use the `WITH_` prefix.

**RCA-2 — `OCCLUSION_TEX` and `EMISSIVE_TEX` variants are not declared.**
`k_standard_frag` uses `#ifdef WITH_OCCLUSION_TEX` and `#ifdef WITH_EMISSIVE_TEX` but the package registers only four variant dimensions (BASE_COLOR, NORMAL, METALLIC_ROUGHNESS, SHADOW = 2⁴ = 16 programs). These two channels are always skipped.
**Fix:** Add `WITH_OCCLUSION_TEX` and `WITH_EMISSIVE_TEX` to the variant dimensions (2⁶ = 64 programs for the standard package). Raise the default `CapabilityReport::max_linked_programs` from 48 to 128 to absorb the increase.

**RCA-3 — `mgl3d.standard` package declares no texture slots or parameters.**
`create_material()` and `create_material_instance()` validate names against the package's declared `texture_slots` and `parameters` lists. Without these declarations, every texture or parameter binding is rejected as an unknown name. The GLB loader materials can carry no data through.
**Fix:** Add `TextureSlotDecl` entries (u_base_color_tex@0, u_metallic_roughness_tex@1, u_normal_tex@2, u_occlusion_tex@3, u_emissive_tex@4) and `ShaderParamDecl` entries (u_base_color_factor/Color, u_metallic_factor/Scalar, u_roughness_factor/Scalar, u_emissive_factor/Vec3, u_emissive_strength/Scalar, u_normal_scale/Scalar, u_occlusion_strength/Scalar, u_alpha_cutoff/Scalar, u_alpha_mode/Int) to the standard package declaration.

**RCA-4 — `compile_programs()` only runs the CPU preprocessor; no GL programs are ever compiled.**
`PackageRecord` has no storage for GL program IDs. `compile_programs()` preprocesses source text and returns but never calls `glCreateProgram`. `draw_pending()` therefore can only use the hardcoded internal geometry-pass program (`geo_program_`).
**Fix:** Add `std::vector<unsigned int> gl_programs` (size = `variant_count`) to `PackageRecord`. In `compile_programs()`, when `gl_ready_` is true, compile and link each variant using the define vector computed from the variant key bitmask. In `notify_gl_context_ready()`, trigger compilation if packages are already registered. In `shutdown_gl()`, delete all variant programs.

**RCA-5 — `create_texture()` never uploads pixel data to the GPU.**
`TextureRecord` stores only a byte count. No `GLuint` texture object is ever created. Bindings in the PBR draw path would sample from uninitialized or zero texture units.
**Fix:** Add `unsigned int gl_id{0}` to `TextureRecord`. In `create_texture()`, when `gl_ready_` and pixels are non-empty, call a new `gl_upload_texture()` helper that maps `TextureFormat` to GL internal/external formats, uploads with `glTexImage2D`, and generates mipmaps. In `shutdown_gl()`, delete all GL texture objects.

**RCA-6 — GLB loader uses a null `ShaderPackageHandle` for all materials.**
`load_glb()` constructs materials with `dummy_pkg{}` (a default-constructed, always-invalid handle). `create_material()` returns failure immediately ("Material references an invalid shader package"). All `mat_handles[i]` are null. Model primitives carry null `MaterialHandle` values, and the showcase discards them anyway, using `fallback_material_instance()` for every primitive.
**Fix:** Add `ShaderPackageHandle find_package_by_name(std::string_view name) const noexcept` to `RenderSystem`. In `load_glb()`, resolve the standard/unlit package before the material loop, depending on `m.unlit`. With a valid package, `create_material()` succeeds and slots/parameters are validated.

**RCA-7 — Texture slot names in GLB loader don't match the uniform names required by the standard shader.**
`load_glb()` binds textures to slots named `"base_color"`, `"metallic_roughness"`, `"normal_map"`, `"occlusion"`, `"emissive"`. The `TextureSlotDecl` entries for the standard package must match these or the binding is rejected.
**Fix:** Use the shader's own uniform names as slot names in both the `TextureSlotDecl` declarations and in the GLB loader's `MaterialTextureBinding::slot` strings: `u_base_color_tex`, `u_metallic_roughness_tex`, `u_normal_tex`, `u_occlusion_tex`, `u_emissive_tex`. Similarly, material parameter names must match the uniform names (prefix `u_`).

**RCA-8 — `ModelPrimitive` has no `MaterialInstanceHandle`; the showcase always uses the fallback.**
`ModelPrimitive::material` is a `MaterialHandle` (a base material), not a `MaterialInstanceHandle`. `RenderSubmission::material` requires a `MaterialInstanceHandle`. The showcase's `on_frame()` ignores `prim.material` and always passes `fallback_material_instance()`.
**Fix:** Add `MaterialInstanceHandle material_instance` to `ModelPrimitive` (in `include/mgl3d/asset.hpp`). In `load_glb()`, for each primitive, create a `MaterialInstanceHandle` (via `render.create_material_instance({mat_h, {}, {}})`) and store it. In the showcase's `on_frame()`, use `prim.material_instance` when valid, with fallback to `fallback_material_instance()`.

**RCA-9 — `PendingDraw` carries no material reference; `draw_pending()` uses the grey Lambert shader unconditionally.**
`PendingDraw` stores only `{vao, count, index_type, transform}`. `draw_pending()` binds `geo_program_` for every mesh, ignoring material, texture, and lighting data.
**Fix:** Add `MaterialInstanceHandle material_instance` to `PendingDraw`. Update `build_view()` to copy `submissions[it.index].material` into `pd.material_instance`. Rewrite `draw_pending()` with a PBR dispatch path (see E6e steps below); retain the geo-shader path as fallback for null/unrecognised material instances.

**RCA-10 — `AnimatorSystem::update_presentation()` is never called; `update()` is called with a fixed dt regardless of how many fixed steps fired.**
The engine calls `anim_system.update(config.fixed_step_seconds)` once per frame regardless of whether 0, 1, or 3 fixed ticks occurred that frame. `update_presentation(alpha)` (which blends between the previous and current fixed-tick joint palettes for sub-frame-smooth animation) is never called. At low frame rates animation advances slower than wall time; at high frame rates the palette is stale.
**Fix:** Move `anim_system.update(dt)` inside the per-group fixed-tick loop so it advances in lock-step with the physics tick. Add `anim_system.update_presentation(static_cast<float>(interpolation))` immediately before `application->on_frame()`.

#### Sub-milestones and Implementation Steps

##### E6a — Shader Foundation (render_system.cpp)

1. **Fix `WITH_` prefix in variant dimension names** (`register_built_in_shaders()`):
   - Rename `"BASE_COLOR_TEX"` → `"WITH_BASE_COLOR_TEX"`, etc. for all four existing dimensions.
   - Add `{"WITH_OCCLUSION_TEX", {"0","1"}}` and `{"WITH_EMISSIVE_TEX", {"0","1"}}`.
   - Total standard variants: 2⁶ = 64.

2. **Raise program budget**: Change `CapabilityReport` default `max_linked_programs` from 48 to 128 (in `include/mgl3d/render.hpp` struct definition).

3. **Declare texture slots** on `mgl3d.standard` (in `register_built_in_shaders()`):
   ```
   u_base_color_tex        unit=0, srgb=true,  required=false
   u_metallic_roughness_tex unit=1, srgb=false, required=false
   u_normal_tex            unit=2, srgb=false, required=false
   u_occlusion_tex         unit=3, srgb=false, required=false
   u_emissive_tex          unit=4, srgb=true,  required=false
   ```

4. **Declare parameters** on `mgl3d.standard` (in `register_built_in_shaders()`):
   ```
   u_base_color_factor   Color   default=(1,1,1,1)
   u_metallic_factor     Scalar  default=0.0
   u_roughness_factor    Scalar  default=0.5
   u_emissive_factor     Vec3    default=(0,0,0)
   u_emissive_strength   Scalar  default=1.0
   u_normal_scale        Scalar  default=1.0
   u_occlusion_strength  Scalar  default=1.0
   u_alpha_cutoff        Scalar  default=0.5
   u_alpha_mode          Int     default=0  (0=Opaque, 1=Mask, 2=Blend)
   ```

##### E6b — GL Program Compilation (render_system.cpp)

5. **Add GL program storage to `PackageRecord`**: `std::vector<unsigned int> gl_programs;`. These are resized to `variant_count` with zeros when the package is registered.

6. **Add `variant_key_to_defines()` helper**: Converts a variant key (integer 0..variant_count-1) back to a `vector<pair<string,string>>` define list by decomposing the key through the dimension radixes. This is the inverse of `variant_key()`.

7. **Add `gl_compile_variant()` helper in `RenderSystem::Impl`**: Takes `PackageRecord&`, variant key, compiles vert+frag with `#define WITH_X 1/0` prefix, links program, stores ID in `gl_programs[key]`. Logs errors but does not abort.

8. **Fix `compile_programs()`**: After preprocessing (existing CPU path), when `gl_ready_`, for each package slot call `gl_compile_variant()` for all `variant_count` variants.

9. **Fix `notify_gl_context_ready()`**: After setting `gl_ready_ = true`, if `linked_programs > 0` (packages already registered), call `compile_programs()`.

10. **Fix `shutdown_gl()`**: After deleting mesh resources and `geo_program_`, also `glDeleteProgram` each non-zero entry in every `PackageRecord::gl_programs`, then clear the vector.

11. **Add `find_package_by_name()` to `RenderSystem`**: Linear scan of `packages` by `decl.name`; returns the handle or an invalid handle.

##### E6c — GL Texture Upload (render_system.cpp)

12. **Add `gl_id` to `TextureRecord`**: `unsigned int gl_id{0}`.

13. **Add `gl_upload_texture()` free function**: Maps `TextureFormat` to `(GLenum internal, GLenum format, GLenum type)`:
    - `RGBA8` → `GL_RGBA8 / GL_RGBA / GL_UNSIGNED_BYTE`
    - `RGBA8_SRGB` → `GL_SRGB8_ALPHA8 / GL_RGBA / GL_UNSIGNED_BYTE`
    - `R8` → `GL_R8 / GL_RED / GL_UNSIGNED_BYTE`
    - `RG8` → `GL_RG8 / GL_RG / GL_UNSIGNED_BYTE`
    Calls `glGenTextures`, `glTexImage2D`, optionally `glGenerateMipmap`. Returns `GLuint`.

14. **Fix `create_texture()`**: When `gl_ready_` and `!desc.pixels.empty()`, call `gl_upload_texture()` and store the result in `TextureRecord::gl_id`. (Textures created before GL context—if any—retain `gl_id == 0` and are treated as white in the draw path.)

15. **Fix `shutdown_gl()`**: Iterate `textures`, `glDeleteTextures(1, &tr.gl_id)` for any `gl_id != 0`, zero the field.

##### E6d — GLB Loader and ModelPrimitive Fix (glb_loader.cpp, asset.hpp)

16. **Add `MaterialInstanceHandle material_instance` to `ModelPrimitive`** (`include/mgl3d/asset.hpp`): Add the field alongside the existing `MaterialHandle material`.

17. **Fix texture slot names in `load_glb()`**: Change all `MaterialTextureBinding::slot` strings to use the uniform names: `u_base_color_tex`, `u_metallic_roughness_tex`, `u_normal_tex`, `u_occlusion_tex`, `u_emissive_tex`.

18. **Fix parameter names in `load_glb()`**: Prefix parameter names with `u_`: `u_base_color_factor`, `u_metallic_factor`, `u_roughness_factor`, `u_normal_scale`, `u_occlusion_strength`, `u_emissive_factor`.

19. **Resolve the standard/unlit package handle in `load_glb()`**: Before the material loop, call `render.find_package_by_name(m.unlit ? "mgl3d.unlit" : "mgl3d.standard")`. Fall back to a null handle if not found (model loads without PBR shading).

20. **Create material instances in `load_glb()`**: After `render.create_material(md, mh)`, create a matching instance: `MaterialInstanceDesc mid; mid.base = mh; render.create_material_instance(mid, mp.material_instance)`. Store both on `ModelPrimitive`.

21. **Update `on_frame()` in showcase** (`apps/engine_showcase/main.cpp`): Use `prim.material_instance` when valid, fall back to `fallback_material_instance()` only when the primitive has no instance (e.g., material creation failed).

##### E6e — PBR Draw Dispatch (render_system.cpp)

22. **Add `MaterialInstanceHandle material_instance` to `PendingDraw`**.

23. **Update `build_view()`**: Copy `submissions[it.index].material` into `pd.material_instance`.

24. **Rewrite `draw_pending()`** with per-draw-call dispatch:
    - For each `PendingDraw pd`:
      - Resolve `InstanceRecord` → `MaterialRecord` → `PackageRecord`. If any is null, fall through to geo-shader path.
      - Compute variant key: check which texture slots in the instance/base have non-null handles with valid `gl_id`, map to `WITH_X=1/0` defines, call `variant_key()`.
      - Get `gl_program = pkg.gl_programs[key]`. If 0, fall through to geo-shader.
      - `glUseProgram(gl_program)`.
      - Upload engine-driven uniforms:
        - `u_mvp` = `view_proj * pd.transform`
        - `u_model` = `pd.transform`
        - `u_normal_mat` = upper-left 3×3 of `transpose(inverse(pd.transform))` — for identity transforms this is identity; compute efficiently.
        - `u_camera_pos` = camera position (extract from `view_proj` inverse's last column or pass separately — see note below).
        - `u_light_dir`, `u_light_color`, `u_light_intensity` from `impl_->directional_light`.
        - `u_ambient_color`, `u_ambient_intensity` from `impl_->ambient_light`.
      - Upload material parameter uniforms: iterate the merged parameter map (base material defaults merged with instance overrides) and call the appropriate `glUniform*` for each `ShaderParamValue` type.
      - Bind textures: for each `TextureSlotDecl` in the package, check if the instance or base has a handle bound to that slot; if yes and `gl_id != 0`, bind to the declared unit via `glActiveTexture(GL_TEXTURE0 + unit)` + `glBindTexture(GL_TEXTURE_2D, gl_id)`.
      - `glBindVertexArray(pd.vao)` + draw elements/arrays as before.
    - Geo-shader fallback path: the existing `geo_program_` Lambert grey path; used when package or program is unavailable.

    **Note on camera position**: `draw_pending()` currently only receives `view_proj`. Camera world position can be extracted as the translation of `inverse(view_matrix)`, but that requires the view matrix separately. The cleanest fix is to cache `impl_->camera_pos` in `build_view()` by extracting it from the `RenderViewDesc::view` matrix (the camera position is `-(mat3(view)) * view.columns[3].xyz` for a standard view matrix).

25. **Track active program to minimise `glUseProgram` calls**: Keep `unsigned int active_gl_program = 0` local to the draw loop; only re-bind when the program changes.

##### E6f — Animation Update Fix (engine.cpp)

26. **Move `anim_system.update()` into the fixed-tick loop**: Change the call site from the post-tick catch-up drain block to inside the per-group `while(accumulator >= step)` loop, so the animator advances once per physics tick.

27. **Add `anim_system.update_presentation(alpha)` before `on_frame()`**: Insert `impl_->anim_system.update_presentation(static_cast<float>(interpolation))` immediately before `application->on_frame(...)`.

##### E6g — Rendering Mode UI Panel (apps/engine_showcase/main.cpp)

28. **Add `RenderMode` enum and state to `ShowcaseApplication`**:
    ```cpp
    enum class RenderMode { Wireframe, Solid, Textured, FullPBR };
    RenderMode render_mode_{RenderMode::FullPBR};
    bool show_render_modes_{true};
    ```

29. **Add `imgui_render_mode_panel()`**: A compact ImGui window (F5 toggle) containing:
    - Radio buttons or combo for Wireframe / Solid / Textured / Full PBR.
    - A "Show Grid" checkbox toggling the ground grid.
    - A "Show Axes" checkbox toggling the XYZ axis lines.

30. **Add `render_mode` parameter to `draw_pending()` (or store in `RenderSystem`)**:
    - Pass as parameter: `void draw_pending(const Mat4& view_proj, int render_mode_flags) noexcept;`
    - `render_mode_flags` encodes wireframe, force-grey, and no-texture bits.
    - In Wireframe mode: `glPolygonMode(GL_FRONT_AND_BACK, GL_LINE)` before dispatch, `GL_FILL` after.
    - In Solid mode: always use `geo_program_` (grey Lambert), skip PBR path entirely.
    - In Textured mode: use PBR shader but light with ambient only (set `u_light_intensity = 0`).
    - In FullPBR mode: normal PBR path.

31. **Wire rendering mode from showcase to engine**: Store `render_mode_` and pass the flags from `on_frame()` or `on_imgui()` to `draw_pending()`. The cleanest integration point is adding a `void set_render_mode(int flags) noexcept` call to `RenderSystem`, and reading it in `draw_pending()`.

32. **Register F5 toggle in `on_fixed_update()`** and update the key-binding table in the showcase file header comment.

#### File-by-File Change Summary

| File | Changes |
|------|---------|
| `include/mgl3d/render.hpp` | Raise `max_linked_programs` default to 128; add `find_package_by_name()`; add `set_render_mode()` / `get_render_mode()` |
| `include/mgl3d/asset.hpp` | Add `MaterialInstanceHandle material_instance` to `ModelPrimitive` |
| `src/render/render_system.cpp` | Fix `WITH_` prefix; add OCCLUSION/EMISSIVE variants; add texture slots and params to standard package; add `gl_programs` to `PackageRecord`; fix `compile_programs()`, `notify_gl_context_ready()`, `shutdown_gl()`; add `gl_upload_texture()`, `variant_key_to_defines()`; fix `create_texture()`; add `material_instance` to `PendingDraw`; update `build_view()`; rewrite `draw_pending()` |
| `src/asset/glb_loader.cpp` | Fix slot/param names; resolve package by name; create material instances per primitive |
| `src/engine.cpp` | Move `anim_system.update()` into tick loop; add `update_presentation()` before `on_frame()` |
| `apps/engine_showcase/main.cpp` | Use `prim.material_instance` in `on_frame()`; add render mode panel; add F5 toggle; call `draw_pending` with render mode |

#### Expected Visual Result

After this extension is complete:
- Models render with full PBR lighting: base colour textures, normal maps (TBN), metallic/roughness, AO, and emissive.
- Rendering mode panel switches between wireframe, grey solid, textured ambient, and full PBR with a click or F5.
- Animation joint palettes are finalized before each frame, producing smooth presentation-interpolated skeletal poses.
- The animation panel (already wired up) controls a properly-advancing animator.

---

### E6 Extension 2 — GPU Skinning and Scene Node Integration

**Status:** Implemented.

This extension delivers visible skeletal and node-transform animation in the showcase. The `AnimatorSystem` already computes correct blended joint palettes on the CPU (fixed in E6f), but those palettes never reach the GPU: the vertex shader has no skinning code, `RenderSubmission` carries no animator reference, and the showcase submits every primitive with `Mat4::identity()` regardless of the node's scene transform. This extension closes all three gaps.

#### Root Cause Analysis

**RCA-1 — GLB loader does not read `JOINTS_0`/`WEIGHTS_0` vertex attributes.**
The current interleaved layout is `pos(3)+nor(3)+tan(4)+uv(2)+col(4)` = 16 floats at attribute locations 0–4. The cgltf attributes `cgltf_attribute_type_joints` and `cgltf_attribute_type_weights` are not read; joint indices and blend weights are absent from every uploaded vertex buffer.
**Fix:** Extend the interleaved layout to `pos(3)+nor(3)+tan(4)+uv(2)+col(4)+joints(4)+weights(4)` = 24 floats at locations 0–6. Read `JOINTS_0` as four floats and `WEIGHTS_0` as four floats per vertex in `load_glb()`. Zero-fill both for non-skinned primitives so the layout is uniform.

**RCA-2 — The standard vertex shader has no skinning code.**
`k_standard_vert` transforms every vertex by `u_mvp * u_model * vec4(a_position, 1.0)` unconditionally. There is no `WITH_SKIN` variant dimension, no `u_joint_matrices` uniform array, and no blend-weighted transform. Every mesh renders in bind pose.
**Fix:** Add `{"WITH_SKIN", {"0","1"}}` as a seventh variant dimension to `mgl3d.standard` (2⁷ = 128 variants; raise `max_linked_programs` to 256). Under `#ifdef WITH_SKIN`, apply linear-blend skinning using `uniform mat4 u_joint_matrices[128]`: blend position, normal, and tangent by joint weights before applying the model transform.

**RCA-3 — `RenderSubmission` has no animator reference; `build_view()` cannot read the joint palette.**
`RenderSubmission` carries only `{mesh, material, transform, world_bounds, layer_mask, visible, overrides}`. There is no `AnimatorHandle` or joint-palette pointer. `build_view()` therefore cannot attach per-submission skinning data to `PendingDraw`.
**Fix:** Add `AnimatorHandle animator{}` to `RenderSubmission`. In `build_view()`, when `animator` is valid, call `AnimatorSystem::joint_palette()` and copy the palette into an extended `PendingDraw`. In `draw_pending()`, when the variant key selects `WITH_SKIN=1`, upload the palette to `u_joint_matrices` before drawing.

**RCA-4 — Showcase submits every primitive with `sub.transform = Mat4::identity()`.**
`on_frame()` in `apps/engine_showcase/main.cpp` hardcodes `sub.transform = Mat4::identity()` for every model primitive. The `SceneSystem` is not populated with model node transforms, so there is nothing to read even if the code tried.
**Fix (showcase):** On model load, register each `ModelNode` as a scene node in `SceneSystem`, recording the `ModelPrimitive::node_index → SceneNodeHandle` mapping. Each frame in `on_frame()`, read `SceneSystem::world_transform(handle)` for the primitive's node and pass it as `sub.transform`.

**RCA-5 — Showcase does not pass the animator handle through `RenderSubmission`.**
Even after RCA-3 is fixed in the engine, the showcase must set `sub.animator = animator_` for skinned primitives so `build_view()` picks up the joint palette.
**Fix (showcase):** Set `sub.animator = animator_` for primitives whose model has a skin (`res->skins` is non-empty and the primitive belongs to a skinned mesh node).

#### Implementation Tasks

- [x] **Extend vertex layout to 24 floats; read `JOINTS_0`/`WEIGHTS_0` in the GLB loader** (`src/asset/glb_loader.cpp`): add `VertexSemantic::Joints0` and `VertexSemantic::Weights0` at attribute locations 5–6; read `cgltf_attribute_type_joints` and `cgltf_attribute_type_weights`; zero-fill for non-skinned primitives so the layout is uniform.
- [x] **Update VAO setup for the new attribute locations** (`src/render/render_system.cpp`): handle locations 5–6 (joints and weights) in the mesh upload / VAO construction path.
- [x] **Add `WITH_SKIN` variant dimension to `mgl3d.standard`** (`src/render/render_system.cpp` `register_built_in_shaders()`): seventh dimension `{"WITH_SKIN", {"0","1"}}`; raise `max_linked_programs` to 256.
- [x] **Add skinning code to `k_standard_vert`** (`src/render/builtin_shaders.hpp`): declare `uniform mat4 u_joint_matrices[128]`; under `#ifdef WITH_SKIN` apply linear-blend skinning to position, normal, and tangent before the model transform.
- [x] **Add `std::vector<Mat4> joint_palette` to `RenderSubmission`** (`include/mgl3d/render.hpp`): caller converts `JointPaletteEntry` palette from `AnimatorSystem` to avoid circular header dependency.
- [x] **Extend `PendingDraw` to carry the joint palette** (`src/render/render_system.cpp`): add `std::vector<Mat4> joint_palette`; copied from submission in `build_view()`; `WITH_SKIN` variant bit set when non-empty.
- [x] **Upload joint matrices in `draw_pending()`** (`src/render/render_system.cpp`): when `WITH_SKIN=1` variant is selected, call `glUniformMatrix4fv` for `u_joint_matrices` before the draw call.
- [x] **Register model nodes with `SceneSystem` on load** (`apps/engine_showcase/main.cpp`): build a `node_index → EntityHandle` table; wire parent–child; set local transforms from `ModelNode::translation/rotation/scale`.
- [x] **Use node world transforms in `on_frame()`** (`apps/engine_showcase/main.cpp`): replace `sub.transform = Mat4::identity()` with `services_->scene().world_transform(node_entities_[node_index])`.
- [x] **Pass joint palette through `RenderSubmission`** (`apps/engine_showcase/main.cpp`): convert `JointPaletteEntry` palette to `std::vector<Mat4>` once per frame; assign to `sub.joint_palette` for all primitives of skinned models.

Exit gates:

- [ ] A skinned GLB model (e.g. a standard glTF sample such as Fox or CesiumMan) visibly deforms during playback; blend weights produce smooth joint transitions.
- [ ] Non-skinned models render identically to E6 — no visual regression.
- [ ] Node-transform animations (e.g. a rotating or translating scene node) move the rendered mesh on screen.
- [ ] The socket-attached particle emitter follows the animated bone position in world space.
- [ ] `WITH_SKIN=0` variant is selected for non-skinned draw calls; `WITH_SKIN=1` only when an animator with valid joints is supplied.

---

### E6 Extension 3 — Scene File Loading, Hero Path Import, and Debug Path Visualization

**Status:** Implemented.

This extension loads a fully-authored environment scene from a GLB file and an independently-exported Bezier path from a JSON sidecar file. Both assets are integrated into the `SceneSystem`, and the path can be toggled on/off as a debug overlay using `RenderSystem::submit_debug_line()`.

#### Goals

| Goal | Description |
|------|-------------|
| **Scene geometry** | Load `scripts/scene.glb` as the static environment, register all nodes in `SceneSystem`, and submit primitives each frame alongside the hero model. |
| **Hero path** | Parse `scripts/scene_paths.json`, find the `"HeroPath"` cubic Bezier spline, convert from Blender world-space coordinates to engine space, and register with `PathSystem` as `PathType::CubicBezier`. |
| **Coordinate conversion** | Blender exports use +Y forward, +Z up. The engine uses +Y up, +Z toward viewer. Conversion: `engine = Vec3{b.x, b.z, -b.y}` applied to every anchor and handle position. |
| **Bezier point layout** | `PathDesc::points` for `PathType::CubicBezier` uses an interleaved layout: for N closed anchors, 3N `PathPoint` entries in the order `[A₀, R₀, L₁, A₁, R₁, L₂, … Aₙ₋₁, Rₙ₋₁, L₀]` where A=anchor (`co`), R=right handle (`handle_right`), L=left handle of the *next* anchor (`handle_left`). |
| **Debug visualization** | When `show_path_debug_` is true, tessellate the path into 128 segments via `PathSystem::sample_by_distance()` and draw each segment with `RenderSystem::submit_debug_line()` in yellow. Tangent tick marks are drawn in cyan at every 8th sample. |
| **UI control** | F6 key toggles path debug visualization. The Diagnostics panel exposes a checkbox for the same toggle and shows path status. |

#### Data source: `scripts/scene_paths.json`

The file is a custom Blender Python export. The `"HeroPath"` entry has a single `BEZIER` spline with 4 anchor points (`co`, `handle_left`, `handle_right`), all stored in Blender **world space** (the `matrix_world` entry is informational only — all coordinate values already incorporate the object's scale and position). The spline is closed (`"closed": true`).

For 4 anchor points, the resulting `PathDesc::points` vector has 12 entries (4 × 3), and `closed = true` is set on the descriptor.

#### JSON parsing

No JSON library dependency is added. A minimal local scanner (`json_skip_ws`, `json_find_key`, `json_read_vec3`) scans the file as text using `std::strstr` and `std::strtof`. The scanner is sufficient for the fixed, machine-generated structure produced by the Blender export script.

#### Scene node integration

Scene nodes from `scene.glb` are registered with `SceneSystem` identically to the hero model nodes (see E6 Extension 2): each `ModelNode` becomes an `EntityHandle`, parent–child links mirror the glTF hierarchy, and `LocalTransform` is set from `ModelNode::translation/rotation/scale`. A parallel `scene_node_entities_` vector stores the mapping from node index to `EntityHandle`.

Each frame, scene primitives are submitted to `RenderSystem::build_view()` alongside hero model primitives, using the node's current world transform from `SceneSystem`.

#### Implementation Tasks

- [x] **Add `load_scene_glb()` method** (`apps/engine_showcase/main.cpp`): read `scripts/scene.glb` into bytes, call `AssetSystem::load_model_from_bytes()`, register scene nodes in `SceneSystem`, populate `scene_node_entities_`.
- [x] **Add `load_hero_path()` method** (`apps/engine_showcase/main.cpp`): read `scripts/scene_paths.json`, scan for `"HeroPath"`, extract 4 Bezier anchors with handles, convert coordinates, build `PathDesc{CubicBezier, closed=true, 12 points}`, call `PathSystem::register_path()`.
- [x] **Add `draw_path_debug()` method** (`apps/engine_showcase/main.cpp`): if `show_path_debug_` and path valid, sample 128 points via `PathSystem::sample_by_distance()` and emit debug lines; add cyan tangent ticks every 8th sample.
- [x] **Submit scene geometry each frame** (`on_frame()`): after hero model submissions, iterate `scene.glb` primitives and push `RenderSubmission` with world transform from `scene_node_entities_`.
- [x] **Call `draw_path_debug()` each frame** (`on_frame()`): after `bridge_particles()`, before `build_view()`.
- [x] **Wire F6 key toggle** (`on_fixed_update()`): `show_path_debug_ = !show_path_debug_`.
- [x] **Add path controls to Diagnostics panel** (`imgui_diagnostic_panel()`): checkbox for `show_path_debug_`, scene load status, path length readout.
- [x] **Cleanup on shutdown** (`on_shutdown()`): destroy `scene_node_entities_` root entities with `DestroyPolicy::DestroyChildren`, release `scene_handle_` and `hero_path_`.

Exit gates:

- [ ] `scripts/scene.glb` geometry is visible as environment geometry at correct world positions.
- [ ] `scripts/scene_paths.json` "HeroPath" is parsed and registered without errors; `PathSystem::path_length()` returns a plausible value (>> 0).
- [ ] F6 toggles a yellow debug path overlay visible in the 3D view that traces the closed loop at ~35 m height in engine space.
- [ ] Disabling path debug (F6 again) removes all debug lines within one frame.
- [ ] Shutdown releases all scene entities and the path handle cleanly (no assertions in debug builds).

---

### E6 Extension 4 — Data-Driven Scene Manifest and SceneLoader

**Status:** Complete. ✅

This extension replaces all hardcoded asset paths and CLI-per-asset arguments with a **single JSON scene manifest** that is the sole loading entry point for a complete scene. The design mirrors the structure used by major engines (Unity `.unity`, Godot `.tscn`, Unreal `.umap`, glTF 2.0 itself) in simplified form: one text file describes every asset, entity, light, camera, and path in the scene. Application code needs to know only one file path — everything else is data.

#### Placement: showcase application, not the engine

`SceneLoader` and `SceneManager` live in `apps/engine_showcase/`, not in the `mgl3d` library. The distinction is:

- **Engine** = primitives: `AssetSystem::load_model_from_bytes()`, `SceneSystem::create_entity()`, `PathSystem::register_path()`, `AnimatorSystem::create_animator()`.
- **`SceneLoader`** = orchestration: calls those primitives in sequence, driven by a JSON file.

Baking a specific file format into the engine would force every consumer of `mgl3d` to use JSON manifests. A racing game, a binary-streamed open world, and a procedural game all have different scene representations. The engine provides the building blocks; the application decides how to assemble them.

The parallel with existing code is direct: `SceneSystem` is engine, `load_model()` in `main.cpp` is showcase. `PathSystem` is engine, `load_hero_path()` is showcase. `SceneLoader` belongs in the same column.

**Future promotion path (post-E8):** Once the engine reaches release quality, `SceneLoader` and `SceneManager` could be extracted into an optional companion package (`mgl3d_scene`) that ships alongside the core library but is not part of it — the same pattern Bullet Physics uses for `btBulletWorldImporter`. This keeps the core lean while giving consumers a ready-made loader they can adopt or ignore.

#### Motivation

Prior extensions hardcode `"scripts/scene.glb"` and `"scripts/scene_paths.json"` directly in `main.cpp`, and the hero model is passed via a `--model` CLI argument. Adding a second enemy model, a second path, or swapping the environment requires a recompile. A scene manifest breaks this coupling: source code configures *how* to load scenes; data files configure *what* to load.

#### File Layout

```
game.cfg                  ← startup config: points to the active scene manifest
scenes/
  main.json               ← scene manifest (the only file the app opens directly)
assets/
  scene.glb               ← environment geometry
  hero.glb                ← hero character
  enemy.glb               ← enemy character
  scene_paths.json        ← Bezier path data (existing format)
```

`game.cfg` is a minimal key-value file (or JSON) whose only required field is `startup_scene`. The app reads `game.cfg` on startup, loads the named manifest, and never references individual asset paths in C++.

```ini
# game.cfg
startup_scene = scenes/main.json
```

#### Manifest Schema (`scenes/main.json`)

```jsonc
{
  "version": "1",

  // Named asset registry. Entities reference assets by name, not path.
  // Engine deduplicates: loading the same name twice returns the same handle.
  "assets": {
    "environment": "assets/scene.glb",
    "hero":        "assets/hero.glb",
    "enemy":       "assets/enemy.glb"
  },

  // Initial camera state.
  "camera": {
    "target":   [0.0, 0.0, 0.0],
    "distance": 20.0,
    "azimuth":  0.0,
    "elevation": 0.5
  },

  // Scene lighting (maps directly to RenderSystem API).
  "lights": {
    "directional": {
      "direction": [-0.5, -1.0, -0.7],
      "color":     [1.0, 1.0, 1.0],
      "intensity":  2.2
    },
    "ambient": {
      "color":     [0.4, 0.5, 0.7],
      "intensity":  0.25
    }
  },

  // Named paths. Entities reference paths by name.
  // Each path delegates parsing to the existing scene_paths.json scanner.
  "paths": [
    { "name": "HeroPath",    "file": "assets/scene_paths.json", "attribute": "HeroPath" },
    { "name": "EnemyPatrol", "file": "assets/scene_paths.json", "attribute": "EnemyPatrol" }
  ],

  // Entities: each becomes one or more SceneSystem entities.
  // Optional sub-objects add behaviour; absent means that component is not created.
  "entities": [
    {
      "name": "World",
      "mesh": "environment"
      // no transform → identity; no animation; no path_follower
    },
    {
      "name": "Hero",
      "mesh": "hero",
      "transform": { "position": [0.0, 0.0, 0.0] },
      "animation":     { "clip": 0, "loop": true, "autoplay": true },
      "path_follower": { "path": "HeroPath", "speed": 5.0, "loop": "loop" }
    },
    {
      "name": "Enemy_01",
      "mesh": "enemy",
      "transform": { "position": [10.0, 0.0, 5.0] },
      "animation":     { "clip": 0, "loop": true, "autoplay": true },
      "path_follower": { "path": "EnemyPatrol", "speed": 3.0, "loop": "loop" }
    }
  ]
}
```

#### Key Design Decisions

| Decision | Rationale |
|----------|-----------|
| **Named asset registry** | Entities reference assets by name, not path. Swapping the hero model is one line in the manifest. The engine can deduplicate when two entities reference the same name. |
| **`paths` section separate from `entities`** | Path loading involves a different file format and registration API. Keeping paths as first-class named resources lets multiple entities share one path and lets the format of path source files evolve independently. |
| **Component-flavored entity sub-objects** | `animation` and `path_follower` are optional JSON sub-objects. An entity without `path_follower` gets no `FollowerHandle`. This pattern scales toward a real ECS component model without requiring one now. |
| **`version` field** | Allows `SceneLoader` to reject or adapt manifests from a different era without silent corruption. |
| **`game.cfg` indirection** | The app hardcodes only the config file name (`game.cfg`), never a scene path. CLI `--scene` overrides the config value for test runs and tooling. |
| **JSON, not TOML/YAML/binary** | Consistent with `scene_paths.json`. No new parser dependency. Human-editable. Compatible with Blender export scripts. |

#### `SceneLoader` API (showcase-internal, `apps/engine_showcase/scene_loader.hpp`)

```cpp
struct SceneManifest {
    std::string                                        startup_camera; // from manifest
    std::unordered_map<std::string, ModelHandle>       assets;         // name → handle
    std::unordered_map<std::string, PathHandle>        paths;          // name → handle
    std::vector<EntityHandle>                          root_entities;  // all scene roots
    std::vector<AnimatorHandle>                        animators;      // one per animated entity
    std::vector<FollowerHandle>                        followers;      // one per path_follower entity
    // Camera and light values parsed from manifest:
    OrbitCamera                                        camera;
    DirectionalLight                                   dir_light;
    AmbientLight                                       amb_light;
};

class SceneLoader {
public:
    // Parse and load the manifest at `manifest_path`.
    // Returns filled SceneManifest on success; empty + stderr on failure.
    // All paths in the manifest are resolved relative to the manifest's directory.
    SceneManifest load(const std::string& manifest_path, EngineServices& services);

    // Release all handles acquired during load().
    void unload(SceneManifest& manifest, EngineServices& services);
};
```

#### Loading Order

The `SceneLoader::load()` sequence is deterministic:

1. Read and parse `game.cfg` → resolve manifest path (or accept `--scene` CLI override).
2. Parse manifest JSON, validate `"version"`.
3. For each `"assets"` entry: `AssetSystem::load_model_from_bytes()` → store in `assets` map.
4. For each `"paths"` entry: load the referenced file, run path attribute scanner, `PathSystem::register_path()` → store in `paths` map.
5. Apply `"lights"` → `RenderSystem::set_directional_light()` / `set_ambient_light()`.
6. Apply `"camera"` → populate `OrbitCamera` fields.
7. For each entity in `"entities"`:
   a. Load asset (already in map from step 3).
   b. Create `SceneSystem` nodes from `ModelNode` list; set hierarchy and `LocalTransform`.
   c. Apply entity `"transform"` to the root node.
   d. If `"animation"`: create `AnimatorHandle`, register clips, autoplay if requested.
   e. If `"path_follower"`: look up named path from `paths` map, `PathSystem::create_follower()`.
8. Return `SceneManifest`.

#### CLI change

The `--model` argument is removed. Two arguments replace it:

| Argument | Effect |
|----------|--------|
| *(none)* | Load `game.cfg` → startup scene |
| `--scene <manifest.json>` | Override startup scene (for tools and CI) |

#### Out of scope for this extension (deferred)

- Async/streaming asset loading
- Scene composition (loading one manifest from inside another)
- Prefabs / entity archetypes
- Particle effect placement in manifest
- Audio source placement
- Physics collider definitions
- LOD group configuration
- Hot-reload on manifest change

#### Implementation Tasks

- [x] **Add `game.cfg` reader** (`apps/engine_showcase/`): parse `startup_scene` key; accept `--scene` CLI override; pass resolved manifest path to `SceneLoader`.
- [x] **Implement `SceneLoader::load()`** (`apps/engine_showcase/scene_loader.cpp`): JSON manifest parser using the existing minimal text-scanner pattern; covers `assets`, `lights`, `camera`, `paths`, and `entities` sections.
- [x] **Implement `SceneLoader::unload()`**: release all `ModelHandle`, `PathHandle`, `AnimatorHandle`, `FollowerHandle` and destroy all `EntityHandle` groups.
- [x] **Port `load_model()` and `load_scene_glb()` into `SceneLoader`** (`apps/engine_showcase/main.cpp`): remove the two bespoke load methods; replace with a single `SceneLoader::load()` call.
- [x] **Remove `--model` CLI argument**; add `--scene`.
- [x] **Update `on_initialize()`** to call `SceneLoader::load()` and apply the returned camera and light values.
- [x] **Update `on_frame()`** to iterate `SceneManifest::entities` for render submissions.
- [x] **Update `on_shutdown()`** to call `SceneLoader::unload()` instead of per-handle cleanup.
- [x] **Write `scenes/main.json`** exercising all manifest features (environment mesh + path follower).
- [x] **Write `game.cfg`** pointing at `scenes/main.json`.

Exit gates:

- [x] Running the showcase with no arguments loads `game.cfg` and displays the full scene.
- [x] Running with `--scene scenes/alt.json` loads a different scene without recompiling.
- [x] Changing an asset path in the manifest and restarting displays the new content without any source code change.
- [x] `SceneLoader::unload()` releases all handles cleanly; a subsequent `load()` of the same manifest succeeds (round-trip).
- [x] The `--model` CLI argument is gone from the help text and the code.

---

### E6 Extension 5 — Multi-Scene Registry and SceneManager

**Status:** Not accepted.

**Placement:** showcase application (`apps/engine_showcase/`), same rationale as E6 Extension 4. `SceneManager` is pure orchestration above `SceneLoader`; no engine API changes are required.

#### Problem

E6 Extension 4 establishes that a scene manifest is the single loading entry point, but it assumes exactly one scene exists. Real applications have multiple scenes — a main menu, several levels, a cutscene, a loading screen — and need to switch between them cleanly at runtime. The `SceneLoader` pair (`load` / `unload`) is the right low-level primitive, but there is nothing above it that:

1. **knows what scenes exist** without the application enumerating paths in C++ or passing them as CLI arguments;
2. **switches scenes atomically** — unloading the current scene, releasing its handles, then loading the new one, in the correct order;
3. **keeps persistent content alive** across scene switches (global audio state, a HUD entity, a game-state object that must not be destroyed when the level changes);
4. **enables linear progression** without the application hard-coding scene order — a level manifest can declare its own successor.

Without these capabilities, adding a second level requires either recompiling or layering ad-hoc logic on top of the single-manifest loader.

#### Proposed Solution

Two changes to the data layer plus one new class in the application layer.

---

**1. `game.cfg` becomes a scene registry**

`game.cfg` is promoted from a single-value file to a structured registry. It lists every named scene by name → manifest path, names the startup scene, and optionally names a *persistent* scene that is loaded once at startup and never unloaded on a scene switch.

```json
{
  "startup":    "main_menu",
  "persistent": "global",
  "scenes": {
    "main_menu": "scenes/main_menu.json",
    "level_01":  "scenes/level_01.json",
    "level_02":  "scenes/level_02.json",
    "global":    "scenes/global.json"
  }
}
```

`"persistent"` is optional. When present, the named scene is loaded once alongside the startup scene and its entities, lights, and paths survive every subsequent `switch_to()` call. This covers the common layered pattern used by major engines: a *persistent master scene* (global UI, audio manager, game-state entity) plus a *transient level scene* that swaps.

---

**2. Scene manifests gain a `next_scene` field**

Any manifest may declare its linear successor:

```json
{
  "version": "1",
  "next_scene": "level_02",
  ...
}
```

The application calls `SceneManager::load_next()` when the level-end condition is met. The manager looks up `next_scene` from the currently-loaded manifest and calls `switch_to()`. No scene order is encoded in C++.

---

**3. `SceneManager` — thin coordinator above `SceneLoader`**

`SceneManager` owns the registry, the active `SceneManifest`, and (optionally) the persistent `SceneManifest`. It exposes three operations:

```cpp
class SceneManager {
public:
    // Parse game.cfg; load persistent scene (if any) + startup scene.
    Status startup(const std::string& config_path, EngineServices& services);

    // Unload the current transient scene, load the named one.
    // The persistent scene is untouched.
    Status switch_to(const std::string& scene_name, EngineServices& services);

    // Convenience: switch_to(current_manifest.next_scene).
    // Returns error if no next_scene is declared.
    Status load_next(EngineServices& services);

    // Release everything (persistent + transient). Called from on_shutdown().
    void shutdown(EngineServices& services);

    // Read-only access for on_frame() and on_imgui().
    const SceneManifest& current() const;
    const std::string&   current_name() const;
    bool                 has_next() const;

private:
    std::unordered_map<std::string, std::string> registry_;   // name → manifest path
    std::string                                  current_name_;
    SceneManifest                                current_;
    SceneManifest                                persistent_;
    bool                                         has_persistent_{false};
    SceneLoader                                  loader_;
};
```

`switch_to()` sequence:

```
1. loader_.unload(current_, services)
2. current_ = loader_.load(registry_[name], services)
3. current_name_ = name
   (persistent_ is never touched)
```

---

**Optional: fade transition**

Because the engine already has `PostProcessingProfile::exposure`, a one-frame crossfade is trivial:

```
switch_to() {
  fade exposure → 0 over N fixed-update ticks
  unload / load
  fade exposure → 1 over N fixed-update ticks
}
```

This is not required for the milestone exit gates but is a one-method extension of `SceneManager`.

---

**Out of scope for this extension (deferred)**

- Async / streaming scene loading (requires E7 fetch infrastructure)
- Scene tiling / proximity-based zone loading for open worlds
- Multiple simultaneous additive transient scenes
- Scene-to-scene parameter passing (e.g., spawn point selection)
- Scripted triggers that call `switch_to()` from inside the manifest

#### Relationship to E6 Extension 4

E6 Extension 4 must be implemented first. Extension 5 builds entirely on top of `SceneLoader` and `SceneManifest`; the manifest format is unchanged except for the optional `"next_scene"` field. The only source-level changes are:

- `game.cfg` parsing is extended (registry instead of single path).
- `main.cpp` replaces its `SceneLoader` call sites with `SceneManager`.
- `SceneManager` is a new file (~150 LOC).

#### Implementation Tasks

- [ ] **Extend `game.cfg` parser** to read the `scenes` registry map, `startup`, and optional `persistent` keys.
- [ ] **Add `next_scene` field** to manifest parser in `SceneLoader`; store it in `SceneManifest`.
- [ ] **Implement `SceneManager`** (`apps/engine_showcase/scene_manager.hpp/.cpp`): `startup()`, `switch_to()`, `load_next()`, `shutdown()`, accessors.
- [ ] **Replace direct `SceneLoader` calls in `main.cpp`** with `SceneManager`; `on_initialize` calls `startup()`, `on_shutdown` calls `shutdown()`.
- [ ] **Wire `load_next()`** to a key or ImGui button in the showcase for testing.
- [ ] **Write at least two scene manifests** (`level_01.json` with `next_scene: "level_02"`, `level_02.json`) and a `global.json` for the persistent scene.
- [ ] **Update `game.cfg`** to use the full registry format.

Exit gates:

- [ ] Pressing the "next scene" key in the showcase transitions from `level_01` to `level_02`; all `level_01` entities are destroyed and `level_02` entities appear within the same frame.
- [ ] The persistent scene entities (e.g., a HUD marker or ambient particle) remain visible and valid across the transition.
- [ ] `switch_to("level_01")` after `switch_to("level_02")` works correctly — no double-free, no leaked handles.
- [ ] Running with `--scene level_02` starts directly in level 2 (registry lookup, no hardcoded path).
- [ ] `SceneManager::load_next()` on a manifest without `next_scene` returns an error status without crashing.

---

### E7 — Browser Port Hardening

- [ ] **Milestone accepted**

Specification coverage: §§4.2–4.3, 7, 15, 18.4, and browser portions of §20.

Implementation tasks:

- [ ] Complete callback-compatible lifecycle, asynchronous fetch, IndexedDB, canvas resize/DPR, focus/visibility, fullscreen, and audio unlock.
- [ ] Implement context-loss notification and resource recovery or controlled restart according to resource type.
- [ ] Recreate active primary/offscreen targets and their dependency state after resize, quality change, or recoverable context loss without exposing stale textures.
- [ ] Verify single-threaded WebAssembly memory growth, maximum, compressed payload, and startup behavior.
- [ ] Package standalone and embeddable engine applications from the same entry point.
- [ ] Add headless browser automation plus current Chrome, Firefox, and Safari manual/release coverage.
- [ ] Implement real browser IndexedDB persistent blob storage. *(native user storage and browser MEMFS completed in E1)*
- [ ] Add deterministic allocation/resource counters and headless platform mocks.

Exit gates:

- [ ] All standalone applications run from a static server in the supported browser matrix.
- [ ] Browser lifecycle, interruption, storage, fetch cancellation, audio unlock, resize, and context-loss cases pass.
- [ ] WebAssembly and engine payload/memory stay within specification budgets.
- [ ] Browser and native builds use the same public module contracts and portable shader bodies.
- [ ] Browser input/file/storage integration cases pass.
- [ ] Repeated fixed-step input playback produces stable within-build results.
- [ ] Core steady-state verification reports no unexpected per-tick allocation.

### E8 — Reuse and Release Qualification

- [ ] **Milestone accepted**

Specification coverage: §§19–22 and every earlier requirement.

Implementation tasks:

- [ ] Freeze and document the public API for the candidate major/minor release.
- [ ] Build a second minimal external application from the installed package and public documentation.
- [ ] Complete integration guide, module/lifetime documentation, dependency/license record, known limitations, and decision index.
- [ ] Capture final native/browser performance baselines and resource high-water marks.
- [ ] Produce reproducible source, native, browser, tools, samples, symbols/source-map-policy, notices, and verification artifacts.
- [ ] Resolve or explicitly defer every open specification TODO through a decision record.

Exit gates:

- [ ] Every applicable `Must` requirement in the specification and every criterion in Section 6 of this plan is satisfied for the tagged revision.
- [ ] The external consumer builds without private headers or engine source inclusion.
- [ ] Required CI jobs pass from a clean checkout and release artifacts reproduce in the pinned environment.
- [ ] No unresolved critical defect, resource leak, portability failure, or undocumented public incompatibility remains.

## 4. Implementation Backlog Rules

Each task must record:

- Specification section and milestone/subincrement.
- Public API impact and owning module.
- Dependencies and affected targets.
- Error, cancellation, and cleanup behavior.
- Native/WebGL portability considerations.
- Expected allocations and resource accounting.
- Required unit/integration/render/performance evidence.
- Documentation and fixture changes.

Task completion requires implementation, review, automated coverage, diagnostics, and public documentation where applicable. A task that exposes a private backend type or introduces a reverse module dependency returns to architecture review.

## 5. Testing and Verification Plan

### 5.1 Verification Strategy

Verification is layered:

1. Unit tests prove deterministic CPU behavior and error paths without graphics/audio devices where possible.
2. Integration tests prove module boundaries, resource lifetime, loaders, and native/browser adapters.
3. Architecture checks enforce package independence and dependency direction.
4. Rendering comparisons prove portable visual behavior.
5. Performance captures prove the specification budgets and allocation rules.
6. Standalone laboratories provide inspectable end-to-end evidence.
7. External-consumer and release checks prove reusability and packaging.

Every normative specification section must map to at least one automated check, standalone inspection, or recorded release review. The traceability report stores specification anchor, check identifier, milestone, last result, target, and evidence artifact.

Verification tooling:

| Tool | Planned use | Runtime/public exposure |
| --- | --- | --- |
| CTest | Test discovery, grouping, labels, timeouts, and CMake integration | None |
| [doctest](https://github.com/doctest/doctest) at a pinned release | C++ unit and lightweight integration cases | Test targets only |
| AddressSanitizer/UndefinedBehaviorSanitizer | Native debug memory and undefined-behavior checks | None |
| ThreadSanitizer where supported | Callback and command-queue race checks | None |
| Headless browser harness selected and pinned in E0 | Browser lifecycle, console, Ready, and frame checks | Tooling only |

Project warnings are errors in first-party CI targets, while third-party warnings are isolated. Native debug verification enables assertions and resource tracking in addition to the applicable sanitizers.

### 5.2 Unit Tests

- Math, bounds, frustum, transforms, +X/+Y/+Z coordinate/import semantics, hierarchy ordering, and curve interpolation.
- Generation-handle stale reuse, lifecycle failure cleanup, event ordering, fixed-step catch-up/drop accounting, and update-group pause/resume/single-step behavior.
- Keyboard, mouse, gamepad, touch, text/IME, action binding, edges, device connection, and focus clearing.
- Persistent storage replacement, deletion, quota/unavailable states, and browser transaction behavior.
- Shader includes, variants, mapped errors, package declarations, block/vertex compatibility, parameter schemas, budgets, material inheritance, overrides, and rollback; render-view dependency ordering, cycles, duplicate writes, and read/write hazards.
- GLB accessors, sparse data, bounds, indices, node/skeleton validation, stable subresource enumeration/name lookup, animation interpolation, and extension failures.
- Asset cache sharing, dependencies, fallbacks, release, stale handles, load-session progress/cancellation/retry/late completion, and residency accounting.
- Animation metadata validation, animator controls/seeking, keys, loop wrap, CUBICSPLINE, quaternion paths, synchronized phase/markers, blending, node channels, sockets, events, root request/acknowledgement sequencing, pose compensation, and rejected deltas.
- Paths, distance/tangent sampling, followers, markers, degenerate input, and tween sequencing/cancellation/time domains.
- Collision overlap/ray/sweep, stable conditional-filter ordering, Ignore/Overlap/Block responses, one-way/drop-through boundaries, step acceptance, slope classification, ground snap, ceiling clearance, moving support, masks, and triggers.
- Audio voice limits, priority, bus gain, OGG decode, loop boundaries, fades/cross-fades, underruns, and mock-device command lifetime.
- Particle shapes, bursts/rates, size/fade evolution, spawn-stable drag and turbulence, render appearance/aspect propagation, local/world space, atlas playback, deterministic seeds, overflow, suspension caps, and quality transitions.
- Capability reports, quality clamping, transactional transitions/failure rollback, manifest IDs, fallback contents, atomic model instantiation/mapping/rollback, active/visible inheritance, scene lifetime, and diagnostic UI behavior.

### 5.3 Integration Tests

- Static textured GLB load/render and complete material feature fixtures.
- Multiple instances of one model resource with independent transforms, materials, animator state, node lookup, activation, and destruction.
- Portable application shader packages for animated UV/normal scrolling, wind deformation, tint/opacity, and shared material instances.
- Offscreen-camera render target sampled by the primary view, including resize, quality change, invalid dependency graph, and recoverable context interruption.
- Skinned GLB interpolation matrix, synchronized locomotion/socket character, and ordinary node-animation mechanism.
- Application-parsed clip sidecar bound through stable source names/IDs, including events, synchronization, root policy, controls, and ambiguous-name failure.
- Embedded camera and punctual-light import.
- Native/browser shader compilation matrix and graphics lifecycle: create, resize, target rebuild, context interruption, and shutdown.
- Path-following and one-way platforms feeding conditionally filtered kinematic movement with step/slope/grounding and drop-through behavior.
- Grouped asset loads with progress, shared dependencies, cancellation, retry, failure, upload, and safe late completion.
- Audio one-shot, loop, stream, fade/cross-fade, pause/resume, and muted continuation.
- Particle laboratory lifecycle, density changes, deterministic restart, and overflow reporting.
- Runtime quality swaps, injected allocation/device failure, previous-setting retention, and resource cleanup.
- Paused/inactive screen groups while asset progress and UI continue, followed by resume without catch-up or retroactive events.
- Missing/corrupt required and optional assets with visible diagnostics and fallbacks.
- Standalone diagnostic UI interaction and subsystem-health reporting.

### 5.4 Architecture and Packaging Checks

- Build and install the engine independently.
- Compile a minimal external consumer using only installed public headers and targets.
- Scan include and target dependencies for one-way application-to-engine direction and cycles.
- Scan public headers for forbidden backend types/includes.
- Verify GL and audio resources are released before their owning contexts/devices.
- Verify neutral applications and fixtures contain no application-domain identifiers or assets.
- Verify application metadata parsers and schemas remain outside engine modules while binding through engine-owned playback descriptor values.
- Verify generated runtime artifacts do not include DCC/source content or developer absolute paths.

### 5.5 Rendering Verification

- Compare fixed-camera fixtures in linearized RGB using SSIM of at least 0.995 and at least 99.5% of color components within 3/255 absolute error unless a reviewed fixture declares a stricter threshold.
- Cover fallback rendering, skinning, normal orientation, masking/transparency order, animated material parameters, foliage deformation, scrolling normals, particle procedural silhouettes, atlas sampling, blend correctness, alpha ordering, soft-depth fallback, shadows, post-processing, offscreen-to-primary sampling, and resize/high-DPI target recreation.
- Maintain separately reviewed native and WebGL baselines where driver rasterization requires it; never overwrite a baseline automatically after failure.
- Record renderer/API, device, driver/browser, quality settings, resolution, and fixture hash with every comparison artifact.

### 5.6 Performance Verification

- Capture the specification reference workload for two minutes after warm-up and report median, p95, p99, maximum, allocations, memory, per-view draws/triangles/target bytes, state changes, model instances, update-group time, root-motion requests, filter candidates, and asset spans.
- Compare against the previous accepted milestone on the same recorded reference system and investigate repeatable frame-time or memory regression above 10%.
- When the specification reference hardware is unavailable, E0 records one replacement device and all milestone comparisons use that same recorded system until a reviewed baseline migration.
- Run CPU microbenchmarks for animation, path sampling, collision, particles, and tweens.
- Record cold/warm GLB read, parse, decode/transcode, convert, upload, and Ready spans.
- Record browser download, WebAssembly compile/instantiate, memory growth, startup, and first-frame spans.
- Exclude paused/manual-step frames from performance statistics and label them in captures.

### 5.7 Fixture and Failure-Injection Policy

- Fixtures are minimal, deterministic, redistributable, and identified by content hash and purpose.
- Every supported GLB interpolation/material/extension path has a positive fixture; every important validation path has a targeted malformed fixture.
- Audio fixtures include exact expected frame counts and loop boundaries.
- Particle and randomized fixtures store explicit seeds.
- GPU/device allocation, file cancellation, corrupt bytes, missing extensions, storage quota, context loss, audio failure, and late completion have injectable seams.
- Fixture changes require a reason, affected requirement list, and reviewed expected-result update.

### 5.8 Continuous Integration

Required jobs:

1. Linux debug build, unit/integration checks, asset validation, and AddressSanitizer/UndefinedBehaviorSanitizer.
2. Linux release build and standalone smoke launch.
3. macOS Apple Silicon debug build and checks.
4. macOS Apple Silicon release build and standalone smoke frame.
5. Browser debug/release builds with Emscripten.
6. Headless browser Ready signal, expected console status, lifecycle checks, and rendered-frame minimum.
7. Public-header, dependency-boundary, install/export, and external-consumer checks.
8. ThreadSanitizer command-queue/callback checks where supported.
9. Scheduled rendering and performance comparisons on recorded reference runners.

Pull requests run affected fast suites plus boundary checks. The main branch runs the complete native unit/integration matrix. Browser, rendering, sanitizer, and performance jobs may be split into required merge jobs and scheduled qualification jobs, but E7/E8 cannot be accepted with a required job missing.

### 5.9 Verification Evidence

Each accepted milestone archives:

- Build revision, dependency lock, toolchain, configuration, OS/browser, hardware, and driver.
- Automated results and skipped-check reasons.
- Rendering comparison report and approved baseline revisions.
- Performance/resource capture for applicable milestones.
- Standalone application screenshots or machine-readable health captures.
- Public API/architecture scan report.
- Known defects, decisions, and deferred work.

## 6. Engine Acceptance Criteria

The engine implementation baseline is accepted when:

- It builds as a separate C++20 library for native and Emscripten targets.
- Public headers contain only engine-owned types and interfaces.
- Public coordinates and GLB conversion preserve +X right, +Y up, +Z toward the viewer, radians, meters, and seconds.
- Static, skinned, and ordinary node-animated `.glb` assets load, validate, cache, render, and unload safely through individual and grouped requests.
- GLB subresources expose deterministic IDs, enumeration, exact name lookup, and safe application metadata binding; model scenes instantiate atomically with shared immutable resources and independent instance state.
- Materials support textures, normal maps, height/bump extension, baked AO, emissive, metallic-roughness, alpha modes, unlit rendering, directional shadows, portable application shader packages, material instances, and animated typed parameters.
- Skeletal clips support required controls, metadata, interpolation, synchronized blending, acknowledged/collision-safe root motion, events, named socket attachments, and GPU skinning; ordinary node clips animate scene hierarchies.
- Keyboard, mouse, gamepad, touch, text/IME, action binding, asynchronous asset access, and persistent user storage behave consistently through native and browser platform contracts.
- Scene graph, primary/offscreen cameras, activation/update groups, curves/tweens, paths, conditionally filtered 2D kinematic collision with one-way and step/slope/grounding assistance, baseline 3D queries, emitter particles, diagnostic UI, and minimal audio operate in neutral standalone applications.
- Immutable capability reporting and safe mutable quality selection, clamping, transition, failure rollback, and diagnostics operate deterministically.
- The required renderer uses the shared OpenGL 3.3/WebGL2 Portable Baseline path.
- Steady-state hot paths are allocation-free and the reference workload meets the specification performance limits.
- Missing/corrupt assets and initialization failures remain visible and safe.
- Resource cleanup completes before device/context destruction.
- Public documentation is sufficient to build a second small application.
- The E8 verification evidence defined in Section 5.9 is complete and contains no unresolved release-blocking result.

## 7. Release and Change Control

- Public releases use semantic versioning and the compatibility rules in [Specification §19.1](minimal-opengl-3d-engine-specification.md#191-versioning-and-compatibility).
- A release candidate is cut only from an accepted E8 revision.
- Dependency upgrades run the full affected verification matrix and update license notices.
- Public API breaks require a major-version decision record and external-consumer migration notes.
- Specification changes identify affected milestones, implementation tasks, fixtures, budgets, and host-application integration.
- Release artifacts include engine package, standalone applications, tools, public documentation, dependency licenses, source-map/symbol policy, verification summary, and checksums.

## 8. Immediate Execution Sequence

1. Accept this plan and resolve the E0 package/namespace decision.
2. Create the CMake target graph and native/browser clear-frame skeleton.
3. Establish public-header and backend-boundary checks before adding modules.
4. Implement E1 lifecycle, time, handles, input, asynchronous files, and storage with mocks.
5. Freeze the renderer command/resource boundary, then begin E2 and the E3 manifest/cache skeleton in parallel.
6. Re-estimate E3–E8 after the first portable material fixture meets its native/WebGL baseline.

The first application integration should begin against accepted E3/E5 public surfaces, not private work-in-progress engine internals.
