#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include <mgl3d/animation.hpp>
#include <mgl3d/asset.hpp>
#include <mgl3d/render.hpp>

using namespace mgl3d;

// ============================================================
// Synthetic skinned GLB builder
//
// Nodes:   hip (index 0, children=[1])
//          knee (index 1)
// Skin:    "character_skin" joints=[0,1], inverseBindMatrices=accessor 0
// Anim:    "walk" → translation channel on node 0 (hip)
//
// BIN layout (160 bytes):
//   [0  .. 127]  2 × identity MAT4 (inverse bind matrices)
//   [128..135]   animation times   [0.0, 1.0]
//   [136..159]   animation outputs [0,0,0,  1,0,0]
// ============================================================

namespace {

void write_u32(std::vector<std::byte>& buf, std::uint32_t v) {
    buf.push_back(static_cast<std::byte>( v        & 0xFF));
    buf.push_back(static_cast<std::byte>((v >>  8) & 0xFF));
    buf.push_back(static_cast<std::byte>((v >> 16) & 0xFF));
    buf.push_back(static_cast<std::byte>((v >> 24) & 0xFF));
}

void pad4_spaces(std::vector<std::byte>& buf) {
    while (buf.size() % 4) buf.push_back(static_cast<std::byte>(' '));
}
void pad4_zeros(std::vector<std::byte>& buf) {
    while (buf.size() % 4) buf.push_back(static_cast<std::byte>(0));
}

void push_floats(std::vector<std::byte>& buf, const float* f, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) {
        std::byte b[4]; std::memcpy(b, f + i, 4);
        for (auto v : b) buf.push_back(v);
    }
}

std::vector<std::byte> make_skinned_glb() {
    // Identity matrix (column-major)
    const float identity[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    const float times[2]     = {0.0f, 1.0f};
    const float trans[6]     = {0,0,0,  1,0,0};

    std::vector<std::byte> bin;
    push_floats(bin, identity, 16);  // inv-bind mat 0
    push_floats(bin, identity, 16);  // inv-bind mat 1
    push_floats(bin, times,    2);   // anim times
    push_floats(bin, trans,    6);   // anim translations
    pad4_zeros(bin);                 // 160 bytes — already aligned

    const std::string json =
        R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],)"
        R"("nodes":[{"name":"hip","children":[1]},{"name":"knee"}],)"
        R"("skins":[{"name":"character_skin","joints":[0,1],"inverseBindMatrices":0}],)"
        R"("animations":[{"name":"walk","samplers":[{"input":1,"output":2,"interpolation":"LINEAR"}],)"
        R"("channels":[{"sampler":0,"target":{"node":0,"path":"translation"}}]}],)"
        R"("accessors":[)"
        R"({"bufferView":0,"componentType":5126,"count":2,"type":"MAT4"},)"
        R"({"bufferView":1,"componentType":5126,"count":2,"type":"SCALAR","min":[0.0],"max":[1.0]},)"
        R"({"bufferView":2,"componentType":5126,"count":2,"type":"VEC3"}],)"
        R"("bufferViews":[)"
        R"({"buffer":0,"byteOffset":0,"byteLength":128},)"
        R"({"buffer":0,"byteOffset":128,"byteLength":8},)"
        R"({"buffer":0,"byteOffset":136,"byteLength":24}],)"
        R"("buffers":[{"byteLength":160}]})";

    std::vector<std::byte> json_body;
    for (char c : json) json_body.push_back(static_cast<std::byte>(c));
    pad4_spaces(json_body);

    const auto jlen  = static_cast<std::uint32_t>(json_body.size());
    const auto blen  = static_cast<std::uint32_t>(bin.size());
    const auto total = 12u + 8u + jlen + 8u + blen;

    std::vector<std::byte> glb;
    glb.reserve(total);
    write_u32(glb, 0x46546C67u); write_u32(glb, 2u); write_u32(glb, total);
    write_u32(glb, jlen);        write_u32(glb, 0x4E4F534Au);
    glb.insert(glb.end(), json_body.begin(), json_body.end());
    write_u32(glb, blen);        write_u32(glb, 0x004E4942u);
    glb.insert(glb.end(), bin.begin(), bin.end());
    return glb;
}

}  // namespace

// ============================================================
// GLB extraction: skin
// ============================================================

TEST_CASE("Skinned GLB loads successfully") {
    AssetSystem assets;
    RenderSystem render;
    REQUIRE(assets.initialize(render));

    const auto glb = make_skinned_glb();
    ModelHandle h  = assets.load_model_from_bytes(glb, render);
    REQUIRE(h.is_valid());
    CHECK(assets.model_state(h) == AssetState::Ready);
}

TEST_CASE("Skinned GLB has at least one skin") {
    AssetSystem assets;
    RenderSystem render;
    REQUIRE(assets.initialize(render));

    const auto glb = make_skinned_glb();
    ModelHandle h  = assets.load_model_from_bytes(glb, render);
    REQUIRE(assets.model_state(h) == AssetState::Ready);

    const ModelResource* res = assets.model(h);
    REQUIRE(res != nullptr);
    REQUIRE(!res->skins.empty());
    CHECK(res->skins[0].joints.size() == 2u);
}

TEST_CASE("Skinned GLB has at least one anim clip") {
    AssetSystem assets;
    RenderSystem render;
    REQUIRE(assets.initialize(render));

    const auto glb = make_skinned_glb();
    ModelHandle h  = assets.load_model_from_bytes(glb, render);
    REQUIRE(assets.model_state(h) == AssetState::Ready);

    const ModelResource* res = assets.model(h);
    REQUIRE(res != nullptr);
    CHECK(!res->anim_clips.empty());
}

TEST_CASE("Skinned GLB skin has correct joint parent relationships") {
    AssetSystem assets;
    RenderSystem render;
    REQUIRE(assets.initialize(render));

    const auto glb = make_skinned_glb();
    ModelHandle h  = assets.load_model_from_bytes(glb, render);
    REQUIRE(assets.model_state(h) == AssetState::Ready);

    const ModelResource* res = assets.model(h);
    REQUIRE(res != nullptr);
    REQUIRE(!res->skins.empty());
    REQUIRE(res->skins[0].joints.size() == 2u);
    CHECK(res->skins[0].joints[0].parent_joint_index == -1);  // hip is root
    CHECK(res->skins[0].joints[1].parent_joint_index == 0);   // knee parent = hip
}

// ============================================================
// AnimatorSystem round-trip from GLB data
// ============================================================

TEST_CASE("register_skeleton from GLB skin gives correct joint count") {
    AssetSystem assets;
    RenderSystem render;
    REQUIRE(assets.initialize(render));

    const auto glb = make_skinned_glb();
    ModelHandle h  = assets.load_model_from_bytes(glb, render);
    REQUIRE(assets.model_state(h) == AssetState::Ready);

    const ModelResource* res = assets.model(h);
    REQUIRE(res != nullptr);
    REQUIRE(!res->skins.empty());

    AnimatorSystem animators;
    SkeletonHandle skel = animators.register_skeleton(res->skins[0]);
    REQUIRE(skel.is_valid());
    CHECK(animators.skeleton_joint_count(skel) == 2u);
}

TEST_CASE("register_anim_clip from GLB gives correct duration") {
    AssetSystem assets;
    RenderSystem render;
    REQUIRE(assets.initialize(render));

    const auto glb = make_skinned_glb();
    ModelHandle h  = assets.load_model_from_bytes(glb, render);
    REQUIRE(assets.model_state(h) == AssetState::Ready);

    const ModelResource* res = assets.model(h);
    REQUIRE(res != nullptr);
    REQUIRE(!res->skins.empty());
    REQUIRE(!res->anim_clips.empty());

    AnimatorSystem animators;
    SkeletonHandle skel = animators.register_skeleton(res->skins[0]);
    REQUIRE(skel.is_valid());

    AnimClipHandle clip = animators.register_anim_clip(res->anim_clips[0], skel);
    REQUIRE(clip.is_valid());
    CHECK(animators.clip_duration(clip) == doctest::Approx(1.0f).epsilon(0.01f));
}

TEST_CASE("Animator from GLB skin plays and produces non-null palette") {
    AssetSystem assets;
    RenderSystem render;
    REQUIRE(assets.initialize(render));

    const auto glb = make_skinned_glb();
    ModelHandle h  = assets.load_model_from_bytes(glb, render);
    REQUIRE(assets.model_state(h) == AssetState::Ready);

    const ModelResource* res = assets.model(h);
    REQUIRE(res != nullptr);
    REQUIRE(!res->skins.empty());
    REQUIRE(!res->anim_clips.empty());

    AnimatorSystem animators;
    SkeletonHandle skel = animators.register_skeleton(res->skins[0]);
    AnimClipHandle clip = animators.register_anim_clip(res->anim_clips[0], skel);
    AnimatorHandle anim = animators.create_animator(skel);

    animators.play(anim, {clip, LoopMode::Loop});
    animators.update(0.5f);

    const JointPaletteEntry* palette = animators.joint_palette(anim);
    CHECK(palette != nullptr);
    CHECK(animators.joint_palette_count(anim) == 2u);
}
