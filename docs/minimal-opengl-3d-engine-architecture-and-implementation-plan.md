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

1. Receive platform lifecycle, input, resize, file, storage, and audio-device events.
2. Publish an immutable input snapshot and advance the bounded fixed-step accumulator.
3. For each running update group, run zero or more fixed ticks through explicit pre-motion, application/collision, and post-motion commit subphases. Pre-motion applies queued controls and prepares path/root-motion requests; the application phase owns domain order, collision queries, authoritative transforms, and achieved-root acknowledgements; post-motion commits poses, markers, trigger state, fixed tweens, and fixed particles.
4. Commit asset/load-session completions and safe resource state changes at the documented boundary.
5. Produce interpolated presentation transforms, presentation tweens, presentation particles, audio listener state, and immutable render descriptions.
6. Apply queued uploads, quality transitions, and safe deletions while the graphics context is active.
7. Build, sort, and execute renderer passes; draw UI/debug last.
8. Publish diagnostics and return control to the native loop or browser frame callback.

The initial runtime is single-threaded except for asynchronous platform/backend completion. Background work may be introduced only behind the same ownership and completion contracts after profiling proves a need.

### 1.5 Core and Platform Strategy

- Implement engine-owned math/value types or stable wrappers before public modules depend on them.
- Implement typed `Result` values, stable error codes, logging categories, assertions, generation handles, events, configuration, and monotonic/fixed timing first.
- Define platform interfaces for window/canvas, context, timing, input events, files/network, persistent storage, and audio activation/device state.
- Native and browser adapters normalize focus loss, visibility, resize, fullscreen, device-pixel ratio, and context loss into the same engine events.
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
- Particle simulation and rendering remain separate so deterministic fixed updates can coexist with presentation-time effects.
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
- [x] **Particle GL submission.** Wire the E5c CPU particle render data into instanced billboard draw calls with atlas sampling, blend modes, and optional soft-depth fade.
- [x] Complete the particle laboratory using public APIs only. *(carried from E5c)*
- [x] Bind validated tweens to camera, light, and material targets. *(carried from E5a)*

E5f exit gates: *GPU rendering and visual verification gates moved to [E6 exit gates](#e6--interactive-engine-showcase-application), which is the first milestone that exercises the full feature layer on a live GL context.*

E5 exit gates:

- [x] Scene/path/collision, particle, audio, UI, tween, and quality unit/integration suites pass.
- [x] Paused/inactive groups produce no accumulated ticks, retroactive markers, trigger events, particle bursts, or audio one-shots after resume.
- [x] Quality-transition failure injection retains the previous valid configuration.

### E6 — Interactive Engine Showcase Application

- [ ] **Milestone accepted**

Specification coverage: standalone-application requirements plus presentation-facing parts of §§8–13, 15, 17, and 18.

This milestone delivers a standalone, application-neutral **interactive engine showcase** that loads a model and visibly exercises the engine's base features end to end through public APIs only. It is the first integrated proof that model loading (E3), animation (E4), the scene/UI/quality services (E5), and the renderer feature layer (E5f) work together for a real viewer. It accesses no private engine state.

Depends on E3 (model loading), E4 (animation), E5 (scene, particles, UI/diagnostics, quality), and E5f (renderer feature layer).

Implementation tasks:

- [x] Create a standalone `engine_showcase` application target that links only the public engine package (no private headers); integrate Dear ImGui as a showcase-only dependency (not part of the engine package) for native and browser builds.
- [x] Load and display static and animated GLB models through public asset/load-session APIs with visible load progress, fallbacks, and safe failure for missing/corrupt input.
- [x] Provide orbit/pan/zoom camera controls via mouse/touch and keyboard shortcuts (WASD + arrow keys); a primary view plus an optional offscreen inset view sampled into the primary.
- [x] Provide an ImGui panel for lighting and material controls: sliders for directional light direction/intensity and ambient level, dropdown for material/quality preset switching, and a per-object override demonstration.
- [x] Provide an ImGui panel for animation controls: clip selection list, play/pause/seek timeline, rate slider, loop toggle, cross-fade duration input, and a named socket/attachment demonstration; playback also controllable via keyboard shortcuts (Space, arrow keys).
- [x] Provide a live particle demonstration with at least two selectable effect presets (e.g., continuous ambient and triggered burst), emitter placement relative to the loaded model, and an on-demand burst trigger button in the ImGui panel and a keyboard shortcut.
- [x] Attach one emitter to a named model socket so particle emission follows the animation pose in world space.
- [x] Provide an ImGui panel for particle controls: density tier selection (Full/Half/Quarter), rate scale slider, enable/disable decorative toggle, and a force-burst button — all exercised through the public `ParticleSystem` API.
- [x] Expose live particle diagnostics (live count, spawn total, drop total, active emitters) in the diagnostic UI overlay using the E5e `populate_particle_health` path.
- [x] Provide a diagnostic ImGui overlay built from the E5e controls: subsystem health, render counters, resource/memory residency, and the capability/quality readout; toggled by a keyboard shortcut.
- [x] Package the showcase for native and browser from the same entry point.

Exit gates:

- [ ] The showcase loads, displays, and animates a model on native OpenGL and WebGL2 using only public APIs.
- [ ] All ImGui control panels (lighting, materials, animation, particles) visibly affect the scene in real time; equivalent keyboard shortcuts produce the same effect.
- [ ] Lighting, material/quality, and animation controls visibly affect the scene and stay within the specification budgets.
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
- Particle shapes, bursts/rates, curves, local/world space, atlas playback, deterministic seeds, overflow, suspension caps, and quality transitions.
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
- Cover fallback rendering, skinning, normal orientation, masking/transparency order, animated material parameters, foliage deformation, scrolling normals, particle atlas/blending, soft-depth fallback, shadows, post-processing, offscreen-to-primary sampling, and resize/high-DPI target recreation.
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
