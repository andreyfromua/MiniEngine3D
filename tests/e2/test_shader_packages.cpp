#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/render.hpp>

using namespace mgl3d;

static ShaderPackageDecl basic_package(const std::string& name) {
    ShaderPackageDecl decl;
    decl.name = name;
    decl.vertex_source = "void main() {}";
    decl.fragment_source = "void main() {}";
    decl.vertex_contract.push_back({VertexSemantic::Position, 0});
    decl.vertex_contract.push_back({VertexSemantic::Normal, 1});
    decl.uniform_blocks.push_back({"Frame", 0, true});
    decl.parameters.push_back({"uOpacity", ShaderParamType::Scalar, 1, false,
                               ShaderParamValue::make_scalar(1.0f)});
    decl.texture_slots.push_back({"baseColor", 0, true, false});
    return decl;
}

TEST_CASE("Valid package registers and counts one program") {
    RenderSystem render;
    ShaderPackageHandle handle;
    const Status status = render.register_shader_package(basic_package("lit"), handle);
    REQUIRE(status.is_ok());
    CHECK(handle.is_valid());
    CHECK(render.linked_program_count() == 1);

    ShaderParamDecl param;
    REQUIRE(render.find_parameter(handle, "uOpacity", param));
    CHECK(param.type == ShaderParamType::Scalar);
    CHECK_FALSE(render.find_parameter(handle, "missing", param));
}

TEST_CASE("Package without a Position attribute is rejected") {
    RenderSystem render;
    ShaderPackageDecl decl = basic_package("noposition");
    decl.vertex_contract.clear();
    decl.vertex_contract.push_back({VertexSemantic::Normal, 0});
    ShaderPackageHandle handle;
    CHECK_FALSE(render.register_shader_package(decl, handle).is_ok());
    CHECK_FALSE(render.last_diagnostics().empty());
}

TEST_CASE("Duplicate parameter names are rejected") {
    RenderSystem render;
    ShaderPackageDecl decl = basic_package("dupe");
    decl.parameters.push_back({"uOpacity", ShaderParamType::Scalar, 1, false, {}});
    ShaderPackageHandle handle;
    CHECK_FALSE(render.register_shader_package(decl, handle).is_ok());
}

TEST_CASE("Variant dimensions multiply the program budget") {
    RenderSystem render;
    ShaderPackageDecl decl = basic_package("variants");
    decl.variant_dimensions.push_back({"NORMAL_MAP", {"0", "1"}});
    decl.variant_dimensions.push_back({"SHADOWS", {"0", "1", "2"}});
    ShaderPackageHandle handle;
    REQUIRE(render.register_shader_package(decl, handle).is_ok());
    CHECK(render.linked_program_count() == 6);  // 2 * 3

    int key_a = render.variant_key(handle, {{{"NORMAL_MAP", "0"}, {"SHADOWS", "0"}}});
    int key_b = render.variant_key(handle, {{{"NORMAL_MAP", "1"}, {"SHADOWS", "2"}}});
    CHECK(key_a == 0);
    CHECK(key_b != key_a);

    // Unknown option / unknown dimension produce -1.
    CHECK(render.variant_key(handle, {{{"NORMAL_MAP", "9"}}}) == -1);
    CHECK(render.variant_key(handle, {{{"UNKNOWN", "0"}}}) == -1);
}

TEST_CASE("Variant-budget overflow is rejected with a diagnostic") {
    RenderSystem render;
    CapabilityReport report;
    report.max_linked_programs = 4;  // tighten the budget for the test
    render.set_capability_report(report);

    ShaderPackageDecl decl = basic_package("toomany");
    decl.variant_dimensions.push_back({"A", {"0", "1", "2", "3", "4"}});  // 5 > 4
    ShaderPackageHandle handle;
    CHECK_FALSE(render.register_shader_package(decl, handle).is_ok());
    REQUIRE_FALSE(render.last_diagnostics().empty());
    CHECK(render.linked_program_count() == 0);
}
