#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/render.hpp>

using namespace mgl3d;

static ShaderPackageHandle register_lit(RenderSystem& render) {
    ShaderPackageDecl decl;
    decl.name = "lit";
    decl.vertex_source = "void main() {}";
    decl.fragment_source = "void main() {}";
    decl.vertex_contract.push_back({VertexSemantic::Position, 0});
    decl.parameters.push_back({"uOpacity", ShaderParamType::Scalar, 1, false,
                               ShaderParamValue::make_scalar(1.0f)});
    decl.parameters.push_back({"uTint", ShaderParamType::Color, 1, false,
                               ShaderParamValue::make_color(Color::white())});
    decl.texture_slots.push_back({"baseColor", 0, true, false});
    ShaderPackageHandle handle;
    REQUIRE(render.register_shader_package(decl, handle).is_ok());
    return handle;
}

TEST_CASE("Material validates parameter names and types") {
    RenderSystem render;
    const ShaderPackageHandle pkg = register_lit(render);

    MaterialDesc desc;
    desc.package = pkg;
    desc.parameters.push_back({"uOpacity", ShaderParamValue::make_scalar(0.5f)});
    MaterialHandle material;
    CHECK(render.create_material(desc, material).is_ok());

    // Unknown parameter rejected.
    MaterialDesc bad_name = desc;
    bad_name.parameters.push_back({"missing", ShaderParamValue::make_scalar(1.0f)});
    MaterialHandle tmp;
    CHECK_FALSE(render.create_material(bad_name, tmp).is_ok());

    // Type mismatch rejected.
    MaterialDesc bad_type;
    bad_type.package = pkg;
    bad_type.parameters.push_back({"uOpacity", ShaderParamValue::make_color(Color::red())});
    CHECK_FALSE(render.create_material(bad_type, tmp).is_ok());
}

TEST_CASE("Material instance overrides resolve over base defaults") {
    RenderSystem render;
    const ShaderPackageHandle pkg = register_lit(render);

    MaterialDesc desc;
    desc.package = pkg;
    desc.parameters.push_back({"uOpacity", ShaderParamValue::make_scalar(0.8f)});
    MaterialHandle material;
    REQUIRE(render.create_material(desc, material).is_ok());

    MaterialInstanceDesc inst_desc;
    inst_desc.base = material;
    MaterialInstanceHandle instance;
    REQUIRE(render.create_material_instance(inst_desc, instance).is_ok());

    // Before override: inherits base value.
    ShaderParamValue value;
    REQUIRE(render.instance_parameter(instance, "uOpacity", value));
    CHECK(value.scalar == doctest::Approx(0.8f));

    // Successful override.
    CHECK(render.set_instance_parameter(
        instance, "uOpacity", ShaderParamValue::make_scalar(0.25f)).is_ok());
    REQUIRE(render.instance_parameter(instance, "uOpacity", value));
    CHECK(value.scalar == doctest::Approx(0.25f));
}

TEST_CASE("Failed instance update preserves the previous valid value") {
    RenderSystem render;
    const ShaderPackageHandle pkg = register_lit(render);

    MaterialDesc desc;
    desc.package = pkg;
    MaterialHandle material;
    REQUIRE(render.create_material(desc, material).is_ok());
    MaterialInstanceDesc inst_desc;
    inst_desc.base = material;
    MaterialInstanceHandle instance;
    REQUIRE(render.create_material_instance(inst_desc, instance).is_ok());

    CHECK(render.set_instance_parameter(
        instance, "uOpacity", ShaderParamValue::make_scalar(0.4f)).is_ok());

    // Type mismatch fails and must not change the stored value.
    CHECK_FALSE(render.set_instance_parameter(
        instance, "uOpacity", ShaderParamValue::make_color(Color::red())).is_ok());
    // Unknown parameter fails too.
    CHECK_FALSE(render.set_instance_parameter(
        instance, "nope", ShaderParamValue::make_scalar(1.0f)).is_ok());

    ShaderParamValue value;
    REQUIRE(render.instance_parameter(instance, "uOpacity", value));
    CHECK(value.scalar == doctest::Approx(0.4f));
}

TEST_CASE("Texture memory accounting reflects allocated formats") {
    RenderSystem render;
    TextureDesc desc;
    desc.width = 256;
    desc.height = 256;
    desc.format = TextureFormat::RGBA8;
    desc.generate_mips = false;
    TextureHandle texture;
    REQUIRE(render.create_texture(desc, texture).is_ok());
    CHECK(render.texture_memory_bytes() == 256ull * 256ull * 4ull);

    // Mip chain adds ~1/3 more.
    TextureDesc mipped = desc;
    mipped.generate_mips = true;
    TextureHandle texture2;
    REQUIRE(render.create_texture(mipped, texture2).is_ok());
    CHECK(render.texture_memory_bytes() > 256ull * 256ull * 4ull * 2ull);
}
