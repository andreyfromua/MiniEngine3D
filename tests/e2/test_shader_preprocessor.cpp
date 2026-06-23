#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/render.hpp>

#include <string>

using namespace mgl3d;

static bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

TEST_CASE("Preprocessor expands includes and injects desktop prologue") {
    RenderSystem render;
    render.set_shader_source("common.glsl", "float helper() { return 1.0; }\n");
    render.set_shader_source(
        "main.vert",
        "#include \"common.glsl\"\nvoid main() { gl_Position = vec4(helper()); }\n");

    std::string out;
    const Status status = render.preprocess_shader(
        "main.vert", ShaderStage::Vertex, VariantSelection{}, /*web=*/false, out);
    REQUIRE(status.is_ok());
    CHECK(contains(out, "#version 330 core"));
    CHECK(contains(out, "#define MGL3D_VERTEX_STAGE 1"));
    CHECK(contains(out, "float helper()"));
    CHECK(contains(out, "void main()"));
    // The include directive itself is replaced by the included body.
    CHECK_FALSE(contains(out, "#include"));
}

TEST_CASE("Preprocessor injects the WebGL2 prologue and precision") {
    RenderSystem render;
    render.set_shader_source("frag.frag", "out vec4 c;\nvoid main() { c = vec4(1.0); }\n");

    std::string out;
    const Status status = render.preprocess_shader(
        "frag.frag", ShaderStage::Fragment, VariantSelection{}, /*web=*/true, out);
    REQUIRE(status.is_ok());
    CHECK(contains(out, "#version 300 es"));
    CHECK(contains(out, "precision highp float;"));
    CHECK(contains(out, "#define MGL3D_WEB 1"));
}

TEST_CASE("Preprocessor injects variant defines") {
    RenderSystem render;
    render.set_shader_source("v.vert", "void main() {}\n");
    VariantSelection variant;
    variant.options.push_back({"USE_NORMAL_MAP", "1"});

    std::string out;
    const Status status =
        render.preprocess_shader("v.vert", ShaderStage::Vertex, variant, false, out);
    REQUIRE(status.is_ok());
    CHECK(contains(out, "#define USE_NORMAL_MAP 1"));
}

TEST_CASE("Recursive includes are rejected with a mapped diagnostic") {
    RenderSystem render;
    render.set_shader_source("a.glsl", "#include \"b.glsl\"\n");
    render.set_shader_source("b.glsl", "#include \"a.glsl\"\n");

    std::string out;
    const Status status =
        render.preprocess_shader("a.glsl", ShaderStage::Vertex, VariantSelection{}, false, out);
    CHECK_FALSE(status.is_ok());
    REQUIRE_FALSE(render.last_diagnostics().empty());
    CHECK(contains(render.last_diagnostics().front().message, "Recursive"));
}

TEST_CASE("Missing includes are rejected with a mapped diagnostic") {
    RenderSystem render;
    render.set_shader_source("entry.vert", "#include \"absent.glsl\"\n");

    std::string out;
    const Status status =
        render.preprocess_shader("entry.vert", ShaderStage::Vertex, VariantSelection{}, false, out);
    CHECK_FALSE(status.is_ok());
    REQUIRE_FALSE(render.last_diagnostics().empty());
    CHECK(contains(render.last_diagnostics().front().message, "not found"));
}
