#include <type_traits>

#include <mgl3d/mgl3d.hpp>

static_assert(mgl3d::version_major == 0);
static_assert(std::is_final_v<mgl3d::Engine>);
static_assert(!std::is_copy_constructible_v<mgl3d::Engine>);

int main() {
    mgl3d::EngineConfig config;
    return config.application_name.empty() ? 1 : 0;
}

