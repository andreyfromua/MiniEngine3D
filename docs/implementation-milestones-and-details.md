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
| **E7** | Browser port hardening (WebGL2 parity, context-loss recovery, input/DPI edge cases, packaging) | 🟡 |
| **E8** | Reuse & release qualification (second consumer app, install/export, acceptance evidence) | 🟡 |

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
- **E7 browser hardening** and **E8 release qualification** remain the main
  outstanding milestones. 🟡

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
