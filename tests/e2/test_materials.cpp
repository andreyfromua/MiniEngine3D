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

TEST_CASE("update_texture validates the handle, size and format; accounting unchanged") {
    RenderSystem render;  // headless: validation only
    TextureDesc desc;
    desc.width = 3;
    desc.height = 2;
    desc.format = TextureFormat::RGBA8;
    desc.generate_mips = false;
    TextureHandle texture;
    REQUIRE(render.create_texture(desc, texture).is_ok());  // no pixels: filled later
    const std::uint64_t bytes = render.texture_memory_bytes();

    std::vector<std::uint8_t> frame(3u * 2u * 4u, 0x80);
    CHECK(render.update_texture(texture, frame).is_ok());
    CHECK(render.update_texture(texture, frame).is_ok());
    CHECK(render.texture_memory_bytes() == bytes);
    CHECK(render.native_texture_handle(texture) == 0);  // nothing on a GPU in headless mode

    frame.pop_back();
    const Status short_frame = render.update_texture(texture, frame);
    CHECK_FALSE(short_frame.is_ok());
    CHECK(short_frame.code() == StatusCode::invalid_argument);
    CHECK_FALSE(render.update_texture(TextureHandle{}, frame).is_ok());
    CHECK(render.native_texture_handle(TextureHandle{}) == 0);

    // R8 rows of odd width are tightly packed: 3 bytes per row, not 4.
    TextureDesc gray = desc;
    gray.format = TextureFormat::R8;
    TextureHandle gray_texture;
    REQUIRE(render.create_texture(gray, gray_texture).is_ok());
    CHECK(render.update_texture(gray_texture, std::vector<std::uint8_t>(6, 1)).is_ok());
    CHECK_FALSE(render.update_texture(gray_texture, std::vector<std::uint8_t>(8, 1)).is_ok());

    // HDR formats have no CPU upload.
    TextureDesc hdr = desc;
    hdr.format = TextureFormat::RGBA16F;
    TextureHandle hdr_texture;
    REQUIRE(render.create_texture(hdr, hdr_texture).is_ok());
    CHECK_FALSE(render.update_texture(hdr_texture, std::vector<std::uint8_t>(3u * 2u * 8u, 0)).is_ok());
}
