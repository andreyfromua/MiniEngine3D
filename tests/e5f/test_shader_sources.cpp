#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
#include <mgl3d/render.hpp>

using namespace mgl3d;

static RenderSystem make_renderer_with_builtins() {
    RenderSystem renderer;
    Status s = renderer.register_built_in_shaders();
    REQUIRE(s.is_ok());
    return renderer;
}

TEST_CASE("mgl3d.standard vertex shader preprocesses without error") {
    auto renderer = make_renderer_with_builtins();
    std::string out;
    Status s = renderer.preprocess_shader(
        "mgl3d.standard.vert", ShaderStage::Vertex, {}, false, out);
    CHECK(s.is_ok());
    CHECK_FALSE(out.empty());
    CHECK(renderer.last_diagnostics().empty());
}

TEST_CASE("mgl3d.standard fragment shader expands lighting and colorspace") {
    auto renderer = make_renderer_with_builtins();
    std::string out;
    Status s = renderer.preprocess_shader(
        "mgl3d.standard.frag", ShaderStage::Fragment, {}, false, out);
    CHECK(s.is_ok());
    CHECK(out.find("eval_pbr_direct")  != std::string::npos);
    CHECK(out.find("srgb_to_linear")   != std::string::npos);
}

TEST_CASE("mgl3d.unlit vertex shader preprocesses cleanly") {
    auto renderer = make_renderer_with_builtins();
    std::string out;
    Status s = renderer.preprocess_shader(
        "mgl3d.unlit.vert", ShaderStage::Vertex, {}, false, out);
    CHECK(s.is_ok());
}

TEST_CASE("mgl3d.unlit fragment shader expands colorspace") {
    auto renderer = make_renderer_with_builtins();
    std::string out;
    Status s = renderer.preprocess_shader(
        "mgl3d.unlit.frag", ShaderStage::Fragment, {}, false, out);
    CHECK(s.is_ok());
    CHECK(out.find("srgb_to_linear") != std::string::npos);
}

TEST_CASE("mgl3d.shadow_depth shaders preprocess cleanly") {
    auto renderer = make_renderer_with_builtins();
    std::string v_out, f_out;
    CHECK(renderer.preprocess_shader("mgl3d.shadow_depth.vert", ShaderStage::Vertex, {}, false, v_out).is_ok());
    CHECK(renderer.preprocess_shader("mgl3d.shadow_depth.frag", ShaderStage::Fragment, {}, false, f_out).is_ok());
}

TEST_CASE("mgl3d.debug_draw shaders preprocess cleanly") {
    auto renderer = make_renderer_with_builtins();
    std::string v_out, f_out;
    CHECK(renderer.preprocess_shader("mgl3d.debug_draw.vert", ShaderStage::Vertex, {}, false, v_out).is_ok());
    CHECK(renderer.preprocess_shader("mgl3d.debug_draw.frag", ShaderStage::Fragment, {}, false, f_out).is_ok());
}

TEST_CASE("mgl3d.particle shaders preprocess cleanly") {
    auto renderer = make_renderer_with_builtins();
    std::string v_out, f_out;
    CHECK(renderer.preprocess_shader("mgl3d.particle.vert", ShaderStage::Vertex, {}, false, v_out).is_ok());
    CHECK(renderer.preprocess_shader("mgl3d.particle.frag", ShaderStage::Fragment, {}, false, f_out).is_ok());
    CHECK(f_out.find("particle_shape_mask") != std::string::npos);
    CHECK(f_out.find("u_premultiplied") != std::string::npos);
}

TEST_CASE("post-processing shaders preprocess cleanly") {
    auto renderer = make_renderer_with_builtins();
    const char* shaders[] = {
        "mgl3d.fullscreen.vert",
        "mgl3d.tonemap.frag",
        "mgl3d.bloom_threshold.frag",
        "mgl3d.bloom_blur.frag",
        "mgl3d.bloom_composite.frag",
        "mgl3d.composite.frag",
        "mgl3d.fxaa.frag",
    };
    const ShaderStage stages[] = {
        ShaderStage::Vertex,
        ShaderStage::Fragment,
        ShaderStage::Fragment,
        ShaderStage::Fragment,
        ShaderStage::Fragment,
        ShaderStage::Fragment,
        ShaderStage::Fragment,
    };
    for (std::size_t i = 0; i < 7; ++i) {
        std::string out;
        Status s = renderer.preprocess_shader(shaders[i], stages[i], {}, false, out);
        CHECK_MESSAGE(s.is_ok(), shaders[i]);
    }
}

TEST_CASE("tonemap fragment expands sRGB conversion inline") {
    auto renderer = make_renderer_with_builtins();
    std::string out;
    (void)renderer.preprocess_shader("mgl3d.tonemap.frag", ShaderStage::Fragment, {}, false, out);
    CHECK(out.find("linear_to_srgb") != std::string::npos);
}

TEST_CASE("shadow fragment preprocesses inside standard with WITH_SHADOW define") {
    auto renderer = make_renderer_with_builtins();
    VariantSelection variant;
    variant.options = {{"SHADOW", "1"}};
    std::string out;
    Status s = renderer.preprocess_shader(
        "mgl3d.standard.frag", ShaderStage::Fragment, variant, false, out);
    CHECK(s.is_ok());
    CHECK(out.find("sample_shadow_atlas_pcf") != std::string::npos);
}

TEST_CASE("preprocessor outputs WebGL2 prologue when web=true") {
    auto renderer = make_renderer_with_builtins();
    std::string out;
    (void)renderer.preprocess_shader(
        "mgl3d.unlit.vert", ShaderStage::Vertex, {}, true, out);
    CHECK(out.find("#version 300 es") != std::string::npos);
}

TEST_CASE("preprocessor outputs desktop prologue when web=false") {
    auto renderer = make_renderer_with_builtins();
    std::string out;
    (void)renderer.preprocess_shader(
        "mgl3d.unlit.vert", ShaderStage::Vertex, {}, false, out);
    CHECK(out.find("#version 330 core") != std::string::npos);
}
