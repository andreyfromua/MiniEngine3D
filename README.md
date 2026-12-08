# MGL3D

MGL3D is the working implementation of the minimal, portable, reusable OpenGL 3D engine specified in [minimal-opengl-3d-engine-specification.md](docs/minimal-opengl-3d-engine-specification.md).

E0 provides:

- A C++20 shared native engine library and browser-linkable static library with public headers under `mgl3d/`.
- Native GLFW/OpenGL 3.3 Core context creation with GLAD loading.
- Emscripten/WebGL2 context creation through the same application lifecycle.
- A portable GLSL 330/GLSL ES 300 smoke shader and standalone triangle application.
- CMake install/export packaging and public-boundary checks.

## Cleaning generated files

Run `make clean-preview` to list generated outputs, or `make clean` to remove
configured `build/` and `build-*/` trees, object files, Python bytecode, CTest
logs, `.DS_Store` files, and generated `imgui.ini` settings. Stop running apps
and development servers first. Cleanup preserves source files and runtime GLB
models; rebuilding afterward requires configuring CMake again and restoring
its fetched dependencies. Python 3 is required for the cleanup script.

GLB files under `apps/*/assets/` are runtime inputs, not compiled artifacts.
The modified Mixamo Ninja character is excluded from Git and must be supplied
locally for the playable demo and showcase scenes. See
[character setup and redistribution notes](apps/platformer_playable_demo/assets/README.md).
Cleanup preserves these local models.

Project collaborators can obtain the original character from the private
[MiniEngine3DAssets](https://github.com/andreyfromua/MiniEngine3DAssets) repository;
see the [private asset setup instructions](apps/platformer_playable_demo/assets/README.md#private-assets-for-project-collaborators).
Public users can supply their own character without access to that repository.

## Native build

Prerequisites are CMake 3.25+, a C++20 compiler, GLFW 3.4 or dependency-fetch access, Python with Jinja2, and Git. GLAD 2.0.8 is generated from its pinned source revision during configuration. When the Python that CMake finds lacks Jinja2, point it at one that has it with `-DPython_EXECUTABLE=/path/to/python`.

On Ubuntu 24.04 (tested with GCC 13 on ARM64), the distribution's GLFW is 3.3, so configuration fetches and builds GLFW 3.4, which needs the X11 and Wayland headers:

```sh
sudo apt install build-essential cmake ninja-build python3-jinja2 \
  libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev \
  libxkbcommon-dev libwayland-dev wayland-protocols libgl-dev
```

Tests that open a window need a display; from an SSH session, set `DISPLAY` and `XAUTHORITY` to the logged-in desktop session's values.

1. Configure with `cmake --preset native-debug`.
2. Build with `cmake --build --preset native-debug`.
3. Verify with `ctest --preset native-debug`.
4. Run interactively with `build/native-debug/apps/engine_smoke/engine_smoke`.

Use `--hidden --no-vsync --frames 3` for a bounded native smoke run.

When the pinned GLAD source cannot be downloaded, macOS developers can configure with `-DMGL3D_USE_APPLE_SYSTEM_OPENGL=ON`. This uses exported Apple OpenGL symbols only as an offline development fallback; it does not satisfy the E0 GLAD release gate.


## Using the engine from another project

Add it with FetchContent (or `add_subdirectory`) and link `MGL3D::mgl3d`:

```cmake
include(FetchContent)
FetchContent_Declare(mgl3d
    GIT_REPOSITORY git@github.com:andreyfromua/MiniEngine3D.git
    GIT_TAG <commit>)
FetchContent_MakeAvailable(mgl3d)
target_link_libraries(my_app PRIVATE MGL3D::mgl3d)
```

As a subproject the engine builds only the library: `MGL3D_BUILD_SAMPLES` and
`MGL3D_BUILD_TESTS` default to on only when it is the top-level project.
`MGL3D_BUILD_IMGUI` (on by default) provides `mgl3d_imgui`, Dear ImGui with
the GLFW and OpenGL 3 backends, for applications that draw their own panels in
`Application::on_imgui`. To work on the engine and an application together,
point FetchContent at a local checkout with
`-DFETCHCONTENT_SOURCE_DIR_MGL3D=/path/to/MiniEngine3D`.

## Standalone applications

### engine_smoke

Minimal lifecycle smoke test — confirms the engine starts, runs, and shuts down cleanly.

```sh
cmake --build build/native-debug --target engine_smoke
./build/native-debug/apps/engine_smoke/engine_smoke
./build/native-debug/apps/engine_smoke/engine_smoke --hidden --no-vsync --frames 60
```

### particle_lab

Headless particle system laboratory (no window required). Exercises emitter resources, lifecycle, quality tiers, burst scheduling, and the particle-to-renderer render bridge.

```sh
cmake --build build/native-debug --target particle_lab
./build/native-debug/apps/particle_lab/particle_lab
```

### engine_showcase

Interactive engine showcase demonstrating the full public API surface: model loading, skeletal animation, PBR lighting, particle effects, material/quality control, and live diagnostics. Requires a display. Dear ImGui panels are available on native builds.

The configured scenes require a locally supplied character; follow the
[character setup instructions](apps/platformer_playable_demo/assets/README.md)
before launching them.

```sh
cmake --build build/native-debug --target engine_showcase
# Run the configured scene after supplying its local character:
./build/native-debug/apps/engine_showcase/engine_showcase
# Load a GLB model:
./build/native-debug/apps/engine_showcase/engine_showcase --model path/to/model.glb
# Headless bounded run (CI-safe):
./build/native-debug/apps/engine_showcase/engine_showcase --hidden --no-vsync --frames 120
```

**Keyboard controls:**

| Key | Action |
|-----|--------|
| Mouse drag (left) | Orbit camera |
| Mouse drag (right) | Pan target |
| Mouse scroll | Zoom |
| W A S D | Move camera target |
| Space | Play / pause animation |
| ← → | Seek animation ±1 s |
| ↑ ↓ | Increase / decrease playback speed |
| L | Toggle loop mode |
| N / P | Next / previous animation clip |
| F | Trigger particle burst |
| Q / E | Decrease / increase particle density tier |
| F1 | Toggle diagnostic overlay |
| F2 | Toggle lighting panel |
| F3 | Toggle animation panel |
| F4 | Toggle particle panel |
| R | Reset camera |
| Escape | Exit |

## Browser build

Install and activate Emscripten SDK 5.0.3 so `EMSDK` points to its root, then:

1. Configure with `cmake --preset browser-debug`.
2. Build with `cmake --build --preset browser-debug`.
3. Serve `build/browser-debug/apps/engine_smoke/` from an HTTP server and open `engine_smoke.html`.

The page publishes `MGL3D_READY` to the console, sets `data-mgl3d-ready="true"` on the document body, and dispatches a `mgl3d-ready` browser event.

## Tests

```sh
# Run all tests:
ctest --preset native-debug

# Run only E6 tests:
ctest --preset native-debug -L e6
```

## Installed-package consumer

Install MGL3D to a staging prefix, then configure `tests/e0/consumer` with `CMAKE_PREFIX_PATH` pointing at that prefix. The consumer uses only `find_package(MGL3D)` and `MGL3D::mgl3d`.

## License

The project's original engine and application code and accompanying documentation
are licensed under the [MIT License](LICENSE), copyright (c) 2026 Andrii Zaikin.

Third-party components retain their own terms; see [Third-Party Notices](THIRD_PARTY_NOTICES.md).
This code license does not grant rights to models, textures, or third-party
font-derived graphics. The modified Mixamo Ninja is excluded from the repository;
see [character asset setup and distribution notes](apps/platformer_playable_demo/assets/README.md).
