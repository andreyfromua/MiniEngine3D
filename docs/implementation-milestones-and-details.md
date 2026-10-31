# MiniEngine3D — Implementation Milestones & Low-Level Notes

Companion to [minimal-opengl-3d-engine-architecture-and-implementation-plan.md](minimal-opengl-3d-engine-architecture-and-implementation-plan.md).
This file holds the granular milestone backlog and the finer,
"better-to-have" implementation details that are intentionally kept out of the
high-level architecture document.

**Status legend:** ✅ done · 🟡 partial / in progress · ⬜ planned

---

## 1. Milestones

| ID | Milestone | Status |
| --- | --- | --- |
| **E0** | Toolchain & portability skeleton (CMake, native + Emscripten targets, package/namespace, CI scaffolding) | ✅ |
| **E1** | Core & platform (math/values, status codes, logging, generation handles, timing, window/context/input/file/storage adapters, fixed-step clock, update groups) | ✅ |
| **E2** | Renderer & materials (portable baseline, RAII GL wrappers + deferred deletion, shader preprocessing/variants, static meshes, cameras, depth, queues, culling) | ✅ |
| **E3** | Assets, load sessions, static GLB (cgltf adapter, subresource IDs/lookup, staged load pipeline, grouped/cancellable sessions) | ✅ |
| **E4** | Skeletal & node animation (data conversion/sampling, joint palette, animator controls, cross-fade, root motion, events, sockets) | ✅ |
| **E5** | Reusable runtime services (particles, audio, UI/diagnostics, paths, curves/tweens, 2D collision, quality coordination) | ✅ |
| **E6** | Interactive engine showcase application | ✅ |
| E6.1 | PBR textured rendering, animation fix, render-mode UI | ✅ |
| E6.2 | GPU skinning + scene-node integration | ✅ |
| E6.3 | Scene file loading, hero path import, debug path visualization | ✅ |
| E6.4 | Data-driven scene manifest + SceneLoader | ✅ |
| E6.5 | Multi-scene registry + runtime scene switching | ✅ |
| E6.x | Showcase feature layer (see §2) | ✅ |
| **E7** | New `platformer_playable_demo` app — single infinite-corridor scene, **WebGL2 / browser** target, built by reusing `engine_showcase` modules (`engine_showcase` itself stays native, unchanged) | 🟡 |
| **E8** | Reuse & release qualification (`platformer_playable_demo` doubles as the second-consumer-app evidence; install/export, acceptance) | 🟡 |

### E6 showcase feature layer (all ✅)

Named-by-name animation state machine (Idle / Run / Jump_High / RunningJump);
cross-fade smoothing of transitions; free X-axis hero locomotion with
turn-to-face; delta-based hero-follow camera; free-look (rotate-about-eye)
camera; explicit eye-position camera config; multi-spot + point lighting with
cone falloff and inverse-square attenuation; torch-fire flicker; glTF
`KHR_lights_punctual` adoption with candela normalization; config-driven fire +
smoke sources at spot lights with off-screen culling and budget scaling;
infinite-corridor segment tiling with negative-offset overlap; on-screen X/Y/Z
axis labels; wall-clock FPS diagnostics; arrow-key input isolation from the UI.

### E7 — `platformer_playable_demo`: single-scene WebGL2 browser app

Goal: a **new** standalone application, `apps/platformer_playable_demo`, that
runs *only* the infinite-corridor scene and is the project's **WebGL2 / browser**
target (also buildable native for development). It is assembled by **reusing**
`engine_showcase`'s gameplay modules — `engine_showcase` itself is **left exactly
as-is** (native, multi-scene, the feature laboratory). The browser/Emscripten
build scope is limited to this demo; `engine_showcase` remains native-only.

**Design contract (SoC · OOP · GoF · GRASP).** The demo is a thin composition
over reused parts, not a fork:

- **Reuse without duplication or editing the source app.** The cohesive
  `engine_showcase` gameplay modules (`HeroController`, `HeroLocomotionController`
  + sync strategies, `LightingController`, `ParticleFxController`,
  `CrateObstacleSystem`, `RenderSubmissionBuilder`, `SceneLoader`, debug drawer)
  are compiled into the demo target — ideally by first extracting them into a
  shared `showcase_gameplay` static library that *both* targets link. Extraction
  is additive and must not change `engine_showcase`'s behavior; if a module is
  entangled with showcase-only concerns (multi-scene registry, scene-switch UI),
  the demo supplies its own thin app-level replacement rather than editing the
  original.
- **GoF vocabulary.** *Facade* — a `PlatformerApp` composition root presenting one
  cohesive boot/update/shutdown surface over engine services + reused controllers.
  *Strategy* — a platform/presentation boundary selects native-vs-web behavior
  (input source, UI backend, asset source, main-loop driver) without inline
  `#ifdef` branching in gameplay code; reuses the existing locomotion and shadow
  strategies unchanged. *Adapter* — wrap GLFW and Emscripten HTML5 behind one
  window/input interface. *Factory / Builder* — assemble the fixed scene, the
  system set, and the platform backend bundle from validated config.
- **GRASP responsibilities.** *Controller* — the app owns the demo's use-case flow
  (boot → load corridor → run). *Creator* — the composition root creates the
  systems it aggregates and owns their lifetime. *Low Coupling / High Cohesion* —
  each concern stays in its own module behind a narrow interface. *Pure
  Fabrication* — the platform-abstraction layer is a non-domain seam introduced
  purely to decouple. *Indirection / Protected Variations* — that seam shields
  the app from native-vs-web backend differences so either can change in isolation.

**Already in place (engine-level foundation the demo inherits):**

- ✅ WebGL2 context creation via `emscripten_webgl_*` (`platform.cpp`).
- ✅ Browser frame pump via `emscripten_set_main_loop_arg` (`engine.cpp`).
- ✅ Async file I/O via `emscripten_fetch`; user storage via IndexedDB.
- ✅ GLES3 / WebGL2 shader variants (`#version 300 es`) across built-in shaders.
- ✅ Emscripten build primitives (static `mgl3d`, `.html` output, memory growth) —
  currently wired on `engine_showcase`; to be **moved/scoped to the new app** so
  `engine_showcase` stays a plain native target.

**Phase A — New app scaffold & reuse boundary.**

- ✅ Created `apps/platformer_playable_demo/` with its own CMake target and a thin
  composition root (`PlatformerApp`, the *Facade*). `engine_showcase` unmodified.
- ✅ Reuse boundary: the demo target compiles the reusable `engine_showcase`
  gameplay translation units directly (hero/locomotion, lighting, particles,
  crates, shurikens, scene loader, render-submission builder, GUI controller),
  replicating only the `MGL3D_SHOWCASE_IMGUI`/`CORETEXT` defines they need.
  (A shared `showcase_gameplay` library remains the tidier long-term option but
  would touch `engine_showcase`'s CMake, so it was deferred.)
- ✅ Fixed to the **single infinite-corridor scene**: no `game.cfg` registry and
  no scene-switch flow; the app loads exactly one manifest (a one-entry registry
  keeps the reused UI draw-context contract satisfied).
- 🟡 Emscripten CMake wiring now lives on the demo target; `engine_showcase`'s
  own (now-dormant) web block is left in place per the "leave as-is" constraint.

**Phase B — Platform/presentation abstraction (native vs web).**

- ✅ `IDemoFrontend` *Strategy* seam (UI/presentation) with a `make_demo_frontend`
  *Factory*; the composition root depends only on the interface.
- ✅ Native implementation: `ImGuiDemoFrontend` *Adapter* over the reused
  `ShowcaseGuiController` (GLFW + ImGui).
- 🟡 Web implementation: `NullDemoFrontend` (no panels, fixed defaults) is in
  place; full HTML5 input routing is the open Phase D item.

**Phase C — WebGL2 GL-feature parity (exercised by the demo).**

- ✅ Guarded desktop-only `glPolygonMode(GL_LINE/GL_FILL)` (wireframe) behind
  `!MGL3D_PLATFORM_WEB`; `glDrawBuffer`/`glReadBuffer` were already web-guarded in
  the shadow atlas.
- ✅ The web target **builds, links, and renders in a WebGL2 browser** (emsdk /
  Emscripten 6.0.3) — verified end-to-end in headless Chrome (SwiftShader): the
  corridor, ninja hero, torch spotlights, crates, and PBR lighting all draw.
  Toolchain/portability fixes to get the build green: relaxed the exact-match
  Emscripten version gate to a minimum floor; skipped the native-only SDK
  install/export set on the static wasm build; marked nlohmann/json includes
  `SYSTEM` (strict `-Werror` no longer fires inside it on newer clang); fixed two
  32-bit narrowing/unused-parameter warnings in the engine web paths
  (`file_service`, `storage`); reused engine_showcase TUs compile with `-Werror`
  relaxed (unmodified).
- ✅ Runtime WebGL2 fixes (these produced a black screen because desktop GL 3.3
  tolerates them but WebGL2/ANGLE does not): the package-shader compile path
  hardcoded `web=false`, so it emitted desktop `#version 330 core` — now
  web-aware; `sampler2DArray` needs an explicit ES fragment precision (added to
  the web prologue); and the `clear_frame_renderer` shaders had a blank line
  before `#version` (raw string opening with a newline), which aborted init —
  moved `#version` onto line 1. Also made `web/shell.html` a `LINK_DEPENDS` so
  shell edits actually relink the `.html`.
- ⬜ Verify the shadow subsystem on WebGL2: request a **stencil** buffer in the
  context attribs (stencil volumes) and confirm depth textures + the
  `TEXTURE_2D_ARRAY` depth atlas (shadow maps) are framebuffer-complete.
  (Needs the emsdk toolchain to build/verify.)
- ⬜ Reconcile the capability report to WebGL2 limits (sRGB, mip/anisotropy,
  texture size, joint/light caps) so quality presets clamp correctly.

**Phase D — Web boot, input, UI & assets.**

- ✅ Authored the demo's `web/shell.html`: `#canvas`, loading/error overlay,
  Emscripten `Module` wiring, arrow/space `preventDefault`, crash surface.
- ✅ Asset delivery: the GLB models were copied into the demo's own `assets/`
  dir, the manifest now references them relatively (`../assets/*.glb`), and both
  `scenes/` and `assets/` are staged via `--preload-file` into the MEMFS at their
  native paths — so the loader's synchronous `ifstream` reads resolve in-browser.
  The corridor is tracked; the modified Mixamo Ninja is excluded from Git and
  history. A fresh clone needs a locally supplied character following
  [the asset setup guide](../apps/platformer_playable_demo/assets/README.md).
  Browser bundle size depends on the supplied assets; Git-ignored files in the
  asset directory are still preloaded into local builds.
- ✅ Route Emscripten HTML5 keyboard/mouse/wheel into the immutable per-tick input
  snapshot: `platform.cpp` gains a web block that defines the `ev_*` forwarders
  (GLFW-constant-free) and registers `emscripten_set_{keydown,keyup,mouse*,wheel,
  focus}_callback`, translating DOM keyCodes → engine `KeyCode` (== GLFW; arrows/
  escape/F-keys remapped, letters/digits/space pass through) and DOM mouse buttons
  → engine order. **Verified interactive** in headless Chrome: driving ArrowRight
  runs the hero down the corridor into a crate. (`preventDefault` for arrows/space
  is in the shell.)
- ✅ Canvas resize + `devicePixelRatio` (HiDPI): `web_sync_canvas_size` sets the
  drawing buffer to CSS-size × dpr (dpr capped at 2 for fill-rate on dense mobile)
  and pushes it through `ev_framebuffer_size` → the app viewport; a window
  `resize` callback re-syncs on resize/orientation change. `PlatformerApp` no
  longer hardcodes 1280×720 so the platform-reported size wins. **Verified**: a
  420×840@2 portrait viewport renders at a true 840×1680 with correct (portrait)
  aspect — no more fixed-1280×720 stretch.
- ✅ Mobile touch: Emscripten touch callbacks map a bottom-screen virtual gamepad
  (◀ ▶ / throw / jump zones) to the same engine keys, multi-touch via a per-touch
  id→key map; the shell draws matching on-screen buttons (shown on coarse-pointer
  devices, never intercepting touches). **Verified**: a touch in the Right zone
  runs the hero. On-screen controls + HiDPI make the browser build playable on a
  phone.
- ✅ Web UI backend: the `NullDemoFrontend` path (no ImGui) is selected behind the
  Phase B Strategy; a richer web HUD is optional.

**Phase E — Robustness.**

- ⬜ WebGL context-loss recovery: handle `webglcontextlost` /
  `webglcontextrestored`, drop GPU resources through the deferred-deletion path,
  and recreate them on restore without tearing down engine state.
- ⬜ Audio on web: back the device with Web Audio behind an autoplay-unlock
  gesture, or fall back to graceful silence (audio is stubbed under
  `MGL3D_PLATFORM_WEB`).
- 🟡 Emscripten link flags set for a persistent interactive loop
  (`EXIT_RUNTIME=0`, `ALLOW_MEMORY_GROWTH`, `FETCH`); focus/keyboard-capture and
  `ASYNCIFY` tuning remain to validate under the toolchain.

**Phase F — Packaging, CI & verification.**

- ✅ Documented the build/serve workflow (`emcmake` + `emrun`/static server) and
  artifact layout in `apps/platformer_playable_demo/README.md`.
- ⬜ Add a CI job that configures and builds the demo's Emscripten target (link
  succeeds, artifact produced).
- ⬜ Browser verification pass: WebGL2 visual-parity checklist + a context-loss
  recovery run (satisfies the §4 "Browser" verification row).
- ✅ Regression guard: the demo builds and runs natively (loads the corridor,
  skinned hero, lights, crates, tiling), `engine_showcase` is unchanged and still
  runs, and the full 94-test suite passes.

---

## 2. Low-Level Notes ("better-to-have" details)

### Rendering & lighting
- HiDPI: the viewport is driven by the platform **framebuffer** size (not the
  logical window size), refreshed every frame.
- Spot/point lights are uploaded as uniform **arrays** capped at `kMaxSpotLights`
  (8). Point lights are encoded as a spot with `outer_cone = π` (cos = −1
  sentinel) so the shader's cone term collapses to 1.
- glTF candela → engine intensity divides by the **683 lm/W** luminous-efficacy
  constant; clamped to a sane ceiling.
- Torch flicker: value-noise intensity (two octaves) + cone-edge wobble sampled
  in the axis-perpendicular plane; global strength uniform (0 disables).
- **Frustum culling of static meshes** transforms local mesh bounds by the node's
  **full world matrix** (scale included), not just translation. **Skinned meshes
  are left with invalid bounds so the culler skips them** (bind-pose bounds do
  not track a deformed/root-motion mesh).
- Post profile defaults: tonemap on, exposure 1, FXAA on, bloom off, fog off.

### Animation
- **Never pause a skinned animator** — the joint palette is only computed while
  playing, so a paused animator falls back to rest pose and corrupts the mesh.
  Stationary heroes loop the Idle clip instead.
- Cross-fade durations in the showcase: locomotion ≈ 0.18 s, jump-in ≈ 0.08 s,
  jump-out/landing ≈ 0.22 s.
- Jump-completion detection ignores the transient **CrossFading** state and ends
  on clip completion (`normalized ≥ 0.999`).
- Clips are resolved by **authored name**, never by index (order differs per
  model).
- Hero locomotion and animation are synchronized by `HeroLocomotionController`,
  a Strategy-pattern owner for controlled-hero translation. The current failure
  mode it prevents is letting the path follower advance by fixed `dt` while the
  jump/run clips advance independently, which allows path motion during a jump
  with no relationship to takeoff, apex, landing, foot contacts, or clip phase.
- **Path-driven strategy:** measure the movement actually applied after
  path/collision/crate constraints, derive run playback speed from
  `actual_speed / authored_run_speed`, derive jump playback speed from physics
  flight time (`2 * jump_impulse / gravity`), and advance running-jump path
  distance from normalized jump phase plus achieved horizontal range.
- **Path-run/root-jump strategy:** keep root motion disabled for grounded
  idle/run so in-place run clips follow controller/path movement, then enable
  request-clamped root motion only while the hero is jumping. Jump gameplay
  displacement stays controller/path/physics owned, while authored root
  translation is acknowledged only where it matches same-direction movement
  accepted by the actor body. Recorded offsets that physics did not accept
  remain visible in the pose, but accepted displacement is removed from the root
  pose so it does not snap away after the clip ends. Jump-down consumes the
  authored root channel while scaling the actor body's vertical descent to the
  measured ledge height. Vertical jump height remains physics-owned. The jump
  clip plays at authored speed, and airborne facing uses the locked takeoff
  direction rather than per-frame root-delta sign. Request-clamped extraction
  preserves unconsumed selected-root pose rather than forcing identity, because
  imported skeletons may store coordinate-basis correction and action pose there.
- The animation panel exposes a runtime **Motion Sync** selector so the showcase
  can switch between `PathDrivenSyncStrategy` and `PathRunRootJumpSyncStrategy`
  without restarting the scene.

### Particles
- Fire = 4 layered emitters (core / body / outer mantle / embers); smoke = 2
  (dark soot / rising column); spark = 1 burst attached to a joint socket.
- Global **budget scale ≈ 0.6** applied to emission rate and max-particle caps.
- Off-screen sources **stop emitting** (not clear) beyond ~16 units from the
  camera focus, resume within ~12 (hysteresis); emitters die out gracefully.

### Infinite corridor (showcase)
- Two tile segments, recycled around the hero; the trailing segment jumps two
  tiles ahead while behind the camera (out of sight).
- Segment **step = measured bounds width − `segment_overlap`** (a "negative
  offset"); default overlap 0.275 to close the pillar-column seam gap.
- Embedded lights are **de-duplicated to one base set** (read from the first tile
  segment) and re-emitted as two X-offset copies each recycle; fire/smoke follow.

### Data-driven scene schema
- `game.cfg` — startup scene + named scene registry (resolved relative to the
  config's own directory).
- Scene manifest (JSON) fields: `camera` (`target`, `azimuth`/`elevation`/
  `distance` **or** explicit `position`), `lights` (directional + ambient),
  `particle_sources` (`at_spot_lights`, `fire`, `smoke`), `segment_overlap`,
  `assets`, and `entities` (with `mesh`, `transform`, `animation`,
  `player_controlled`, `movement: "x_axis"`, `tile: "x"`, `path_follower`).
- Manifest asset paths resolve relative to the manifest file.

---

## 3. Known Gaps & Candidate Next Steps

- **Point lights** are shaded through the spot path (functional); a dedicated
  point-light falloff/UI is optional. ⬜
- **Hero locomotion/animation sync validation** — the strategy-based controller
  and runtime UI switch are implemented; remaining work is asset validation and
  visual tuning for authored root-motion clips versus in-place clips. 🟡
- **Corridor mesh optimization** — an artifact-safe decimation of the
  over-tessellated castle mesh is pending (planar decimate broke UVs/normals at
  10°; needs a conservative angle or normal-preserving pass). ⬜
- **Blend-time / effect UI** — expose cross-fade duration and per-spot flicker as
  panel controls. ⬜
- **E7 — `platformer_playable_demo`** (a new single-scene WebGL2 browser app built
  by reusing `engine_showcase` modules; `engine_showcase` stays native and
  unchanged) and **E8 release qualification** remain the main outstanding
  milestones. The E7 work is broken into a phased, checkable plan under §1
  ("E7 — `platformer_playable_demo`"). ⬜

---

## 4. Verification & Release Approach (summary)

Testing is layered to match the architecture; simulation systems are verified
without a live GL context.

- **Unit** — math/values, handles, sampling, arc-length, collision primitives,
  particle pools, curve/tween evaluation. ✅
- **Integration** — asset load sessions, animator↔scene binding, path followers,
  scene manifest/registry loading, quality transitions. ✅
- **Architecture / packaging** — public headers compile without private paths;
  no backend types in public signatures; acyclic module graph; resource teardown
  before backend destruction. ✅ (build-enforced)
- **Rendering** — headless draw-path smoke plus in-app visual verification of PBR,
  lighting, particles, skinning, and scene switching. 🟡 (visual checks manual)
- **Performance** — frame-time / particle-budget spot checks in the showcase. 🟡
- **Browser** — WebGL2 parity and context-loss suites. ⬜ (with E7)

Acceptance criteria, CI gating, and release/change-control detail from the prior
plan remain recoverable from version-control history; they are tracked at the
milestone level here rather than reproduced in full.
