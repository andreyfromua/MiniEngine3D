# platformer_playable_demo

A single-scene playable demo (the infinite corridor) and the project's **WebGL2 /
browser** target. It is a thin composition over `engine_showcase`'s gameplay
modules — those translation units are compiled into this target, and
`engine_showcase` itself is left unchanged.

## Architecture

- **`PlatformerApp`** (`platformer_app.*`) — the composition root (GoF *Facade*,
  GRASP *Controller/Creator*): owns and wires the reused systems for one fixed
  scene. No multi-scene registry or scene switcher.
- **`IDemoFrontend`** (`demo_frontend.*`) — a UI/presentation *Strategy* seam so
  the app never branches on platform inline. `make_demo_frontend()` (*Factory*)
  returns `ImGuiDemoFrontend` (native, an *Adapter* over the reused
  `ShowcaseGuiController`) or `NullDemoFrontend` (web/headless, fixed defaults).
- **Reused gameplay** — hero controller + locomotion strategies, lighting,
  particles, crates, shurikens, scene loader, render-submission builder. These
  carry the behavior; this app only composes them.

## Run — native (development)

First [supply a local character model](assets/README.md). The Mixamo Ninja and
its custom animations are not included in a fresh clone.

```bash
cmake -S . -B build
cmake --build build --target platformer_playable_demo
./build/apps/platformer_playable_demo/platformer_playable_demo
```

Headless smoke run (no window, exits after N frames):

```bash
./build/apps/platformer_playable_demo/platformer_playable_demo --hidden --no-vsync --frames 60
```

Controls: **arrows** move / jump the hero, **Space** throws, **WASD + mouse**
move the camera, **F1–F8** toggle panels (native), **Esc** exits.

## Run — browser (WebGL2, the deliverable)

Requires the Emscripten SDK (`emsdk`). Build into a separate directory and serve
over HTTP (WASM + `emscripten_fetch` will not run from `file://`):

Supply the [local character model](assets/README.md) before building; the web
build packages it into the `.data` bundle.

```bash
emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web --target platformer_playable_demo
# emits platformer_playable_demo.{html,js,wasm,data}

emrun build-web/apps/platformer_playable_demo/platformer_playable_demo.html
# or:  python3 -m http.server -d build-web/apps/platformer_playable_demo 8080
#      → http://localhost:8080/platformer_playable_demo.html
```

## Assets

The corridor scene references an environment GLB and a character GLB in `assets/`.
The corridor is tracked; character models are local, Git-ignored inputs. The
modified Mixamo Ninja has been excluded from the repository and its history
because its reusable model/animation files are not licensed for unrestricted
redistribution. See [asset setup, compatible animations, and licensing notes](assets/README.md)
to supply your own character. The native showcase shares these paths.

Native runs read the models directly. The web `--preload-file` bundle embeds the
asset directory, including ignored local models; rebuild after changing assets.

### Known remaining web work (see the E7 plan in the milestones doc)

The browser target **builds, renders, and is interactive** under WebGL2, on
desktop and mobile (verified in headless Chrome):

- **HiDPI / resize** — renders at the display's true resolution (CSS × dpr,
  capped at 2×) with correct aspect, and re-syncs on window resize / orientation
  change.
- **Touch** — a bottom-screen virtual gamepad (◀ ▶ / throw / jump) drives the
  hero on phones; on-screen buttons show on touch devices.
- Desktop: arrows move/jump, Space throws, mouse + WASD move the camera.

Open items:
- **Context-loss recovery** and a real **Web Audio** device (currently stubbed on
  web).
- The `.data` bundle size depends on the supplied character and its textures;
  keep local assets small enough for the intended browser and device.
