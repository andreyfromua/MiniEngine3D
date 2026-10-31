// ============================================================
// platformer_playable_demo — single-scene WebGL2 browser demo (E7)
//
// A thin composition over reused engine_showcase gameplay modules, fixed to the
// infinite-corridor scene. This is the project's browser (WebGL2) target;
// engine_showcase remains a separate, unchanged native app.
//
// Controls: arrows move/jump the hero, WASD/mouse move the camera, Space throws,
// Escape exits (native). See README.md.
// ============================================================

#include <mgl3d/mgl3d.hpp>

#include "platformer_app.hpp"

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

using namespace mgl3d;

namespace {

struct Args {
    bool hidden{false};
    bool no_vsync{false};
    std::uint64_t max_frames{0};
    bool help{false};
    bool error{false};
};

Args parse_args(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg{argv[i]};
        if (arg == "--hidden")        { a.hidden = true; }
        else if (arg == "--no-vsync") { a.no_vsync = true; }
        else if (arg == "--frames") {
            if (i + 1 < argc) { a.max_frames = static_cast<std::uint64_t>(std::stoll(argv[++i])); }
            else { a.error = true; }
        } else if (arg == "--help") { a.help = true; }
        else { std::fprintf(stderr, "Unknown argument: %s\n", argv[i]); a.error = true; }
    }
    return a;
}

}  // namespace

int main(int argc, char** argv) {
    const Args args = parse_args(argc, argv);
    if (args.help) {
        std::puts("platformer_playable_demo [--hidden] [--no-vsync] [--frames N]");
        return 0;
    }
    if (args.error) { return 2; }

    // The demo is fixed to one scene. On web the working directory is the virtual
    // FS root; native runs from the repo root. Both resolve this same path.
    const std::string scene_path = "apps/platformer_playable_demo/scenes/corridor_infinite.json";

    EngineConfig config;
    config.application_name = "MGL3D Platformer Playable Demo";
    config.display_width    = 1280;
    config.display_height   = 720;
    config.window_visible   = !args.hidden;
    config.vertical_sync    = !args.no_vsync;
    config.maximum_frames   = args.max_frames;
    config.clear_color      = {0.05f, 0.07f, 0.12f, 1.0f};

#if defined(__EMSCRIPTEN__)
    // Keep app/engine alive across the async browser main loop.
    static PlatformerApp application{scene_path};
    static Engine engine;
#else
    PlatformerApp application{scene_path};
    Engine engine;
#endif

    const Status status = engine.initialize(application, config);
    if (!status) {
        std::fprintf(stderr, "Engine initialization failed: %s\n", status.message().c_str());
        return 1;
    }
    return engine.run();
}
