#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include <mgl3d/asset.hpp>
#include <mgl3d/render.hpp>
#include <mgl3d/scene.hpp>

using namespace mgl3d;

// ============================================================
// Synthetic GLB: 2 nodes (root and child), no skin/anim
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

std::vector<std::byte> make_two_node_glb() {
    const std::string json =
        R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],)"
        R"("nodes":[{"name":"root","children":[1],"translation":[1.0,0.0,0.0]},)"
        R"({"name":"child","translation":[0.0,2.0,0.0]}]})";

    std::vector<std::byte> json_body;
    for (char c : json) json_body.push_back(static_cast<std::byte>(c));
    pad4_spaces(json_body);

    const auto jlen  = static_cast<std::uint32_t>(json_body.size());
    const auto total = 12u + 8u + jlen;

    std::vector<std::byte> glb;
    glb.reserve(total);
    write_u32(glb, 0x46546C67u); write_u32(glb, 2u); write_u32(glb, total);
    write_u32(glb, jlen);        write_u32(glb, 0x4E4F534Au);
    glb.insert(glb.end(), json_body.begin(), json_body.end());
    return glb;
}

}  // namespace

TEST_CASE("instantiate_model creates node entities") {
    AssetSystem assets;
    RenderSystem render;
    REQUIRE(assets.initialize(render));

    const auto glb = make_two_node_glb();
    ModelHandle model = assets.load_model_from_bytes(glb, render);
    REQUIRE(assets.model_state(model) == AssetState::Ready);

    SceneSystem scene;
    ModelInstanceOptions opts;
    ModelInstanceResult result;
    bool ok = scene.instantiate_model(model, assets, opts, result);
    REQUIRE(ok);
    CHECK(result.instance.is_valid());
    CHECK(result.root_entity.is_valid());
    CHECK(result.node_entities.size() == 2u);
}

TEST_CASE("instantiate_model root entity is valid in scene") {
    AssetSystem assets;
    RenderSystem render;
    REQUIRE(assets.initialize(render));

    const auto glb = make_two_node_glb();
    ModelHandle model = assets.load_model_from_bytes(glb, render);
    REQUIRE(assets.model_state(model) == AssetState::Ready);

    SceneSystem scene;
    ModelInstanceOptions opts;
    ModelInstanceResult result;
    REQUIRE(scene.instantiate_model(model, assets, opts, result));
    CHECK(scene.entity_valid(result.root_entity));
}

TEST_CASE("instantiate_model wires parent-child hierarchy") {
    AssetSystem assets;
    RenderSystem render;
    REQUIRE(assets.initialize(render));

    const auto glb = make_two_node_glb();
    ModelHandle model = assets.load_model_from_bytes(glb, render);
    REQUIRE(assets.model_state(model) == AssetState::Ready);

    SceneSystem scene;
    ModelInstanceOptions opts;
    ModelInstanceResult result;
    REQUIRE(scene.instantiate_model(model, assets, opts, result));

    EntityHandle root  = result.node_entities[0];
    EntityHandle child = result.node_entities[1];
    CHECK(scene.parent(child).index == root.index);
    CHECK(scene.child_count(root) == 1u);
}

TEST_CASE("instance_valid and instance_model after instantiate") {
    AssetSystem assets;
    RenderSystem render;
    REQUIRE(assets.initialize(render));

    const auto glb = make_two_node_glb();
    ModelHandle model = assets.load_model_from_bytes(glb, render);
    REQUIRE(assets.model_state(model) == AssetState::Ready);

    SceneSystem scene;
    ModelInstanceOptions opts;
    ModelInstanceResult result;
    REQUIRE(scene.instantiate_model(model, assets, opts, result));

    CHECK(scene.instance_valid(result.instance));
    CHECK(scene.instance_model(result.instance).index == model.index);
}

TEST_CASE("destroy_instance invalidates instance and removes entities") {
    AssetSystem assets;
    RenderSystem render;
    REQUIRE(assets.initialize(render));

    const auto glb = make_two_node_glb();
    ModelHandle model = assets.load_model_from_bytes(glb, render);
    REQUIRE(assets.model_state(model) == AssetState::Ready);

    SceneSystem scene;
    ModelInstanceOptions opts;
    ModelInstanceResult result;
    REQUIRE(scene.instantiate_model(model, assets, opts, result));

    SceneInstanceHandle inst = result.instance;
    EntityHandle root = result.root_entity;
    scene.destroy_instance(inst);

    CHECK(!scene.instance_valid(inst));
    CHECK(!scene.entity_valid(root));
}

TEST_CASE("instantiate_model with world_transform offsets root") {
    AssetSystem assets;
    RenderSystem render;
    REQUIRE(assets.initialize(render));

    const auto glb = make_two_node_glb();
    ModelHandle model = assets.load_model_from_bytes(glb, render);
    REQUIRE(assets.model_state(model) == AssetState::Ready);

    SceneSystem scene;
    ModelInstanceOptions opts;
    opts.world_transform = Mat4::identity();
    // Shift the instance 10 units in X
    opts.world_transform.columns[3].x = 10.0f;

    ModelInstanceResult result;
    REQUIRE(scene.instantiate_model(model, assets, opts, result));

    // Root node authored translation is (1,0,0) → with offset should be (11,0,0)
    Mat4 w = scene.world_transform(result.root_entity);
    CHECK(w.columns[3].x == doctest::Approx(11.0f).epsilon(0.01f));
}
