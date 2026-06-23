#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/ui.hpp>
#include <mgl3d/render.hpp>

using namespace mgl3d;

TEST_CASE("validate_joint_palette: required <= max is valid") {
    CHECK(UiSystem::validate_joint_palette(64u, 128u));
    CHECK(UiSystem::validate_joint_palette(128u, 128u));
    CHECK(UiSystem::validate_joint_palette(0u, 128u));
}

TEST_CASE("validate_joint_palette: required > max is invalid") {
    CHECK_FALSE(UiSystem::validate_joint_palette(129u, 128u));
    CHECK_FALSE(UiSystem::validate_joint_palette(256u, 128u));
}

TEST_CASE("validate_joint_palette: zero hardware_max — always invalid unless required is 0") {
    // hardware_max=0 means no joints supported at all
    CHECK_FALSE(UiSystem::validate_joint_palette(1u, 0u));
    CHECK(UiSystem::validate_joint_palette(0u, 0u));
}

TEST_CASE("joint_palette_usage_percent: exact fit is 100%") {
    CHECK(UiSystem::joint_palette_usage_percent(128u, 128u) == 100u);
}

TEST_CASE("joint_palette_usage_percent: half is 50%") {
    CHECK(UiSystem::joint_palette_usage_percent(64u, 128u) == 50u);
}

TEST_CASE("joint_palette_usage_percent: over capacity caps at 100%") {
    CHECK(UiSystem::joint_palette_usage_percent(256u, 128u) == 100u);
}

TEST_CASE("joint_palette_usage_percent: zero required is 0%") {
    CHECK(UiSystem::joint_palette_usage_percent(0u, 128u) == 0u);
}

TEST_CASE("joint_palette_usage_percent: zero hardware_max returns 100%") {
    CHECK(UiSystem::joint_palette_usage_percent(1u, 0u) == 100u);
}

TEST_CASE("CapabilityReport.max_joints default is 128") {
    RenderSystem renderer;
    const CapabilityReport& cap = renderer.capabilities();
    CHECK(cap.max_joints == 128);
}

TEST_CASE("validate_joint_palette against CapabilityReport.max_joints") {
    RenderSystem renderer;
    const CapabilityReport& cap = renderer.capabilities();
    const auto hw = static_cast<std::uint32_t>(cap.max_joints);
    CHECK(UiSystem::validate_joint_palette(64u, hw));
    CHECK_FALSE(UiSystem::validate_joint_palette(hw + 1u, hw));
}
