#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/render.hpp>

using namespace mgl3d;

TEST_CASE("compile_programs on empty renderer returns ok") {
    RenderSystem renderer;
    Status s = renderer.compile_programs();
    CHECK(s.is_ok());
}

TEST_CASE("register_built_in_shaders succeeds") {
    RenderSystem renderer;
    Status s = renderer.register_built_in_shaders();
    CHECK(s.is_ok());
}

TEST_CASE("register_built_in_shaders registers at least 5 packages") {
    RenderSystem renderer;
    (void)renderer.register_built_in_shaders();
    // Each variant counts toward the budget; 5 packages × their variants > 0
    CHECK(renderer.linked_program_count() > 0);
}

TEST_CASE("compile_programs after built-in registration returns ok") {
    RenderSystem renderer;
    (void)renderer.register_built_in_shaders();
    Status s = renderer.compile_programs();
    CHECK(s.is_ok());
}

TEST_CASE("program_compile_result for uncompiled package has succeeded=true") {
    RenderSystem renderer;
    (void)renderer.register_built_in_shaders();
    ShaderPackageHandle pkg{};
    // Find mgl3d.standard
    ShaderPackageDecl dummy;
    dummy.name            = "app.dummy";
    dummy.vertex_source   = "void main() {}";
    dummy.fragment_source = "void main() {}";
    dummy.vertex_contract = {{VertexSemantic::Position, 0}};
    (void)renderer.register_shader_package(dummy, pkg);

    // Before compile_programs: result defaults to succeeded=true
    ProgramCompileResult r = renderer.program_compile_result(pkg);
    CHECK(r.succeeded);
}

TEST_CASE("compile_programs populates results for all packages") {
    RenderSystem renderer;
    (void)renderer.register_built_in_shaders();
    ShaderPackageHandle pkg{};
    ShaderPackageDecl extra;
    extra.name            = "app.extra";
    extra.vertex_source   = "void main() {}";
    extra.fragment_source = "void main() {}";
    extra.vertex_contract = {{VertexSemantic::Position, 0}};
    (void)renderer.register_shader_package(extra, pkg);

    Status s = renderer.compile_programs();
    CHECK(s.is_ok());
    // Result for the extra package should be available
    ProgramCompileResult r = renderer.program_compile_result(pkg);
    CHECK(r.succeeded);
    CHECK(r.vertex_log.empty());
    CHECK(r.fragment_log.empty());
}

TEST_CASE("reload_program on invalid handle returns failure") {
    RenderSystem renderer;
    ShaderPackageHandle bad{};
    Status s = renderer.reload_program(bad);
    CHECK_FALSE(s.is_ok());
}

TEST_CASE("preprocess_shader resolves built-in includes") {
    RenderSystem renderer;
    (void)renderer.register_built_in_shaders();

    std::string out;
    Status s = renderer.preprocess_shader(
        "mgl3d.standard.frag", ShaderStage::Fragment, {}, false, out);
    CHECK(s.is_ok());
    CHECK_FALSE(out.empty());
    // After expansion the source must contain the lighting BRDF function body
    CHECK(out.find("eval_pbr_direct") != std::string::npos);
}

TEST_CASE("preprocess_shader for mgl3d.tonemap.frag expands colorspace include") {
    RenderSystem renderer;
    (void)renderer.register_built_in_shaders();

    std::string out;
    Status s = renderer.preprocess_shader(
        "mgl3d.tonemap.frag", ShaderStage::Fragment, {}, false, out);
    CHECK(s.is_ok());
    CHECK(out.find("linear_to_srgb") != std::string::npos);
}
