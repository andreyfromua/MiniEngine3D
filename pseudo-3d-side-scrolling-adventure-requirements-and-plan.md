# Pseudo-3D Side-Scrolling Adventure Requirements and Implementation Plan

This document defines the product requirements, game systems, content pipeline, deployment plan, and game implementation milestones for a fast C++/OpenGL side-scrolling adventure that runs natively and in a browser.

The game is built on a small, fast, simple, portable, multi-purpose, and reusable 3D engine. The engine is a separate first-class deliverable governed by the [Minimal OpenGL 3D Engine Specification](minimal-opengl-3d-engine-specification.md); this game plan specifies how the project uses it without duplicating its design.

Related documents:

- [Minimal OpenGL 3D Engine Specification](minimal-opengl-3d-engine-specification.md) — authoritative engine capabilities, limits, and boundaries.
- [Engine Architecture and Implementation Plan](minimal-opengl-3d-engine-architecture-and-implementation-plan.md) — authoritative engine architecture realization, E0–E7 implementation milestones, acceptance criteria, testing, CI, and release evidence.
- [Main Character Full-Body Animation Pipeline](main-character-full-body-animation-pipeline.md) — authoritative hero modeling, rigging, animation, export, and validation workflow.

The engine foundation is implemented and validated before the complete game demo. Game work then advances from one integration screen to a five-screen playable jungle route. The player controls a full 3D hero moving through a mostly 2D world, while characters, props, hazards, pickups, and important foreground objects are rendered as 3D models.

## 0. Document Use and Planning Baseline

This document is the implementation baseline for the jungle demo. Engine requirements are binding through the linked engine specification; character-production requirements are binding through the linked character pipeline. A change to either contract must be recorded in the affected document or in a short architecture decision record.

Requirement language:

| Term | Meaning |
| --- | --- |
| **Must** | Required for the named milestone or final demo to be accepted |
| **Should** | Expected implementation; deviation requires a documented reason |
| **May** | Optional or explicitly deferrable work |

Project terms:

| Term | Definition |
| --- | --- |
| Engine foundation | Accepted engine implementation milestones E0–E5 in the engine architecture/implementation plan, proven without game code |
| Vertical slice | One representative jungle screen completed end to end in game milestone G3 |
| Game MVP/demo | The five-screen native and browser experience accepted at G6 |
| Native | macOS or Linux game build using the engine's desktop target |
| Web | Emscripten/WebAssembly game build using the engine's WebGL2 target, initially for desktop browsers |

Planning assumptions:

- Engineering estimates assume one experienced C++/graphics developer working full-time.
- Art estimates assume access to a 3D generalist/animator during hero and final-content milestones. One person doing engineering and all art needs a substantially longer schedule.
- The MVP is desktop-first. Mobile browsers, touch controls, gamepads, combat, save files, localization, and a general visual editor are deferred.
- Native and web builds use the same game rules, level data, logical asset IDs, and source assets; platform packaging and texture transcodes may differ.
- “Deterministic” means repeatable fixed-step game behavior within a build for the same inputs. Bit-identical results between CPU architectures are not required.
- Unknowns discovered during the vertical slice must be resolved before five-screen content production begins.

## 1. Project Vision

Build a vivid side-scrolling adventure with cinematic movement, expressive character animation, dense painted backgrounds, interactive 3D foreground elements, and atmospheric effects such as fog, rain shafts, floating pollen, water spray, volumetric-looking light beams, and animated foliage.

The game should feel like a handcrafted journey through connected locations. The player moves left and right, climbs, jumps, interacts with mechanisms, avoids hazards, and crosses one screen into the next. The camera remains side-oriented, but the rendered assets are real 3D meshes. The result is a 2.5D presentation: a 3D renderer, 3D actors, and 3D interactables constrained by a side-scrolling level layout.

## 2. Design Pillars

- Responsive cinematic movement: keyboard input feels immediate while animation remains smooth and natural.
- Clear side-scrolling readability: the route remains understandable even with rich 3D scenery.
- Vivid atmosphere: color scripting, parallax, foliage, mist, water, particles, and lighting distinguish every screen.
- Curated offline production: AI may assist references and first drafts, but shipped assets are reviewed, optimized, licensed, and deterministic.
- Reusable technical foundation: all reusable runtime behavior comes from the independently buildable engine defined in the [engine specification](minimal-opengl-3d-engine-specification.md); game code contains only project-specific rules and content.
- One portable game: native and browser releases share gameplay code, level data, logical assets, and engine-facing integration.

## 3. Target Platforms

The engine's compilers, graphics APIs, GLSL profiles, platform adapters, and WebGL portability rules are defined in [Engine Specification §4](minimal-opengl-3d-engine-specification.md#4-target-platforms-and-portability). This section defines the game's release support and validation matrix.

### 3.1 Native Desktop

Native desktop is the primary development target. The MVP must ship on macOS and Linux using the engine's native OpenGL target. Windows remains build-conscious but is not release-gating until a test machine and CI runner are available.

### 3.2 Browser

The browser release compiles the same game and engine-facing code to WebAssembly and WebGL2. It must be available as both a standalone static application and an embeddable responsive iframe. Packaging, focus, audio unlock, caching, and host-page behavior are specified in Section 17.

### 3.3 MVP Support Matrix

| Target | MVP support level | Required validation |
| --- | --- | --- |
| macOS 13 or newer, Apple Silicon | Primary native target | Debug/release; keyboard, audio, resize, fullscreen, and five-screen completion |
| Ubuntu 22.04 LTS or newer, x86-64 | Primary native target | Debug/release with Mesa and one vendor driver where available |
| Chrome/Chromium, current and previous stable desktop releases | Primary browser target | Standalone page and iframe embed |
| Firefox, current and previous stable desktop releases | Primary browser target | Standalone page and iframe embed |
| Safari, current and previous stable macOS releases | Compatibility browser target | Standalone/iframe, audio unlock, focus, and context recovery |
| Windows 10/11 | Build-conscious | No game-specific platform assumptions; validation when a machine is available |
| Mobile browsers | Out of scope | No touch UI, mobile memory budget, or performance promise |

The presentation reference is a responsive 16:9 canvas with a 1280×720 internal resolution. The game may request engine render scales of 1.0, 0.875, or 0.75 to maintain frame rate. UI uses CSS/display dimensions. Browser device-pixel ratio is capped at 1.5 by default and may reach 2.0 only in a measured high-quality profile.

## 4. Demo Scope

The first playable demo contains one short jungle level built from sequential screens.

The demo must include:

- One controllable hero with smooth locomotion and interaction animation.
- Five connected jungle screens.
- Background art, middle-ground 3D props, and interactive foreground objects.
- Keyboard controls.
- A camera that follows the hero horizontally and transitions between screens.
- At least one climbable surface, one jump challenge, one simple mechanism, one pickup, one static fail-volume hazard, one timed moving hazard, and one level exit.
- Ambient animation: leaves, vines, water, insects or particles, mist, and light movement.
- Native desktop build and browser build.

The demo does not need:

- Full combat system.
- Inventory.
- Save/load.
- Multiple playable characters.
- Full game economy.
- Network features.

## 5. Gameplay Requirements

### 5.1 Movement

The hero moves on a 2D gameplay plane while the visual model remains 3D.

Required movement states:

- Idle.
- Walk.
- Run.
- Start movement.
- Stop movement.
- Turn around.
- Jump.
- Fall.
- Land.
- Crouch.
- Climb.
- Hang from ledge.
- Pull up from ledge.
- Interact.
- Pickup.
- Hurt or fail state.

Movement should use a kinematic character controller rather than full rigid-body physics. The controller owns position, velocity, gravity, collision resolution, step offsets, ledge detection, and movement state transitions.

### 5.2 Input

Keyboard controls for the MVP:

| Action | Key |
| --- | --- |
| Move left | A or Left Arrow |
| Move right | D or Right Arrow |
| Jump | Space |
| Crouch | S or Down Arrow |
| Interact | E |
| Run modifier | Left Shift |
| Pause | Escape |
| Debug overlay | F3 |

Input must be buffered for short windows, for example jump buffering and ledge interaction buffering, so movement feels responsive even when animation is cinematic.

### 5.3 Interaction

Interactable objects are 3D models with 2D gameplay volumes. Each interactable has:

- Visual mesh.
- Collision or trigger volume.
- Interaction prompt rules.
- Optional animation clip.
- Optional state machine.
- Optional script hook.

Demo interactables:

- Vine or ladder climb.
- Ancient lever.
- Moving branch or platform.
- Collectible artifact.
- Exit trigger.

### 5.4 Hazards

Hazards are authored as simple 2D volumes and rendered as 3D or particle-based objects.

Required demo hazard families:

- Static fail volume represented by a water pit or deep ravine.
- Timed moving obstacle represented by a branch, debris, or mechanism.

Spikes and thorn roots may reuse the static hazard behavior as visual variants.

The first demo can reset the player to the last checkpoint rather than implement a full health system.

### 5.5 Character Controller Tuning Baseline

These values are initial tuning data, not hard-coded constants. They must live in a versioned player configuration file and be adjustable without recompiling.

| Parameter | Initial value |
| --- | ---: |
| Fixed simulation rate | 60 Hz |
| Capsule height | 1.80 m |
| Capsule radius | 0.35 m |
| Walk speed | 2.2 m/s |
| Run speed | 5.0 m/s |
| Ground acceleration | 35 m/s² |
| Ground deceleration | 45 m/s² |
| Air acceleration | 15 m/s² |
| Gravity | 22 m/s² downward |
| Initial jump speed | 8.4 m/s |
| Maximum fall speed | 18 m/s |
| Step height | 0.30 m |
| Maximum walkable slope | 50 degrees |
| Coyote time | 100 ms |
| Jump input buffer | 120 ms |
| Interaction input buffer | 150 ms |
| Ledge-grab buffer | 150 ms |
| Maximum collision iterations per tick | 4 |

Jump release applies stronger downward acceleration until the character begins falling, producing a controllable short hop without changing collision ownership. The controller must snap to ground only within a small downward probe distance and only when the surface normal is walkable; it must not snap while the player is moving upward.

Controller update order:

1. Read the action snapshot for the fixed tick.
2. Apply moving-platform displacement.
3. Update timers such as coyote time and buffered actions.
4. Compute desired horizontal velocity and vertical forces.
5. Sweep the capsule against static and moving collision geometry.
6. Resolve contacts using move-and-slide with at most four iterations.
7. Run ground, head-clearance, climb, and ledge probes.
8. Publish the resulting grounded state, velocity, contacts, and animation requests.

Ledge grabbing requires a forward chest probe that finds a wall, an upper probe that finds free space, and a downward probe that finds a walkable top. Pull-up begins only when the authored destination capsule is unobstructed. Interaction animations use named snap points, but collision remains controlled by the character controller.

### 5.6 Input Implementation

Raw keys map to named actions through data rather than being read directly by gameplay code. `InputSystem` captures platform events, maintains current/previous button state, and produces an immutable `InputSnapshot` for each fixed tick.

Required actions:

```text
move_x       analog range [-1, 1]
jump         pressed / held / released
crouch       held
interact     pressed
run          held
pause        pressed
debug_toggle pressed
```

The default bindings remain those in Section 5.2. The data model must support multiple bindings per action even though a rebinding UI is deferred. When the canvas is not focused, gameplay actions must be neutral and browser/page keyboard behavior must remain unchanged.

### 5.7 Application and Failure Flow

Game flow states:

```text
Boot -> Loading -> Ready -> Playing -> Paused
                         -> Respawning -> Playing
                         -> Complete
Any startup state -> Error
Any state -> ShuttingDown
```

- `Boot` creates services and performs feature checks.
- `Loading` fetches boot assets and the initial screen without blocking the browser event loop.
- `Ready` waits for a user action so audio can be unlocked before play.
- `Respawning` fades out, restores the most recent in-memory checkpoint, and fades in within 1.5 seconds when assets are resident.
- `Complete` disables gameplay input and shows replay and exit/full-page-link actions.
- `Error` retains a readable message, retry action where safe, and diagnostic code.

Checkpoints persist only for the current run. Refreshing or closing the page restarts the demo; disk save data is outside the MVP.

### 5.8 UX and Accessibility Baseline

- All required gameplay information has a visual representation; audio is never the only signal for a hazard, prompt, or completion state.
- UI remains inside a 5% safe-area inset and is legible at a 960×540 internal render size.
- Body/prompt text targets at least 18 CSS pixels in the embedded page at default browser zoom.
- Interaction prompts show the bound key/action and remain visible long enough to read.
- Pause, loading, error, and completion screens are keyboard navigable with a visible focus indicator.
- Settings include master/music/effects volume, UI scale, quality preset, and reduced-atmosphere mode. The game owns the menu and requested values; engine audio buses and runtime quality controls apply them safely. Full key-remapping UI may be deferred, but the underlying action map supports alternate bindings.
- Reduced-atmosphere mode requests the engine's reduced effect-density tier and game-authored material/tween values to lower dense particles, mist opacity, bloom-like glow, and nonessential light pulsing while preserving the same geometry and gameplay timing.
- Avoid rapid flashes. No effect may flash more than three times in one second.
- The host page and game shell provide meaningful titles, instructions, and a full-page fallback link for iframe users.

## 6. Demo Level Design

The demo is a short jungle route composed of five sequential screens. Each screen should be authored independently but streamed or activated as the player approaches.

Target pacing:

| Screen | Approximate traversal width | First-time duration | Required gameplay beat |
| --- | ---: | ---: | --- |
| 1. Jungle Entrance | 18–22 m | 60–90 s | Movement tutorial and optional pickup |
| 2. Root Stair | 18–24 m | 60–120 s | Jump, low ledge, climb/pull-up |
| 3. Broken Canopy Bridge | 22–28 m | 90–150 s | Timed moving hazard and static ravine fail volume |
| 4. Flooded Ruins | 20–26 m | 90–180 s | Lever changes platform/gate state; checkpoint on completion |
| 5. Hidden Gate | 18–24 m | 60–120 s | Final traversal, gate animation, completion |

The target first-time completion is 8–12 minutes, including one or two failures. A practiced run should complete in 4–6 minutes. Each screen introduces at most one new required mechanic and then combines it with previously learned movement.

### 6.1 Screen 1: Jungle Entrance

Purpose:

- Teach movement, camera behavior, and visual language.

Content:

- Wide jungle path.
- Animated leaves and distant waterfalls.
- One collectible near the path.
- No failure hazard.

### 6.2 Screen 2: Root Stair

Purpose:

- Teach vertical traversal and jumping.

Content:

- Large tree roots as layered foreground.
- One jump gap.
- Low ledge requiring climb or pull-up.
- Background shafts of sunlight.

### 6.3 Screen 3: Broken Canopy Bridge

Purpose:

- Add timing and depth.

Content:

- Suspended bridge segments.
- Moving vine or branch.
- Deep ravine background.
- One hazard below.

### 6.4 Screen 4: Flooded Ruins

Purpose:

- Introduce mechanism interaction.

Content:

- Ancient stone mechanism.
- Lever opens a gate or raises a platform.
- Short jump/ledge approach to exercise the complete traversal stack.
- Water fail volume beneath the moving-platform route.
- Checkpoint activated after the mechanism succeeds.
- Water reflection and mist.
- Fireflies or glowing insects.

### 6.5 Screen 5: Hidden Gate

Purpose:

- End the demo with a composed visual beat and an exit trigger.

Content:

- Large jungle gate.
- Final traversal obstacle.
- Animated gate opening.
- Demo-complete screen or fade-out.

## 7. World Model

The world is visually 3D but logically side-scrolling.

Coordinate convention:

- X: horizontal travel direction.
- Y: vertical direction.
- Z: depth for rendering layers and 3D composition.

Gameplay uses a 2D collision plane in X/Y. Z is mostly visual, except for explicit depth layers such as foreground occluders and background parallax.

Each screen stores:

- Camera bounds.
- Spawn points.
- Player traversal volumes.
- Solid collision segments.
- Ledges.
- Climbable volumes.
- Triggers.
- Interactables.
- Visual meshes.
- Background and parallax layers.
- Particle emitters.
- Ambient animation tracks.
- Lighting volumes or light probes.

### 7.1 Units, Axes, and Stable Identifiers

- World units are meters; angles stored in level data are degrees and converted to radians at load time.
- Engine world axes are X right, Y up, and Z toward the viewer. Gameplay collision uses X/Y only.
- The hero's authored forward direction is +X after import.
- Screen-local coordinates are permitted in authoring data, but the loader resolves them into level coordinates.
- Every screen, entity, trigger, spawn, interactable, and checkpoint has a stable string ID unique within its level.
- Runtime references use validated handles rather than raw pointers or array indices.
- JSON files contain `schema_version`; unknown optional fields generate a warning, while missing required fields or unresolved IDs fail the load with a path-specific error.

### 7.2 Level JSON Contract

The initial level format is handwritten JSON validated against a checked-in schema. A small preview tool may be added after the vertical slice, but the runtime format does not depend on an editor.

Representative structure:

```json
{
  "schema_version": 1,
  "level_id": "jungle_demo",
  "start_spawn": "entrance_start",
  "screens": [
    {
      "id": "entrance",
      "bounds": { "min": [0.0, 0.0], "max": [18.0, 10.0] },
      "neighbors": { "right": "root_stair" },
      "camera": {
        "orthographic_height": 10.0,
        "bounds": { "min": [0.0, 0.0], "max": [18.0, 10.0] }
      },
      "spawns": [
        { "id": "entrance_start", "position": [1.5, 1.0] }
      ],
      "collision": [
        { "id": "ground_01", "shape": "segment", "a": [0.0, 0.0], "b": [18.0, 0.0] }
      ],
      "entities": [
        {
          "id": "artifact_01",
          "type": "collectible",
          "transform": { "position": [5.0, 1.1, 0.0], "rotation": [0, 0, 0], "scale": [1, 1, 1] },
          "asset": "model.artifact",
          "properties": { "collection_id": "entrance_artifact" }
        }
      ],
      "triggers": [
        {
          "id": "to_root_stair",
          "type": "screen_transition",
          "bounds": { "min": [17.5, 0.0], "max": [18.0, 3.0] },
          "target_screen": "root_stair",
          "target_spawn": "from_entrance"
        }
      ],
      "visual_layers": [
        { "asset": "bg.entrance_far", "z": -20.0, "parallax": 0.10 },
        { "asset": "bg.entrance_mid", "z": -10.0, "parallax": 0.35 }
      ],
      "environment": {
        "ambient_color": [0.34, 0.46, 0.28],
        "sun_direction": [-0.4, -0.8, -0.3],
        "music": "audio.jungle_ambient"
      }
    }
  ]
}
```

The loader performs two phases: parse and validate into immutable level-description values, then instantiate engine and game objects through the game-layer level builder. Parsing must not create GPU objects. This separation allows schema tests and asset validation to run without a graphics context.

### 7.3 Screen Activation and Streaming

- Keep the current screen and its immediate travel neighbor resident during traversal.
- Begin loading the next neighbor when the hero crosses the current screen's preload threshold, normally 70% of the screen width.
- Create one engine asset load session per boot set or screen-neighbor preload set. The game chooses group membership, required/optional classification, priority, retry, and cancellation policy; the engine supplies shared handles, aggregate byte/item progress, safe cancellation, retry, and residency accounting.
- Activate gameplay objects only after required collision and interaction data are ready.
- GPU uploads occur during the controlled render/context phase on the thread that owns the graphics context.
- Do not release the previous screen until the transition completes and the new checkpoint is valid.
- If required data is late, hold the player before the transition boundary and show a subtle loading indicator; never allow traversal into missing collision.
- Each screen must declare its estimated CPU memory, texture memory, and compressed download size in the generated asset manifest.

### 7.4 In-Memory Level State

`LevelSessionState` stores mutable game facts independently of loaded screen objects:

- Active checkpoint and respawn spawn ID.
- Collected artifact IDs.
- Lever/mechanism state keyed by stable entity ID.
- One-shot trigger completion.
- Demo completion flag and elapsed run time.

Unloading a screen destroys its runtime objects but not its session state. Reloading rebuilds the screen from immutable level data and reapplies stored facts. A checkpoint snapshot records the subset required for respawn; it does not serialize GPU, animation, audio, pointer, or raw entity/component state.

## 8. Engine Dependency and Game Integration

The engine's required rendering, GLSL, asset loading, animation, collision, paths, audio, portability, performance, and public API behavior are authoritative in the [Minimal OpenGL 3D Engine Specification](minimal-opengl-3d-engine-specification.md). Architecture realization, implementation sequencing, tests, and milestone gates are authoritative in the [Engine Architecture and Implementation Plan](minimal-opengl-3d-engine-architecture-and-implementation-plan.md). They are intentionally not repeated here.

Game integration requirements:

- The game links the engine as a library. Game code may depend on public engine APIs; the engine must never depend on game code, assets, rules, or identifiers.
- The game owns story state, abilities, encounters, screen progression, checkpoints, UI flow, asset IDs, collision-layer policy, and gameplay metadata.
- The engine owns reusable runtime mechanisms and resource lifetimes. In particular, runtime `.glb` import is an engine responsibility because it creates engine meshes, materials, skeletons, clips, textures, caches, and GPU resources.
- The game requests logical asset IDs and selects animation clips; it does not parse `.glb`, create raw OpenGL resources, or retain third-party loader objects.
- Level loading resolves logical asset IDs through the game manifest rather than embedding platform paths in gameplay code.
- A game system should compose engine facilities. For example, a moving platform combines an engine path follower and collision body with game-owned activation rules; the hero combines a kinematic body, animator, camera targets, and audio emitters with game-owned movement states.
- Native game work requires the relevant accepted engine implementation milestones E0–E5. The browser release additionally requires E6, and the release candidate requires E7.

### 8.1 Separation of Concerns

| Concern | Engine responsibility | Game responsibility |
| --- | --- | --- |
| Rendering extensions | Compile and validate portable shader packages; bind typed parameters, textures, material instances, variants, and GPU resources | Author foliage, water, atmosphere, and other game shader packages; choose materials, parameters, and visual timing |
| Particles | Validate emitter resources; simulate, pool, render, scale quality, enforce capacity/overflow, and report diagnostics | Author emitter presets; place emitters; classify readability versus decorative effects; trigger them from game events |
| GLB transform animation | Import and play ordinary node translation/rotation/scale clips through the scene graph | Decide when a mechanism or prop animates and apply its gameplay consequence |
| Hero animation | Sample/blend clips, synchronize locomotion phase, emit markers, extract root deltas, skin meshes, and resolve sockets | Own the state graph, clip mapping, transition policy, event responses, root-motion acceptance, and attachment decisions |
| Asset loading | Resolve/cache resources and provide load sessions, aggregate progress, cancellation, retry, fallback, and residency data | Define boot/screen groups, required/optional policy, preload thresholds, loading UX, retry choice, and entry blocking |
| Quality and effects | Report immutable capabilities and safely apply mutable render scale, particle density, shadows, post effects, and related quality values | Present settings, select presets, request reduced atmosphere, preserve readability, and save session preferences |
| Collision | Provide primitives, queries, sweep-and-slide, triggers, paths, and configurable step/slope/grounding assistance | Author shapes/layers and own acceleration, braking, jump, coyote time, input buffering, ledge/climb logic, hazards, and outcomes |
| Audio | Decode/play OGG/WAV, stream, loop gaplessly, apply loop regions/fades/cross-fades, mix buses, cap voices, and expose device state | Author audio, logical IDs, loop metadata, bus mix, event bindings, transition timing, and muted/critical failure policy |
| Curves and tweens | Sample reusable curves and run fixed-time or presentation-time tweens against validated engine targets | Author camera, material, light, UI, and domain transitions and choose their time domain |
| Platform/web lifecycle | Provide callback-compatible loop, canvas/context, input/focus, asynchronous file access, storage, audio unlock, resize, and context recovery | Provide the web shell, host-page embed, loading/error UX, focus policy, and game-specific host messages |

The boundary test is simple: a reusable mechanism or backend resource belongs in the engine; jungle content, hero rules, screen flow, artistic configuration, and gameplay consequences belong in the game. Game needs that expose a generally useful capability must first be proven in a neutral engine sample and public API.

### 8.2 Game Features and Required Engine Capabilities

| Game feature | Required engine capability | Game-layer composition |
| --- | --- | --- |
| Responsive hero traversal | Fixed input snapshots, fixed-step timing, 2D kinematic collision, step/slope/grounding result, moving-support displacement, animation parameters | Hero motor, state transitions, coyote/input buffers, jump/climb/ledge policy, tuning |
| Full-body hero presentation | GLB skin/clip loading, synchronized blending, events, root-motion request, joint/socket transforms, GPU skinning | Clip graph, contact metadata, event bindings, collision-authoritative root acceptance, held-item policy |
| Moving platforms and mechanisms | Paths, node-transform animation, colliders/triggers, achieved displacement, curves/tweens | Activation requirements, path/clip selection, interaction commit, persistence and hazards |
| Foliage, water, mist, and light motion | Portable shader packages, material instances, animated parameters, curves/tweens, post-processing | Shader assets, material values, wind/water timing, per-screen color key and readability policy |
| Pollen, insects, spray, and atmosphere | Particle emitters, fixed pools, atlas rendering, local/world simulation, deterministic option, quality density tiers | Emitter presets/placement, event triggers, per-screen budgets, readability/decorative classification |
| Screen streaming and loading UI | Logical assets, dependency cache, grouped load sessions, progress, cancellation/retry, safe late completion, memory accounting | Screen group manifests, preload boundary, required/optional rules, entry gate, progress/error presentation |
| Audio ambience and feedback | OGG/WAV decode, streams, gapless loops/regions, fades/cross-fades, buses, voice priority, browser unlock | Content, bus levels, area transitions, animation/game event mapping, optional ambience policy |
| Camera follow and transitions | Orthographic camera, path sampling, interpolation, curves/tweens, resize-safe rendering | Dead zones, look-ahead, screen bounds, transition curves, shake decisions |
| Pause/settings/reduced atmosphere | UI primitives, audio buses, capability report, runtime quality service, effect density and render scale | Menu flow, setting choices, readability-preserving reduced profile, session storage values |
| Native and embedded web release | Portable renderer, async files, browser lifecycle, input focus, audio unlock, context loss/recovery | Static bundle, iframe/direct URL, CSS sizing, click-to-load, host communication, deployment headers |

## 9. AI-Assisted Character Animation Pipeline

Detailed character modeling, rigging, skinning, clip-production, export, metadata, and runtime-validation requirements are defined in [Main Character Full-Body Animation Pipeline](main-character-full-body-animation-pipeline.md).

AI should be used offline to generate motion references and first-pass animation data. No shipped game or engine runtime may depend on AI.

### 9.1 Animation Production Goals

The hero needs animation that feels natural, readable, and responsive. The movement style should be cinematic but not sluggish. The shipped animation set should be manually reviewed and corrected.

Required clips for demo:

- Idle breathing.
- Idle look-around variation.
- Walk.
- Run.
- Start walk.
- Stop.
- Turn 180 degrees.
- Jump start.
- Jump loop or airborne.
- Landing soft.
- Landing hard.
- Crouch idle.
- Climb loop.
- Ledge hang.
- Ledge pull-up.
- Interact.
- Pickup.
- Hurt or fail.

### 9.2 Free AI-Assisted Workflow

Recommended workflow:

1. Write a motion brief for each animation clip: intent, timing, emotional tone, start pose, end pose, loop rules, and gameplay constraints.
2. Generate or collect free reference motion. This can come from actor-recorded video, locally generated AI video, locally generated pose sequences, or a combination.
3. Extract body landmarks from video using an open pose-estimation tool such as MediaPipe Pose Landmarker.
4. Convert landmarks into an approximate skeleton motion track.
5. Import the motion into Blender.
6. Retarget motion to the hero rig.
7. Clean the result manually: fix foot sliding, center of mass, contact frames, hand placement, jump arcs, and silhouette.
8. Add animation events and root motion markers.
9. Export the hero as GLB/glTF with separate animation clips.
10. Validate the asset in an engine test scene before putting it in the level.

This is AI-assisted rather than AI-only. AI can accelerate first-pass motion, but the final animation must be physically coherent and responsive to gameplay.

### 9.3 Runtime Animation Rules

- Runtime animation depends on the engine's skeletal/transform animation, synchronization groups, marker events, root-motion deltas, joint/socket queries, and skinning services.
- The gameplay controller owns actual position and collision.
- Animation follows the controller through blend trees and state machines.
- Root motion may be imported but should be scaled or clamped by gameplay rules.
- Jumps use physically controlled arcs, with animation layered on top.
- Ledge and interaction animations use authored snap points so hands and feet land cleanly.

## 10. World Art, Animation, and Level Design Pipeline

### 10.1 Visual Production

The demo world should be built from layered content:

- Painted or rendered background plates.
- 3D foreground meshes.
- 3D interactables.
- Simple parallax planes.
- Foliage instances.
- Particle systems.
- Screen-specific color grading.

AI can assist with:

- Mood boards.
- Color keys.
- Background concept thumbnails.
- Jungle prop variation ideas.
- Rough level layout sketches.
- Texture references.

The final assets should be cleaned, optimized, and exported into the approved runtime formats.

### 10.2 World Animation

World animation should use deterministic authored systems:

- Vertex shader wind for leaves, vines, and grass, implemented as game-authored portable shader packages using engine material instances and typed time/wind parameters.
- Sine/noise offsets for hanging vines, implemented through portable shader/material parameters or engine curves/tweens rather than a game-owned rendering path.
- Particle emitters for dust, pollen, insects, water spray, and mist, authored as game presets and simulated/rendered by the engine particle system.
- Scrolling normal maps for water, driven through engine material-instance UV/normal-scroll parameters.
- Keyframed GLB animations for mechanisms, imported and played by the engine's ordinary node-transform animation service and activated by game rules.
- Light intensity curves for atmospheric pulses, authored by the game and evaluated through engine curves/tweens.

World effects do not implement renderer, particle-pool, animation-sampling, or tween infrastructure in game code. The game supplies portable assets, parameters, placement, activation, time-domain choice, and reduced-atmosphere classification.

### 10.3 Level Authoring

Recommended level workflow:

1. Block out each screen in a simple editor or JSON file.
2. Place gameplay collision in 2D.
3. Place 3D visual meshes against the gameplay plane.
4. Assign background layers and parallax factors.
5. Add interactables and triggers.
6. Add ambient effects.
7. Test traversal and timing.
8. Optimize visible objects and texture memory.

The MVP level format is versioned JSON in development and release builds. A binary packed format may be evaluated later only if profiling demonstrates a load-time or size problem.

### 10.4 Deterministic Asset Build

```text
assets_src
  -> validate names/units/licenses
  -> export or copy interchange files
  -> validate glTF, levels, and references
  -> optimize meshes/animations
  -> transcode textures and audio
  -> generate hashes, size/memory estimates, and manifest
  -> assets_runtime or versioned web bundle
```

- The build never modifies files in `assets_src`.
- Identical source bytes, configuration, tool versions, and pinned release-build environment must produce identical logical IDs and content hashes. KTX/Basis encoding runs with deterministic/single-threaded tool settings where available; cross-platform encoder output is not assumed identical.
- Generated output records the tool version and configuration that created it.
- Runtime builds consume only validated runtime assets; Blender files, reference video, and raw AI output are never loaded by the game.
- A failed validation stops packaging. Warnings have explicit allowlist entries with owner and reason rather than being ignored globally.
- Development may use PNG and unoptimized GLB for iteration, but G5 release packaging must run the complete compression and validation path.

## 11. Game Asset Authoring and Packaging

Runtime loader behavior, supported glTF features, material semantics, texture decoding, cache ownership, and `.glb` conversion are engine requirements defined in [Engine Specification §9](minimal-opengl-3d-engine-specification.md#9-materials-textures-and-lighting) and [§10](minimal-opengl-3d-engine-specification.md#10-asset-system-and-glb-loading). This section governs the game's source content and packaging.

| Game asset | Authoring/release form | Game-specific use |
| --- | --- | --- |
| Static and skinned 3D art | GLB | Props, hero, mechanisms, and clip-bearing character assets |
| Source textures | Lossless DCC source or PNG | Preserved under `assets_src`; never loaded from DCC files at runtime |
| Release textures | Engine-supported KTX2/Basis or justified fallback | Selected by the packaging profile |
| Level data | Versioned JSON | Game-owned screens, spawns, layers, collision references, and properties |
| Audio | OGG Vorbis | Music, ambience, movement, interaction, and UI clips |
| Fonts | TTF/OTF source; baked atlas in release data | Limited game UI glyph set |

### 11.1 3D Content Contract

- Author in meters and apply object scale before export.
- Export runtime assets as GLB. External `.gltf` is only for source or diagnostics.
- X is horizontal travel, Y is up, and Z is visual depth. The hero faces +X, stands with feet at Y=0, and has its root at the local origin.
- Preserve one rooted hierarchy for animated assets. Joint and clip names remain unique and stable.
- The hero stays within the engine profile of 80 joints and four non-zero influences per vertex.
- Author tangents offline for meshes using normal maps. All 3D assets contain valid bounds.
- Hero and foreground materials use the supported engine subset: base color, normal, metallic-roughness, ambient occlusion, emissive, alpha mode/cutoff, double-sided, unlit, and the optional height/bump extension where justified.
- Game-specific foliage, water, and atmosphere materials declare portable engine shader packages and typed parameters; they cannot expose raw OpenGL objects to game code.
- Static prop transforms may be baked when this does not destroy useful instancing.
- Use 16-bit indices when practical. Level-of-detail meshes are optional for the five-screen demo.

### 11.2 Texture Content Rules

| Usage | Default maximum | Interpretation |
| --- | ---: | --- |
| Hero base color/normal | 2048×2048 | Base color sRGB; normal linear |
| Large background plate | 4096×2048 | sRGB; split when streaming/device limits require it |
| Prop texture | 1024×1024 | Base color sRGB; data maps linear |
| Particle/foliage atlas | 2048×2048 | Color sRGB; masks linear |
| UI/font atlas | 2048×2048 | sRGB or authored single-channel mask |

- Generate complete mip chains for 3D textures and atlases unless an image is pixel-aligned UI.
- Use premultiplied alpha for particles/UI and straight alpha for cutout foliage.
- Use the glTF metallic-roughness convention and the engine's documented occlusion channel; do not invent a project-only channel layout.
- The build manifest records dimensions, mip count, transfer size, decoded GPU estimate, source hash, and runtime format.

### 11.3 Animation and Audio Content Rules

- Animation clips use `hero.<state>.<variant>`, for example `hero.land.soft`.
- Every clip declares loop policy, event markers, root-motion policy, and expected boundary poses.
- Locomotion clips declare synchronization markers/phase compatibility; held-item or contact clips declare required joint/socket IDs.
- Locomotion loops are in place. Traversal clips may request root displacement, but game collision owns the achieved movement.
- Music is 44.1 or 48 kHz stereo OGG and is marked for streaming.
- Positional and interaction effects are mono OGG at 44.1 or 48 kHz.
- Loudness is normalized in production rather than independently at runtime.
- Every external or AI-assisted asset has an approved provenance record: source/creator, license or service terms, modifications, and release approval.

### 11.4 Game Manifest and Failure Policy

Each game manifest entry supplies a stable logical ID, content hash, runtime URI, type, transfer size, decoded memory estimate, dependencies, and owning screen or `shared` scope.

- The game converts each boot or screen preload group into an engine asset load session and uses its aggregate progress, failure list, cancellation, retry, and residency values.
- Missing boot-critical content enters a visible Error state.
- Missing optional ambience logs once and continues without it.
- Missing collision, level data, or another screen-critical dependency blocks entry into that screen.
- Missing non-critical visual content uses the engine's visible fallback resource.
- Release diagnostics use logical IDs and compact codes, not developer filesystem paths.

## 12. Game Performance and Delivery Requirements

Engine allocation rules, resource budgets, and reference-workload limits are defined in [Engine Specification §18](minimal-opengl-3d-engine-specification.md#18-performance-and-resource-requirements); engine benchmark procedures are defined in the [Architecture and Implementation Plan §6.6](minimal-opengl-3d-engine-architecture-and-implementation-plan.md#66-performance-verification). The following budgets measure the assembled game and its content.

### 12.1 Frame Rate Targets

| Profile | Representative hardware | Resolution/quality | Target |
| --- | --- | --- | --- |
| Native reference | Apple M1, 8 GB or better | 1280×720, standard | 60 FPS |
| Browser reference | Apple M1, 8 GB, supported browser | 1280×720, DPR ≤1.5 | 60 FPS |
| Browser minimum | Intel i5-8250U/UHD 620 class, 8 GB | 960×540 or 0.75 scale, low | Stable 30 FPS |

A continuous two-minute representative traversal after warm-up must meet:

| Metric | 60 FPS profile | 30 FPS minimum |
| --- | ---: | ---: |
| Median frame time | ≤16.6 ms | ≤33.3 ms |
| 95th percentile | ≤20 ms | ≤40 ms |
| 99th percentile | ≤33.3 ms | ≤50 ms |
| Resident-screen maximum | No frame >50 ms | No frame >100 ms |

Measurements identify build, commit, OS/browser, hardware, resolution, quality, and cache state. Loading and first-use compilation are reported separately.

### 12.2 Game Content and Residency Budgets

Budgets cover the current screen plus one resident neighbor:

| Budget | Target | Limit/action |
| --- | ---: | --- |
| Visible triangles | ≤100k | Investigate above 150k |
| Draw calls | ≤200 web, ≤250 native | Must remain below 300 |
| Skinned characters | One hero | Revise budget before adding another |
| Hero joints/influences | ≤80 / ≤4 per vertex | Content validation fails |
| Visible particles | ≤2,000 | Scale emitter density first |
| Resident texture memory | ≤256 MiB | Validation rejects declared overage |
| Browser Wasm heap | ≤384 MiB typical | 512 MiB maximum |
| Native process memory | ≤768 MiB typical | Investigate sustained growth |
| Screen-transition hitch | No frame >50 ms after neighbor preload begins | Hold at a safe boundary |
| Game regression | Investigate repeatable frame-time/memory regressions >10% | Compare the same route/profile |

Only the current screen and at most one transition neighbor remain active. Art placement should favor instanced props, atlases, baked lighting, and bounded effects. No game feature may trigger synchronous runtime asset I/O.

### 12.3 Browser Delivery Budgets

| Budget | Target |
| --- | ---: |
| HTML, loader, generated JavaScript, compressed Wasm | ≤8 MiB transferred |
| Boot UI/data before visible loading | ≤2 MiB |
| Data needed to start Screen 1 | ≤25 MiB cumulative |
| Complete five-screen demo | ≤120 MiB |
| Click to visible loading response | ≤100 ms |
| Cold click to Ready at 25 Mbps/50 ms RTT | ≤10 seconds |
| Warm-cache click to Ready | ≤4 seconds |

Profile cold/warm cache separately and report loader, transfer, Wasm compilation, decode, engine initialization, game initialization, and Ready spans. Platform runtime constraints remain those of the engine specification.

## 13. Rendering and Visual Style

The game rendering plan depends on the engine renderer, portable shader-package/material-instance contract, particle system, curves/tweens, runtime quality settings, and post-processing services. The game owns art, layer placement, shader package sources, effect values, color keys, emitter presets, and readability choices.

### 13.1 Layering

Each screen should render in a readable order:

1. Sky and far background.
2. Distant parallax jungle layers.
3. Main background geometry.
4. Playable plane geometry.
5. Hero and interactables.
6. Foreground occluders.
7. Particles and atmospheric layers.
8. UI and debug overlay.
9. Post-processing.

### 13.2 Camera

Camera requirements:

- Side-on orthographic camera for the MVP.
- Horizontal follow with soft dead zone.
- Vertical adjustment for climb and jump.
- Screen bounds per location.
- Smooth transition between screens.
- Optional depth parallax through layer motion and Z placement rather than perspective projection.

Initial camera tuning:

| Parameter | Value |
| --- | ---: |
| Orthographic visible height | 10 m |
| Horizontal dead-zone half-width | 2.0 m |
| Vertical dead-zone half-height | 1.0 m |
| Maximum horizontal look-ahead | 1.5 m |
| Follow smoothing half-life | 150 ms |
| Screen transition duration | 600 ms |

Camera smoothing uses frame-rate-independent exponential damping. Camera bounds are applied after follow/look-ahead calculation, and transitions interpolate both position and bounds. Gameplay collision never depends on the rendered camera.

### 13.3 Color and Atmosphere

Each jungle screen should have a color key:

- Entrance: warm green and gold.
- Root stair: saturated green with sun shafts.
- Canopy bridge: bright sky blue contrast and deep ravine shadows.
- Flooded ruins: teal water, moss, and glowing particles.
- Hidden gate: high-contrast emerald, amber, and mist.

Post-processing should be simple:

- Linear-light shading followed by one controlled linear-to-display conversion.
- Color grading LUT or small color matrix.
- Half-resolution bloom-like glow for explicitly emissive effects.
- Fog or mist overlay.
- Vignette only if subtle.

Dynamic shadows, screen-space ambient occlusion, depth of field, motion blur, and true HDR render targets are outside the MVP. Readability wins over atmosphere: foreground occluders must fade, move, or be removed when they hide the hero or required traversal geometry for more than a brief authored moment.

## 14. Gameplay Collision

Collision algorithms, primitive queries, broad phase, sweep-and-slide support, configurable step/slope/grounding assistance, triggers, debug drawing, and path/collision interaction are engine responsibilities defined in [Engine Specification §14](minimal-opengl-3d-engine-specification.md#14-collision-and-spatial-queries). The game authors simple collision geometry and owns the gameplay response.

Required authored shapes:

- Terrain segments and axis-aligned boxes.
- Hero capsule configuration.
- Trigger boxes for transitions, checkpoints, hazards, and interactions.
- Ledge markers and climb volumes.
- Kinematic platform shapes driven by engine paths.

Game collision layers:

| Layer | Collides/queries against | Game response |
| --- | --- | --- |
| PlayerBody | Terrain, KinematicPlatform | Block, ground, slope, ceiling, carry |
| PlayerProbe | Ledge, Climb, Interactable | Offer state transition or prompt |
| Hazard | PlayerBody | Fail/damage according to hazard data |
| Trigger | PlayerBody | Enter/stay/exit game event |
| KinematicPlatform | Terrain where configured, PlayerBody | Follow path; carry contacted player |

Rules:

- Terrain blocks movement; visible triangles are never authoritative collision.
- Hazards, interactions, climbs, and transitions reference stable level IDs.
- Moving mechanisms request displacement through the engine path system, while collision applies the safe achieved displacement.
- The hero motor configures engine step height, walkable slope, ground probe/snap, skin width, ceiling clearance, and iteration limits; it consumes the resulting ground/support/contact state.
- The game—not the collision module—owns acceleration, braking, jump velocity, coyote time, input buffering, ledge/climb transitions, one-way policy, and animation selection.
- Interactions require configured range and facing checks.
- A moving platform updates before the hero so its fixed-tick displacement can carry a grounded player.
- Game tests replay identical input twice in the same executable and compare fixed-tick state within documented tolerances. Cross-platform bit equality is not required.

## 15. Game Update Contract

The engine owns native/browser frame scheduling, fixed-step accumulation, interpolation, lifecycle, and rendering phases as defined in [Engine Specification §6](minimal-opengl-3d-engine-specification.md#6-core-runtime). The game implements the same fixed-tick behavior on every platform.

Per fixed tick, the game updates in this order:

1. Convert buffered input actions into player intent.
2. Advance game-owned mechanism state and request engine path-follower displacement.
3. Apply kinematic platforms and their achieved displacement.
4. Update the hero motor through engine collision queries.
5. Resolve trigger enter/stay/exit events and gameplay interactions.
6. Apply hazards, checkpoints, progression, and screen-transition rules.
7. Send authoritative speed, grounded, vertical velocity, facing, and action requests to animation.
8. Advance screen preload/activation state; create, cancel, retry, or observe engine asset load sessions at the defined boundary.

The render phase reads interpolated presentation transforms and builds the game view; it does not change collision or progression state. Loading completion is consumed only at defined safe phases. Pausing, focus loss, and a resumed browser tab must not create a large simulation catch-up or replay one-shot actions.

## 16. Game Build and Repository Integration

The engine's packaging, dependencies, and build products are authoritative in [Engine Specification §20](minimal-opengl-3d-engine-specification.md#20-packaging-dependencies-and-build-requirements); engine test targets and CI are defined in the [Architecture and Implementation Plan §6](minimal-opengl-3d-engine-architecture-and-implementation-plan.md#6-testing-and-verification-plan). The game adds only project-owned code, content, schemas, tools, and deployment files.

Recommended integration layout:

```text
project/
  engine/                         # conforms to engine specification
  game/
    hero/
    jungle_demo/
    gameplay/
    ui/
  tests/game/
  schemas/
    level.schema.json
    game_asset_manifest.schema.json
  tools/game_content/
  assets_src/
    blender/
    textures/
    audio/
    animation_refs/
  assets_runtime/
    models/
    textures/
    audio/
    levels/
  web/
    shell.html
    host-example.html
    loader.js
  docs/
    decisions/
```

Required game targets:

- `game_native`
- `game_web`
- `game_tests`
- `validate_game_assets`
- `package_game_native`
- `package_game_web`
- `serve_game_web`

Integration rules:

- Game targets link the engine; they never compile engine implementation files directly.
- Gameplay includes public engine headers only and never includes OpenGL, GLFW, GLAD, Emscripten, cgltf, or miniaudio headers.
- Source assets are immutable build inputs. Generated manifests, packed assets, and platform variants go to the build tree.
- Release builds consume pinned engine/dependency revisions and produce third-party license and content-provenance notices.
- Engine feature flags are selected through documented CMake targets/options, not source edits.

Game CI adds:

1. Native debug/release builds and game unit/integration tests.
2. Level/manifest/schema/content validation.
3. Native game boot and representative traversal smoke test.
4. Web debug/release compilation and headless Ready/render checks.
5. Standalone and iframe deployment tests.
6. Budget/provenance reports and versioned candidate artifacts.
7. A boundary check that game code uses only public engine APIs.

## 17. Browser Deployment and Website Embedding Plan

The browser build must be deployable as a self-contained static web application and embeddable inside an existing content page. A visitor must also be able to open the game directly in a dedicated tab. The recommended integration is an iframe because it isolates the Emscripten runtime, canvas, styles, input handling, and failures from the host website.

### 17.1 Deployment Bundle

Recommended release layout:

```text
website-root/
  index.html
  articles/
    jungle-demo.html
  game/
    index.html
    loader.js
    game.js
    game.wasm
    game.data             # optional packaged assets
    game.data.js          # optional generated data loader
    assets/
      manifest.json
      models/
      textures/
      audio/
```

File responsibilities:

| File | Responsibility |
| --- | --- |
| `game/index.html` | Self-contained game page, canvas, loading UI, error UI, and full-screen controls |
| `loader.js` | Project-authored bootstrap code, feature checks, progress reporting, and Emscripten configuration |
| `game.js` | Emscripten-generated JavaScript runtime that loads and connects the WebAssembly module to browser APIs |
| `game.wasm` | Compiled C++ engine and game code |
| `game.data` | Optional Emscripten-preloaded asset package; omit it when assets are fetched individually |
| `game.data.js` | Optional generated loader associated with a packaged `game.data` file, when emitted by the selected packaging mode |
| `assets/` | Individually downloadable or streamed game assets and their manifest |

`game.js` is generated build output rather than handwritten gameplay code. It may instead be emitted as `game.mjs` when ES-module output is enabled. Keep JavaScript, WebAssembly, data packages, worker scripts, and source maps from the same build together; mixing files from different releases can produce hard-to-diagnose startup failures.

The production bundle should use content-hashed filenames or a release directory such as `/game/releases/2026-06-19/`. The stable `/game/` route may point to the active release. This makes caching safe and allows rollback without rebuilding the host website.

### 17.2 Hosting Model

Recommended deployment:

- Host the game under the same origin as the content website, for example `https://example.com/game/`.
- Keep all game URLs relative to `game/index.html`; do not hard-code a development hostname.
- Serve production builds over HTTPS.
- Test through an HTTP server rather than opening `index.html` with a `file://` URL.
- Preserve a direct URL to the game even when it is normally embedded.

The game can be hosted by any static server or CDN, including GitHub Pages for prototypes and services such as Netlify or Cloudflare Pages for public builds. Same-origin hosting is preferred because it avoids unnecessary CORS, framing, storage, and messaging complications.

### 17.3 Recommended Iframe Embedding

A normal website content page should embed the self-contained game page:

```html
<section class="game-section" aria-labelledby="jungle-game-title">
  <h2 id="jungle-game-title">Play the Jungle Adventure</h2>
  <p>Click inside the game to enable keyboard controls and audio.</p>

  <div class="game-embed">
    <iframe
      id="jungle-game"
      src="/game/index.html?embed=1"
      title="Jungle Adventure game"
      loading="lazy"
      allow="fullscreen"
      referrerpolicy="strict-origin-when-cross-origin">
    </iframe>
  </div>

  <p class="game-links">
    <a href="/game/index.html" target="_blank" rel="noopener">
      Open the game in a new tab
    </a>
  </p>
</section>
```

Responsive host-page styling:

```css
.game-section {
  margin-block: 2rem;
}

.game-embed {
  width: min(100%, 1280px);
  aspect-ratio: 16 / 9;
  overflow: hidden;
  background: #07130d;
  border-radius: 0.5rem;
}

.game-embed iframe {
  display: block;
  width: 100%;
  height: 100%;
  border: 0;
}
```

Iframe rules:

- `game/index.html` owns the canvas and resizes its backing buffer when the iframe size or device-pixel ratio changes.
- `allow="fullscreen"` permits the embedded game to request fullscreen. A visible full-screen button must still be activated by the user.
- The game must not play audio until a user gesture unlocks browser audio.
- The canvas must receive focus after a click. Game keys should prevent page scrolling only while the game has focus.
- The game should pause or reduce work when the iframe loses focus, the page becomes hidden, or the browser suspends animation frames.
- Do not add an iframe `sandbox` attribute by default. If the host site requires sandboxing, explicitly test the required permissions; Emscripten needs scripts, and some game features may require same-origin, fullscreen, downloads, or pointer-lock permissions.
- The direct link is required as a fallback for small screens, restrictive host pages, accessibility needs, and troubleshooting.

The `embed=1` mode should hide duplicate page chrome inside `game/index.html`, such as a large title or footer, while retaining loading, error, focus, audio, and full-screen controls.

### 17.4 Click-to-Load Embedding

For an article or landing page, avoid downloading the complete game before the visitor expresses interest. Initially display a poster and Play button; create the iframe only after the click.

```html
<div
  class="game-embed game-placeholder"
  id="jungle-game-host"
  data-game-url="/game/index.html?embed=1">
  <button type="button" id="load-jungle-game">
    Play Jungle Adventure
  </button>
</div>

<script type="module">
  const host = document.querySelector('#jungle-game-host');
  const playButton = document.querySelector('#load-jungle-game');

  playButton.addEventListener('click', () => {
    const frame = document.createElement('iframe');
    frame.src = host.dataset.gameUrl;
    frame.title = 'Jungle Adventure game';
    frame.allow = 'fullscreen';
    host.replaceChildren(frame);
    frame.focus();
  }, { once: true });
</script>
```

The production version should preserve the same responsive iframe CSS, show an image or lightweight animation before loading, and provide a visible loading state after the click. This approach improves the host page's initial download and avoids consuming GPU and memory for visitors who do not start the game.

### 17.5 Game Shell Responsibilities

`game/index.html` and `loader.js` must provide:

- A canvas container with a stable aspect ratio and a sensible maximum size.
- A Play/Start action that unlocks audio and focuses the canvas.
- Loading progress for JavaScript, WebAssembly, and required startup assets.
- Startup-asset progress comes from the engine load-session item/byte totals after the JavaScript/WebAssembly loader hands control to the application; the shell combines these into clearly labeled stages rather than inventing download percentages.
- Separate states for feature checking, downloading, compiling, initializing, ready, running, paused, and failed.
- Clear messages for missing WebGL2, failed downloads, unsupported memory requirements, or initialization errors.
- A retry action and a direct link to troubleshooting information.
- Retry asks the game to reset the failed engine load session; stale completion from the prior attempt must not update the new shell state.
- Full-screen enter and exit controls.
- Pause/resume behavior for `visibilitychange`, focus, and blur events.
- WebGL context-loss detection and a recovery message.
- Resize handling that distinguishes CSS display size from the canvas backing resolution and caps device-pixel ratio when necessary for performance.
- Short keyboard instructions and a visible indication of whether the game currently owns keyboard focus.

The game shell must feature-detect WebGL2 and other required capabilities before downloading large asset packages. Browser user-agent strings must not be used as the primary compatibility test.

### 17.6 Communication with the Host Page

The iframe may run without communicating with its parent. When the website needs loading status, analytics, pause control, or completion events, use `window.postMessage()` and a small versioned message contract.

Example messages from the game:

```js
window.parent.postMessage({
  source: 'jungle-adventure',
  version: 1,
  type: 'ready'
}, 'https://example.com');

window.parent.postMessage({
  source: 'jungle-adventure',
  version: 1,
  type: 'demo-complete'
}, 'https://example.com');
```

Host-page listener:

```js
const gameFrame = document.querySelector('#jungle-game');

window.addEventListener('message', (event) => {
  if (event.origin !== 'https://example.com') return;
  if (event.source !== gameFrame.contentWindow) return;
  if (event.data?.source !== 'jungle-adventure') return;
  if (event.data?.version !== 1) return;

  if (event.data.type === 'ready') {
    document.body.classList.add('game-ready');
  }
});
```

Production code must validate both `event.origin` and `event.source`. Do not use `'*'` as the target origin for production messages. The message schema should contain only non-sensitive state; the game must not trust arbitrary commands from the parent page.

### 17.7 Direct Canvas Integration

An advanced host may mount the Emscripten application directly into its own DOM instead of using an iframe. This provides tighter visual integration but couples the host page to generated runtime details and increases the risk of CSS, lifecycle, routing, and JavaScript conflicts.

Conceptual ES-module integration:

```html
<canvas id="game-canvas" tabindex="0" aria-label="Jungle Adventure game"></canvas>

<script type="module">
  import createGame from '/game/game.mjs';

  const canvas = document.querySelector('#game-canvas');
  const game = await createGame({
    canvas,
    locateFile: (name) => `/game/${name}`,
    print: (message) => console.log(`[game] ${message}`),
    printErr: (message) => console.error(`[game] ${message}`)
  });
</script>
```

This path requires an Emscripten modularized ES-module build, documented initialization and shutdown behavior, stable generated-file locations, and testing with the host site's bundler and Content Security Policy. Use it only when seamless DOM integration is more important than isolation. The iframe remains the supported default.

### 17.8 Cross-Origin Embedding

If the website and game are hosted on different origins, for example `www.example.com` and `games.example-cdn.com`:

- The game response must permit framing. `X-Frame-Options` and the Content Security Policy `frame-ancestors` directive must not block the intended host.
- Prefer an allowlist such as `frame-ancestors https://www.example.com` rather than permitting every site.
- Assets fetched from a different origin than `game/index.html` require suitable CORS response headers.
- Parent/child communication must use `postMessage()` with exact origin validation.
- HTTPS pages must not load game files over insecure HTTP.
- Test storage and caching in browsers that restrict third-party iframe storage.

The MVP must remain single-threaded in the browser. If Emscripten pthreads are introduced later, `SharedArrayBuffer` requires cross-origin isolation headers such as COOP and COEP. Those headers affect both embedding and subresources and require a separate deployment review.

### 17.9 HTTP Headers, Compression, and Caching

The static host must serve correct content types:

| Extension | Content-Type |
| --- | --- |
| `.html` | `text/html; charset=utf-8` |
| `.js`, `.mjs` | `application/javascript; charset=utf-8` |
| `.wasm` | `application/wasm` |
| `.data` | `application/octet-stream` |
| `.json` | `application/json; charset=utf-8` |

Deployment rules:

- Serve `.wasm`, JavaScript, JSON, and large text/binary assets with Brotli or gzip compression where effective.
- Preserve the original `Content-Type` when serving precompressed files and set the matching `Content-Encoding`.
- Use long-lived immutable caching for content-hashed `.wasm`, JavaScript, data, and asset files.
- Use short caching or revalidation for the stable `game/index.html` and release manifest so a new deployment is discovered promptly.
- Avoid one very large startup data package. Package only boot-critical assets and asynchronously fetch later screen assets.
- Ensure the host site's Content Security Policy permits the generated Emscripten runtime and WebAssembly execution without broadly weakening unrelated pages.
- Keep source maps out of public release bundles unless intentional; if published, ensure they disclose no private paths or source that should remain internal.

### 17.10 Deployment Workflow

1. Build the `game_web` target with the `web-release` preset and symbols handled according to release policy.
2. Produce the versioned bundle and asset manifest.
3. Run the game directly from a local HTTP server.
4. Run the same build inside the real website iframe.
5. Verify MIME types, compression, cache headers, asset paths, Content Security Policy, and framing policy using browser developer tools.
6. Test cold cache, warm cache, slow network, interrupted download, private browsing, hidden tab, resized iframe, high-DPI display, and WebGL context loss.
7. Test Chrome-based browsers, Firefox, and Safari as both a top-level page and an iframe.
8. Publish to a versioned release path, update the stable route or manifest, and retain the previous known-good release for rollback.

### 17.11 Web Embedding Acceptance Criteria

- `/game/index.html` runs as a standalone page.
- The same build runs inside the documented responsive iframe without modifying the game binary.
- The content page provides a visible Play action and a direct full-page link.
- Loading the article does not download the game until the configured lazy-load or click-to-load condition occurs.
- Clicking the game enables keyboard focus; leaving the game returns normal page scrolling and keyboard behavior.
- Audio begins only after user interaction.
- Fullscreen can be entered and exited from the embedded game.
- Resize, device-pixel-ratio, focus, visibility, and context-loss paths behave predictably.
- WebAssembly and assets are served with correct MIME types, compression, and cache headers.
- Download and initialization failures produce a visible retryable error rather than a blank canvas.
- Both standalone and embedded modes pass the browser test matrix.

## 18. Game Implementation Milestones

Engine implementation is an explicit prerequisite and must complete E0–E7 in [Architecture and Implementation Plan §4](minimal-opengl-3d-engine-architecture-and-implementation-plan.md#4-implementation-milestones). The game milestones below do not redefine engine work. Prototypes may overlap, but a game milestone cannot be accepted until every listed engine dependency is accepted.

### Schedule and Dependencies

| Milestone | Game outcome | Engine dependency | Estimate |
| --- | --- | --- | ---: |
| G0 | Game asset and level integration | E0-E3 asset manifests/load sessions and E5 scene runtime | 2–3 person-weeks |
| G1 | Blockout hero traversal | E1 input/timing and E5 paths plus collision step/slope/grounding | 2–4 person-weeks |
| G2 | Production hero and animation integration | E4 synchronized animation, events, root motion, sockets, and character pipeline | 2–4 person-weeks plus art |
| G3 | One-screen vertical slice | E0-E5, including shader/material extensions, particles, audio, tweens, and quality controls | 3–5 person-weeks plus art |
| G4 | Five-screen playable blockout | G3 | 2–4 person-weeks |
| G5 | Final art, atmosphere, and browser hardening | E6, G4 | 6–10 person-weeks plus art |
| G6 | Polish and release candidate | E7, G5 | 2–4 person-weeks |

Allow at least 20% contingency for browser behavior, animation cleanup, content rework, and integration discoveries. Add the engine estimates from its architecture/implementation plan to the game estimates when planning the whole project, and rebaseline at the engine E2/E4 review points.

### G0: Game Asset and Level Integration

Deliverables:

- Game GLB/texture authoring profiles built on engine loaders.
- Game boot/screen asset groups mapped to engine load sessions with progress, cancellation, retry, and critical/optional failure policy.
- Level JSON schema, game manifest schema, and representative Section 7.2 level.
- Stable naming, units, material, skeleton, animation, screen-ownership, and provenance conventions.
- Game conversion from validated level data into engine scene requests.
- Content validation report with transfer size, decoded memory, joint counts, texture dimensions, references, and screen ownership.

Acceptance:

- A GLB prop requested by logical ID appears in a native game screen.
- The representative level validates and instantiates without gameplay code performing GPU or GLB parsing.
- Invalid content reports a file, field/asset ID, and actionable reason.
- Unchanged inputs produce the same logical manifest and hashes.

### G1: Blockout Hero Traversal

Deliverables:

- Game-owned hero states for idle, run, jump, fall, climb, ledge, interact, and fail.
- Engine kinematic collision/path/input integration.
- Engine step/slope/grounding configuration plus game-owned moving-platform, coyote-time, input-buffer, jump, ledge, and head-clearance policy.
- A test course covering ground, slope, step, ceiling, gap, ledge, climb, platform, trigger, and hazard.

Acceptance:

- A placeholder hero traverses a blockout screen at 30-144 Hz presentation rates with fixed-tick-equivalent results.
- Recorded input repeats within documented tolerances.
- The hero cannot tunnel, pull into an occupied ledge destination, or detach from a smooth platform.
- Debug views expose authored shapes, probes, contacts, paths, and state.

### G2: Production Hero and Animation Integration

Deliverables:

- Approved rigged hero GLB and required clip set from the character pipeline.
- Game locomotion/action state graph and data-driven transition tuning.
- Clip synchronization/event/root-motion/socket metadata and authored interaction snap points.
- Footstep, land, pickup, and interaction event-to-audio/gameplay bindings.

Acceptance:

- Every required hero state has an approved clip or documented fallback.
- Game collision remains authoritative; animation cannot move through terrain.
- Locomotion blends do not visibly reset phase, and action events fire once.
- Hands/feet meet authored traversal contacts within the acceptance tolerances.

### G3: One-Screen Vertical Slice

Use Screen 4, Flooded Ruins, unless a review selects another representative screen.

Deliverables include one jump, climb, mechanism, hazard, checkpoint, exit, skinned hero, engine-loaded node animation, game-authored portable foliage/water shaders, engine particles, tweened atmosphere, gapless/faded audio, load-session progress/error states, runtime quality controls, native build, and browser build using the same logical content.

Acceptance:

- A first-time player can read and complete the screen, fail/respawn, and exit without developer tools.
- The slice meets its frame, residency, and assigned delivery budgets.
- No game rule or game asset reference is added to the engine.
- Engine smoke/lab samples remain green after integration.

### G4: Five-Screen Playable Blockout

Deliverables:

- All five sequential screens, bounds, collision, triggers, mechanisms, interactables, hazard types, checkpoint, exit, neighbor preload rules, and per-screen budgets.

Acceptance:

- The complete route works from cold load and checkpoint restart.
- Every transition waits for required collision/level data and stays within resident-screen budgets.
- Placeholder presentation is sufficient for navigation and gameplay readability.

### G5: Final Art, Atmosphere, and Browser Hardening

Deliverables:

- Production backgrounds, 3D props, foliage, particles, water, mist, color treatment, final hero integration, optimized asset packages, reduced-atmosphere profile, and complete web deployment from Section 17.
- Game effect presets and shader packages pass the engine's portable material, particle, and quality-transition laboratories on native and browser targets.
- Browser focus, audio unlock, loading/retry, resizing, standalone, iframe, caching, and supported-browser validation.

Acceptance:

- Every screen meets art/readability criteria and performance budgets.
- The same web bundle passes standalone and embedded acceptance.
- A static host serves correct MIME, compression, cache, CSP, and framing behavior.

### G6: Polish and Release Candidate

Deliverables:

- Final sound/music mix, pause/settings, volume, quality, UI scale, reduced-atmosphere option, final profiling, known issues, licenses, provenance report, release manifest, and rollback instructions.

Acceptance:

- Native and browser packages are reproducible from a tagged clean checkout.
- At least four of five first-time testers complete the demo without intervention.
- No release-blocking crash, missing collision, broken checkpoint, unhandled load failure, engine-contract violation, or unapproved asset remains.

## 19. Implementation Order

1. Implement and accept engine milestones E0–E5 from the engine architecture/implementation plan; validate E3/E5 integration early with throwaway game fixtures.
2. Complete G0 so game content can be validated, identified, and instantiated through public engine APIs.
3. Complete G1 with placeholder assets on the controller test course.
4. Produce and integrate the hero through G2 while controller tuning continues.
5. Complete and measure the G3 vertical slice before multiplying content.
6. Re-run the engine's neutral smoke, material, animation, path/collision, and particle samples after game integration.
7. Expand to the G4 five-screen blockout.
8. Complete engine E6 and game G5 browser/content hardening together.
9. Accept engine E7, then finish G6 and package the release.

This order separates reusable runtime work from game policy, validates the risky hero/animation/browser seams early, and uses the vertical slice to prevent five-screen rework.

## 20. Game Testing Requirements

Engine unit, render, GLB, animation, path, collision, particle, audio, quality, architecture, performance, and browser-runtime tests are defined in [Architecture and Implementation Plan §6](minimal-opengl-3d-engine-architecture-and-implementation-plan.md#6-testing-and-verification-plan). Game CI consumes those passing artifacts and adds the tests below.

### 20.1 Game Unit and Integration Tests

- Input buffers, coyote time, jump limits, state transitions, checkpoint rules, hazard cooldowns, and screen progression.
- Level schema/conversion: valid data, missing field, duplicate ID, unresolved asset/neighbor/spawn, invalid bounds, and future schema version.
- Game manifest screen ownership, dependencies, declared memory, provenance, and logical-ID stability.
- Hero state graph to animator parameters/events, including loop wrap and one-shot suppression.
- Screen preload/activation/unload, including delayed/failing dependencies and boundary blocking.
- Asset load-session grouping, progress presentation, cancellation on abandoned transitions, retry, and stale-completion suppression.
- Moving mechanism activation, path-event handling, and game response to achieved collision-safe motion.
- Game shader/material parameter bindings, particle event bindings, reduced-atmosphere classification, and fixed/presentation tween selection.
- Tests use fixed seeds and report seed, logical ID, fixed tick, expected value, and actual value.

### 20.2 Functional Tests

- Move, jump, climb, ledge, interact, pickup, moving platform, hazard, checkpoint, transition, exit, pause, and restart.
- Terrain cannot be crossed and visual meshes are never used as authoritative gameplay collision.
- Focus loss clears held actions; resume causes no simulation burst or duplicate one-shot.
- Optional ambience failure continues muted; screen-critical data failure blocks entry with a visible retry/error.
- Audio region transitions request engine gapless loops and fades/cross-fades without duplicate playback after pause/resume.
- Native and browser builds load the same logical level IDs and produce equivalent progression.

### 20.3 Architecture and Integration Tests

- Game targets link a separately built engine and include only its public headers.
- Game code contains no raw platform, OpenGL, GLB-parser, or audio-backend calls/types.
- The engine sample suite remains green after every game milestone.
- Runtime game assets are requested by logical ID rather than developer path.
- The game owns hero and jungle policy; reusable facilities are not copied into game utilities.
- Game rendering and effects use public shader-package, material-instance, particle, curve/tween, and quality APIs rather than backend resources.

### 20.4 Visual and Content Tests

- Fixed camera/time screenshots verify each screen's layer order, hero readability, collision-to-visual alignment, prompts, reduced-atmosphere mode, and approved color key.
- Traversable geometry is distinguishable from decoration.
- Foreground occluders do not hide the hero or required route for an extended moment.
- Every external/AI-assisted asset has approved provenance.
- Intentional visual baseline changes require review, not automatic baseline replacement.

### 20.5 Performance Tests

- Two-minute automated traversal reports median/p95/p99/max frame time, draw calls, triangles, texture/resident memory, Wasm/native high-water marks, dropped simulation time, and transition hitches.
- Cold/warm startup reports loader, transfer, Wasm compile, engine/game initialization, decode/upload, and Ready.
- Results use the declared reference hardware, resolution, quality, and build.
- Each game milestone compares against the previous accepted route and the engine's accepted smoke baseline.

### 20.6 Browser and Embedding Tests

- Supported Chrome/Chromium, Firefox, and Safari profiles.
- Standalone and responsive iframe modes plus click-to-load on a representative article.
- Focus acquisition/release, keyboard scrolling return, audio unlock, fullscreen, resize, DPR, visibility, context loss, and retry.
- Correct MIME, compression, cache, CSP, and framing headers.
- Cold/warm cache, private browsing, throttled/interrupted network, hidden tab, high DPI, and small supported iframe.
- `postMessage` accepts only the expected source, origin, and schema.

### 20.7 Playtest Checks

G3 and G6 playtests record completion, deaths, time per screen, missed prompts, route confusion, animation/contact defects, and performance complaints. Repeated observations outrank isolated preference. G6 requires at least five first-time testers.

## 21. Acceptance Criteria for the Demo

The demo is implementation-complete when:

- Engine implementation milestone E7 and all [engine acceptance criteria](minimal-opengl-3d-engine-architecture-and-implementation-plan.md#7-engine-acceptance-criteria) are accepted for the revision linked by the game.
- The native/browser support matrix in Section 3 passes.
- A player can complete all five screens, including required movement, mechanism, pickup, hazards, checkpoint, and exit.
- Every required hero state has an approved animation or documented fallback; steady locomotion has no repeated foot slide longer than 150 ms, and authored contacts land within 10 cm.
- Every screen passes readability, layer, color-key, atmosphere, provenance, and content-validation checks.
- The assembled game meets Section 12 frame, residency, memory, transition, and delivery budgets.
- Native and web builds use the same logical level data and asset IDs.
- No runtime step depends on AI or unvalidated DCC/source content.
- Debug builds expose game state, collision, triggers, paths, active screen, asset failures, and engine performance counters.
- The standalone and iframe builds meet Section 17.11.
- Clean tagged builds produce reproducible candidate artifacts and passing CI reports.
- At least four of five first-time G6 testers complete the demo without developer intervention.

## 22. Key Risks and Mitigations

| Risk | Likelihood | Impact | Early signal | Mitigation/contingency |
| --- | --- | --- | --- | --- |
| Engine foundation misses a required game use case | Medium | High | G0/G1 needs private APIs or copied utilities | Add a neutral engine fixture and amend the engine contract before building a game-only workaround |
| Browser startup exceeds 10 seconds | High | High | Screen 1 payload exceeds 25 MiB at G3 | Split packages, compress textures, click-to-load, reduce backgrounds/animation, preload neighbors later |
| Browser memory exhaustion | Medium | High | Declared residency or heap exceeds budget | Reject over-budget manifests, unload previous screen, reduce textures/particles, show a controlled error |
| Animation production becomes critical path | High | High | Required clips lack approved rig test by G1 | Use placeholders, prioritize traversal contacts, reduce variants before required states |
| External/AI asset rights are unclear | Medium | High | Missing provenance or service terms | Quarantine from release and replace; provenance validation is release-blocking |
| Character feels unresponsive | Medium | High | Players cite delayed jumps or missed buffers | Keep controller authoritative, instrument intent-to-state timing, tune at G1/G3 |
| Screen streaming causes gaps or hitches | Medium | High | Neighbor not ready near transition | Hold at safe boundary, reduce package, preload earlier, never activate visuals without collision |
| Atmosphere hides gameplay or costs frame time | High | Medium | Readability failures or p95 regression | Reduced-atmosphere profile, density scaling, occluder fading, per-screen effect budgets |
| Safari focus/audio/context differs | Medium | Medium | Browser matrix fails at G3/G5 | Explicit Play gesture, lifecycle tests, retry/restart path, degrade optional effects |
| Handwritten JSON slows authoring | Medium | Medium | Repeated errors or >1 hour per iteration | Improve schema diagnostics/preview; add a small tool only after G3 proves the workflow |
| Solo schedule overruns | High | High | Two milestones exceed upper estimate | Cut optional polish/variants, preserve engine and vertical-slice quality, reforecast with contingency |

Risk review occurs at every milestone exit. Any active high-impact signal receives an owner and dated mitigation task.

## 23. Resolved Game Decisions and Change Control

Engine baseline decisions are maintained only in the [engine specification](minimal-opengl-3d-engine-specification.md). The game baseline is:

| Topic | MVP decision |
| --- | --- |
| Presentation | Side-on 2.5D with real 3D actors/props and layered backgrounds |
| Camera | Orthographic; one bounded rail per screen with authored transitions |
| Gameplay plane | X/Y movement; Z used for visual composition |
| Input | Keyboard actions; gamepad/touch deferred |
| Player movement | Game-owned state machine using engine 2D kinematic collision |
| Moving mechanisms | Engine paths/collision with game-owned activation and consequences |
| Level authoring | Versioned JSON plus validation/preview; no general editor before G3 |
| 3D delivery | Game content exported as validated GLB and requested by logical ID |
| Screen residency | Current screen plus at most one transition neighbor |
| Web presentation | Same-origin responsive iframe plus direct standalone URL |
| Runtime AI | None |
| Save/progression | Session checkpoint only; persistent saves deferred |

Deferred game decisions include combat, inventory, perspective gameplay camera, mobile/touch, gamepad, localization, persistent saves, multiple characters, procedural levels, and a general editor.

A baseline change requires a short decision record containing context, options, choice, consequences, affected engine/game milestones, and budget changes. Ordinary implementation choices that preserve these contracts need no record.

## 24. Recommended Next Sprint

Project execution starts from the earliest incomplete [engine implementation milestone](minimal-opengl-3d-engine-architecture-and-implementation-plan.md#4-implementation-milestones). Engine scheduling and task decomposition belong in that plan.

Once engine E3 static-asset loading and the necessary E5 scene hooks are usable, run a one-to-two-week game integration sprint.

Sprint goal: prove that game-owned level data can request engine-owned assets and produce one navigable, validated jungle blockout without private engine APIs.

Tasks:

1. Create the game targets and boundary checks from Section 16.
2. Define level and game-manifest schemas with stable logical IDs.
3. Implement checked JSON-to-game conversion and actionable diagnostics.
4. Author one blockout screen, spawn, ground collision, transition trigger, camera rail, and GLB prop.
5. Request the prop through the engine asset manager; do not parse GLB in game code.
6. Instantiate engine scene, collision, camera/path, and debug components from game data.
7. Add placeholder left/right movement using public input and collision APIs.
8. Add asset/level validation and a cold-load integration test.
9. Record startup, residency, draw-call, and frame-time measurements.
10. Re-run the engine smoke and path/collision samples.

Sprint acceptance:

- The engine still builds and runs without the game.
- The game loads one validated screen on native desktop.
- One engine-loaded GLB prop renders, the placeholder can move on authored collision, and camera/path debug is visible.
- Invalid IDs and missing critical data produce visible actionable errors.
- Game code contains no raw OpenGL, platform, parser, or backend dependency.
- Measurements and integration gaps are recorded before G0 scope expands.

## 25. Sources Consulted

Engine-specific standards and library sources are maintained in [Engine Specification §22](minimal-opengl-3d-engine-specification.md#22-sources). Character-production sources are maintained in the [character pipeline](main-character-full-body-animation-pipeline.md).

Game deployment and authoring references:

- Blender glTF import/export manual: https://docs.blender.org/manual/en/latest/addons/import_export/scene_gltf2.html
- MediaPipe Pose Landmarker: https://developers.google.com/edge/mediapipe/solutions/vision/pose_landmarker
- Emscripten deployment guidance: https://emscripten.org/docs/compiling/Deploying-Pages.html
- Emscripten file packaging: https://emscripten.org/docs/porting/files/packaging_files.html
- Emscripten modularized output: https://emscripten.org/docs/compiling/Modularized-Output.html
- MDN iframe reference: https://developer.mozilla.org/docs/Web/HTML/Reference/Elements/iframe
- MDN `window.postMessage()`: https://developer.mozilla.org/docs/Web/API/Window/postMessage
- MDN CSP `frame-ancestors`: https://developer.mozilla.org/docs/Web/HTTP/Headers/Content-Security-Policy/frame-ancestors
