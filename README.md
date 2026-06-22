# MGL3D

MGL3D is the working implementation of the minimal, portable, reusable OpenGL 3D engine specified in [minimal-opengl-3d-engine-specification.md](minimal-opengl-3d-engine-specification.md).

E0 provides:

- A C++20 shared native engine library and browser-linkable static library with public headers under `mgl3d/`.
- Native GLFW/OpenGL 3.3 Core context creation with GLAD loading.
- Emscripten/WebGL2 context creation through the same application lifecycle.
- A portable GLSL 330/GLSL ES 300 smoke shader and standalone triangle application.
- CMake install/export packaging and public-boundary checks.

## Native build

Prerequisites are CMake 3.25+, a C++20 compiler, GLFW 3.4 or dependency-fetch access, Python, and Git. GLAD 2.0.8 is generated from its pinned source revision during configuration.

1. Configure with `cmake --preset native-debug`.
2. Build with `cmake --build --preset native-debug`.
3. Verify with `ctest --preset native-debug`.
4. Run interactively with `build/native-debug/apps/engine_smoke/engine_smoke`.

Use `--hidden --no-vsync --frames 3` for a bounded native smoke run.

When the pinned GLAD source cannot be downloaded, macOS developers can configure with `-DMGL3D_USE_APPLE_SYSTEM_OPENGL=ON`. This uses exported Apple OpenGL symbols only as an offline development fallback; it does not satisfy the E0 GLAD release gate.

## Browser build

Install and activate Emscripten SDK 5.0.3 so `EMSDK` points to its root, then:

1. Configure with `cmake --preset browser-debug`.
2. Build with `cmake --build --preset browser-debug`.
3. Serve `build/browser-debug/apps/engine_smoke/` from an HTTP server and open `engine_smoke.html`.

The page publishes `MGL3D_READY` to the console, sets `data-mgl3d-ready="true"` on the document body, and dispatches a `mgl3d-ready` browser event.

## Installed-package consumer

Install MGL3D to a staging prefix, then configure `tests/e0/consumer` with `CMAKE_PREFIX_PATH` pointing at that prefix. The consumer uses only `find_package(MGL3D)` and `MGL3D::mgl3d`.
