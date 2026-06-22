#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string_view>

#include <mgl3d/mgl3d.hpp>

namespace {

class SmokeApplication final : public mgl3d::Application {
public:
    mgl3d::Status on_initialize(mgl3d::EngineServices& services) override {
        services_ = &services;
        return mgl3d::Status::success();
    }

    void on_fixed_update(const mgl3d::FixedUpdateContext&) override {}
    void on_frame(const mgl3d::FrameContext&) override {}

    void on_shutdown() noexcept override {
        services_ = nullptr;
    }

private:
    mgl3d::EngineServices* services_{nullptr};
};

bool parse_frame_count(const char* text, std::uint64_t& output) {
    if (text == nullptr || text[0] == '\0') {
        return false;
    }

    errno = 0;
    char* end = nullptr;
    const unsigned long long parsed = std::strtoull(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0') {
        return false;
    }
    if (parsed > std::numeric_limits<std::uint64_t>::max()) {
        return false;
    }
    output = static_cast<std::uint64_t>(parsed);
    return true;
}

bool configure_from_arguments(const int argc, char** argv, mgl3d::EngineConfig& config) {
    for (int index = 1; index < argc; ++index) {
        const std::string_view argument{argv[index]};
        if (argument == "--hidden") {
            config.window_visible = false;
            continue;
        }
        if (argument == "--no-vsync") {
            config.vertical_sync = false;
            continue;
        }
        if (argument == "--frames") {
            if (index + 1 >= argc || !parse_frame_count(argv[index + 1], config.maximum_frames)) {
                std::cerr << "--frames requires a non-negative integer\n";
                return false;
            }
            ++index;
            continue;
        }
        if (argument == "--help") {
            std::cout << "engine_smoke [--hidden] [--no-vsync] [--frames N]\n";
            return false;
        }
        std::cerr << "Unknown argument: " << argument << '\n';
        return false;
    }
    return true;
}

}  // namespace

int main(const int argc, char** argv) {
    mgl3d::EngineConfig config;
    config.application_name = "MGL3D Engine Smoke";

    if (!configure_from_arguments(argc, argv, config)) {
        return 2;
    }

#if defined(__EMSCRIPTEN__)
    static SmokeApplication application;
    static mgl3d::Engine engine;
#else
    SmokeApplication application;
    mgl3d::Engine engine;
#endif

    const mgl3d::Status status = engine.initialize(application, config);
    if (!status) {
        std::cerr << "Engine initialization failed: " << status.message() << '\n';
        return 1;
    }
    return engine.run();
}

