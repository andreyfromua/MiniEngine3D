#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include <mgl3d/asset.hpp>
#include <mgl3d/render.hpp>

using namespace mgl3d;

// ============================================================
// Minimal synthetic GLB builder
//
// A valid GLB binary contains:
//   12-byte header  (magic, version, length)
//   ≥1 chunk:
//     chunk 0: JSON (type 0x4E4F534A = "JSON")
//     chunk 1 (optional): BIN  (type 0x004E4942 = "BIN\0")
//
// This helper builds the smallest possible GLB with one
// triangle mesh so the loader has something concrete to parse.
// ============================================================

namespace {

// Write little-endian uint32
void write_u32(std::vector<std::byte>& buf, std::uint32_t v) {
    buf.push_back(static_cast<std::byte>( v        & 0xFF));
    buf.push_back(static_cast<std::byte>((v >>  8) & 0xFF));
    buf.push_back(static_cast<std::byte>((v >> 16) & 0xFF));
    buf.push_back(static_cast<std::byte>((v >> 24) & 0xFF));
}

// Pad a chunk body to a 4-byte boundary
void pad4(std::vector<std::byte>& buf, std::byte fill) {
    while (buf.size() % 4 != 0) { buf.push_back(fill); }
}

std::vector<std::byte> make_minimal_glb() {
    // One triangle: 3 vertices (positions only)
    // BIN chunk: 3 × vec3 = 36 bytes
    const float positions[] = {
        0.0f, 0.0f, 0.0f,
        1.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f,
    };
    std::vector<std::byte> bin_body;
    for (float f : positions) {
        std::byte b[sizeof(float)];
        std::memcpy(b, &f, sizeof(float));
        for (auto byte : b) { bin_body.push_back(byte); }
    }
    // JSON chunk (glTF scene referencing the buffer)
    // buffer 0 is the BIN chunk (byteLength = 36)
    const std::string json = R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],"meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[-1,-1,-1],"max":[1,1,1]}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36}],"buffers":[{"byteLength":36}]})";

    std::vector<std::byte> json_body;
    for (char c : json) { json_body.push_back(static_cast<std::byte>(c)); }
    pad4(json_body, static_cast<std::byte>(' '));  // JSON chunk pads with spaces

    std::vector<std::byte> bin_padded = bin_body;
    pad4(bin_padded, static_cast<std::byte>(0));

    // Chunk lengths (header + body)
    const auto json_chunk_len = static_cast<std::uint32_t>(json_body.size());
    const auto bin_chunk_len  = static_cast<std::uint32_t>(bin_padded.size());

    // Total length: 12 (header) + 8 (json chunk hdr) + json_body +
    //               8 (bin chunk hdr) + bin_padded
    const auto total = 12u + 8u + json_chunk_len + 8u + bin_chunk_len;

    std::vector<std::byte> glb;
    glb.reserve(total);

    // Header
    write_u32(glb, 0x46546C67u);  // magic "glTF"
    write_u32(glb, 2u);           // version
    write_u32(glb, total);

    // JSON chunk
    write_u32(glb, json_chunk_len);
    write_u32(glb, 0x4E4F534Au);  // "JSON"
    glb.insert(glb.end(), json_body.begin(), json_body.end());

    // BIN chunk
    write_u32(glb, bin_chunk_len);
    write_u32(glb, 0x004E4942u);  // "BIN\0"
    glb.insert(glb.end(), bin_padded.begin(), bin_padded.end());

    return glb;
}

// GLB whose only texture is a WebP image referenced via EXT_texture_webp (no
// PNG/JPEG fallback), to exercise the libwebp decode path + extension routing.
std::vector<std::byte> make_webp_glb() {
    // 8x8 lossless WebP (RIFF/WEBP), generated offline with Pillow.
    static const unsigned char webp[] = {
        82,73,70,70,30,0,0,0,87,69,66,80,86,80,56,76,17,0,0,0,47,7,192,1,
        0,7,80,148,34,23,165,255,129,136,232,127,0,0
    };
    const float positions[] = {0,0,0, 1,0,0, 0,1,0};

    std::vector<std::byte> bin_body;
    for (float f : positions) {
        std::byte b[sizeof(float)];
        std::memcpy(b, &f, sizeof(float));
        for (auto byte : b) { bin_body.push_back(byte); }
    }
    const std::size_t webp_offset = bin_body.size();  // 36 (4-aligned)
    for (unsigned char c : webp) { bin_body.push_back(static_cast<std::byte>(c)); }

    const std::string json =
        R"({"asset":{"version":"2.0"},"extensionsUsed":["EXT_texture_webp"],)"
        R"("scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],)"
        R"("meshes":[{"primitives":[{"attributes":{"POSITION":0},"material":0}]}],)"
        R"("materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}}}],)"
        R"("textures":[{"sampler":0,"extensions":{"EXT_texture_webp":{"source":0}}}],)"
        R"("samplers":[{}],"images":[{"bufferView":1,"mimeType":"image/webp"}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[-1,-1,-1],"max":[1,1,1]}],)"
        R"("bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},)"
        R"({"buffer":0,"byteOffset":36,"byteLength":38}],)"
        R"("buffers":[{"byteLength":74}]})";
    (void)webp_offset;

    std::vector<std::byte> json_body;
    for (char c : json) { json_body.push_back(static_cast<std::byte>(c)); }
    pad4(json_body, static_cast<std::byte>(' '));
    std::vector<std::byte> bin_padded = bin_body;
    pad4(bin_padded, static_cast<std::byte>(0));

    const auto json_chunk_len = static_cast<std::uint32_t>(json_body.size());
    const auto bin_chunk_len  = static_cast<std::uint32_t>(bin_padded.size());
    const auto total = 12u + 8u + json_chunk_len + 8u + bin_chunk_len;

    std::vector<std::byte> glb;
    glb.reserve(total);
    write_u32(glb, 0x46546C67u);
    write_u32(glb, 2u);
    write_u32(glb, total);
    write_u32(glb, json_chunk_len);
    write_u32(glb, 0x4E4F534Au);
    glb.insert(glb.end(), json_body.begin(), json_body.end());
    write_u32(glb, bin_chunk_len);
    write_u32(glb, 0x004E4942u);
    glb.insert(glb.end(), bin_padded.begin(), bin_padded.end());
    return glb;
}

// Corrupt GLB: correct magic, garbage after
std::vector<std::byte> make_corrupt_glb() {
    std::vector<std::byte> buf;
    write_u32(buf, 0x46546C67u);  // correct magic
    write_u32(buf, 2u);
    write_u32(buf, 99u);          // claims 99 bytes total, but fewer follow
    buf.push_back(std::byte{0xDE});
    buf.push_back(std::byte{0xAD});
    return buf;
}

}  // namespace

// ============================================================
// AssetSystem::load_model_from_bytes  (§10.4)
// ============================================================

TEST_CASE("load_model_from_bytes: minimal valid GLB → Ready state") {
    AssetSystem sys;
    RenderSystem render;
    REQUIRE(sys.initialize(render));

    const auto glb = make_minimal_glb();
    ModelHandle h = sys.load_model_from_bytes(glb, render);

    REQUIRE(h.is_valid());
    CHECK(sys.model_state(h) == AssetState::Ready);
}

TEST_CASE("load_model_from_bytes: Ready model has non-null ModelResource") {
    AssetSystem sys;
    RenderSystem render;
    REQUIRE(sys.initialize(render));

    const auto glb = make_minimal_glb();
    ModelHandle h = sys.load_model_from_bytes(glb, render);

    REQUIRE(sys.model_state(h) == AssetState::Ready);
    const ModelResource* res = sys.model(h);
    REQUIRE(res != nullptr);
}

TEST_CASE("load_model_from_bytes: parsed model has at least one node") {
    AssetSystem sys;
    RenderSystem render;
    REQUIRE(sys.initialize(render));

    const auto glb = make_minimal_glb();
    ModelHandle h = sys.load_model_from_bytes(glb, render);
    REQUIRE(sys.model_state(h) == AssetState::Ready);

    const ModelResource* res = sys.model(h);
    REQUIRE(res != nullptr);
    CHECK(!res->nodes.empty());
}

TEST_CASE("load_model_from_bytes: parsed model has at least one primitive") {
    AssetSystem sys;
    RenderSystem render;
    REQUIRE(sys.initialize(render));

    const auto glb = make_minimal_glb();
    ModelHandle h = sys.load_model_from_bytes(glb, render);
    REQUIRE(sys.model_state(h) == AssetState::Ready);

    const ModelResource* res = sys.model(h);
    REQUIRE(res != nullptr);
    CHECK(!res->primitives.empty());
}

TEST_CASE("load_model_from_bytes: primitive has a valid mesh handle") {
    AssetSystem sys;
    RenderSystem render;
    REQUIRE(sys.initialize(render));

    const auto glb = make_minimal_glb();
    ModelHandle h = sys.load_model_from_bytes(glb, render);
    REQUIRE(sys.model_state(h) == AssetState::Ready);

    const ModelResource* res = sys.model(h);
    REQUIRE(res != nullptr);
    REQUIRE(!res->primitives.empty());
    // Mesh was registered with the RenderSystem
    CHECK(res->primitives[0].mesh.is_valid());
}

TEST_CASE("load_model_from_bytes: primitive subresource IDs are stable and valid") {
    AssetSystem sys;
    RenderSystem render;
    REQUIRE(sys.initialize(render));

    const auto glb = make_minimal_glb();
    ModelHandle h = sys.load_model_from_bytes(glb, render);
    REQUIRE(sys.model_state(h) == AssetState::Ready);

    const ModelResource* res = sys.model(h);
    REQUIRE(res != nullptr);
    for (const auto& node : res->nodes) {
        CHECK(node.id.is_valid());
        CHECK(node.id.type == SubresourceType::Node);
    }
    for (const auto& prim : res->primitives) {
        CHECK(prim.id.is_valid());
        CHECK(prim.id.type == SubresourceType::MeshPrimitive);
    }
}

TEST_CASE("load_model_from_bytes: corrupt GLB → Failed state") {
    AssetSystem sys;
    RenderSystem render;
    REQUIRE(sys.initialize(render));

    const auto bad = make_corrupt_glb();
    ModelHandle h = sys.load_model_from_bytes(bad, render);

    REQUIRE(h.is_valid());
    CHECK(sys.model_state(h) == AssetState::Failed);
    CHECK(!sys.model_error(h).empty());
}

TEST_CASE("load_model_from_bytes: empty span → Failed state") {
    AssetSystem sys;
    RenderSystem render;
    REQUIRE(sys.initialize(render));

    ModelHandle h = sys.load_model_from_bytes({}, render);
    REQUIRE(h.is_valid());
    CHECK(sys.model_state(h) == AssetState::Failed);
}

// ============================================================
// Malformed / missing manifest  (§10.2 validation)
// ============================================================

TEST_CASE("AssetSystem: KTX2 image in GLB produces Failed with correct error") {
    // Build a GLB whose JSON references a KTX2 mime type in images.
    // The loader must fail with the spec-mandated error reason.
    AssetSystem sys;
    RenderSystem render;
    REQUIRE(sys.initialize(render));

    // Minimal GLB with an image mime type of "image/ktx2" but no actual BIN data —
    // the loader should detect the mime type before trying to decode and fail early.
    // We embed a tiny BIN so the container is structurally valid.
    const std::string json = R"({"asset":{"version":"2.0"},"scene":0,)"
        R"("scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],)"
        R"("meshes":[{"primitives":[{"attributes":{"POSITION":0},"material":0}]}],)"
        R"("materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}}}],)"
        R"("textures":[{"source":0}],)"
        R"("images":[{"mimeType":"image/ktx2","bufferView":1}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[-1,-1,-1],"max":[1,1,1]}],)"
        R"("bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":4}],)"
        R"("buffers":[{"byteLength":40}]})";

    // Build the BIN chunk: 36 bytes positions + 4 dummy KTX2 "bytes"
    const float positions[] = {0,0,0, 1,0,0, 0,1,0};
    const std::uint8_t fake_ktx2[] = {0xAB, 0x4B, 0x54, 0x58};  // not real KTX2 magic

    std::vector<std::byte> bin;
    for (float f : positions) {
        std::byte b[4]; std::memcpy(b, &f, 4);
        for (auto v : b) { bin.push_back(v); }
    }
    for (auto v : fake_ktx2) { bin.push_back(static_cast<std::byte>(v)); }

    std::vector<std::byte> json_body;
    for (char c : json) { json_body.push_back(static_cast<std::byte>(c)); }
    while (json_body.size() % 4) json_body.push_back(static_cast<std::byte>(' '));

    std::vector<std::byte> bin_body = bin;
    while (bin_body.size() % 4) bin_body.push_back(static_cast<std::byte>(0));

    const auto total = 12u
        + 8u + static_cast<std::uint32_t>(json_body.size())
        + 8u + static_cast<std::uint32_t>(bin_body.size());

    std::vector<std::byte> glb;
    auto w32 = [&](std::uint32_t v) {
        glb.push_back(static_cast<std::byte>(v & 0xFF));
        glb.push_back(static_cast<std::byte>((v >> 8) & 0xFF));
        glb.push_back(static_cast<std::byte>((v >> 16) & 0xFF));
        glb.push_back(static_cast<std::byte>((v >> 24) & 0xFF));
    };
    w32(0x46546C67u); w32(2); w32(total);
    w32(static_cast<std::uint32_t>(json_body.size())); w32(0x4E4F534Au);
    glb.insert(glb.end(), json_body.begin(), json_body.end());
    w32(static_cast<std::uint32_t>(bin_body.size())); w32(0x004E4942u);
    glb.insert(glb.end(), bin_body.begin(), bin_body.end());

    ModelHandle h = sys.load_model_from_bytes(glb, render);
    REQUIRE(h.is_valid());
    CHECK(sys.model_state(h) == AssetState::Failed);
    const std::string err = sys.model_error(h);
    // Must contain the spec-mandated error string
    CHECK(err.find("Missing compressed-texture module") != std::string::npos);
}

TEST_CASE("load_model_from_bytes: WebP texture (EXT_texture_webp) decodes via libwebp") {
    AssetSystem sys;
    RenderSystem render;
    REQUIRE(sys.initialize(render));

    const auto glb = make_webp_glb();
    ModelHandle h = sys.load_model_from_bytes(glb, render);
    REQUIRE(h.is_valid());
    CHECK(sys.model_state(h) == AssetState::Ready);

    const ModelResource* res = sys.model(h);
    REQUIRE(res != nullptr);
    // The WebP image decoded and registered as a texture. This GLB has no
    // PNG/JPEG fallback, so a decode failure would leave no texture at all.
    REQUIRE(!res->textures.empty());
    CHECK(res->textures[0].is_valid());
}
