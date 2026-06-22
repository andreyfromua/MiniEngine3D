#include <mgl3d/mgl3d.hpp>

int main() {
    static_assert(mgl3d::version_major == 0);
    mgl3d::EngineConfig config;
    return config.fixed_step_seconds > 0.0 ? 0 : 1;
}

