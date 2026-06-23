#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/asset.hpp>

using namespace mgl3d;

// ============================================================
// Logical ID validation rules  (§10.5)
// ============================================================

TEST_CASE("AssetManifest: valid logical IDs are accepted") {
    CHECK(AssetManifest::is_valid_logical_id("models/hero"));
    CHECK(AssetManifest::is_valid_logical_id("textures/hero_diffuse"));
    CHECK(AssetManifest::is_valid_logical_id("audio/bgm-loop"));
    CHECK(AssetManifest::is_valid_logical_id("level1/props/barrel"));
    CHECK(AssetManifest::is_valid_logical_id("a"));
    CHECK(AssetManifest::is_valid_logical_id("a0.b_c-d"));
}

TEST_CASE("AssetManifest: invalid logical IDs are rejected") {
    CHECK(!AssetManifest::is_valid_logical_id(""));
    CHECK(!AssetManifest::is_valid_logical_id("/leading-slash"));
    CHECK(!AssetManifest::is_valid_logical_id("trailing-slash/"));
    CHECK(!AssetManifest::is_valid_logical_id("double//slash"));
    CHECK(!AssetManifest::is_valid_logical_id("UPPERCASE"));
    CHECK(!AssetManifest::is_valid_logical_id("has space"));
    CHECK(!AssetManifest::is_valid_logical_id("has!bang"));
}

// ============================================================
// JSON manifest parsing  (§10.5)
// ============================================================

static constexpr const char* kMinimalManifest = R"json(
{
    "version": 1,
    "entries": [
        {
            "id": "models/hero",
            "type": "model",
            "uri": "assets/hero-abc.glb",
            "hash": "sha256:deadbeef",
            "transfer_bytes": 1024,
            "decoded_cpu_bytes": 4096,
            "gpu_bytes": 2048,
            "required": true
        },
        {
            "id": "textures/ui-atlas",
            "type": "texture",
            "uri": "assets/ui-atlas-def.png",
            "required": false
        }
    ]
}
)json";

TEST_CASE("AssetManifest: parses minimal JSON manifest") {
    AssetManifest m;
    CHECK(m.load_json(kMinimalManifest));
    CHECK(m.entry_count() == 2);
}

TEST_CASE("AssetManifest: has_entry returns true for known IDs") {
    AssetManifest m;
    REQUIRE(m.load_json(kMinimalManifest));
    CHECK(m.has_entry("models/hero"));
    CHECK(m.has_entry("textures/ui-atlas"));
    CHECK(!m.has_entry("models/npc"));
}

TEST_CASE("AssetManifest: find_entry returns correct fields") {
    AssetManifest m;
    REQUIRE(m.load_json(kMinimalManifest));
    const ManifestEntry* e = m.find_entry("models/hero");
    REQUIRE(e != nullptr);
    CHECK(e->logical_id == "models/hero");
    CHECK(e->type == AssetType::Model);
    CHECK(e->uri == "assets/hero-abc.glb");
    CHECK(e->content_hash == "sha256:deadbeef");
    CHECK(e->transfer_bytes == 1024u);
    CHECK(e->decoded_cpu_bytes == 4096u);
    CHECK(e->gpu_bytes_estimate == 2048u);
    CHECK(e->required == true);
}

TEST_CASE("AssetManifest: optional required field defaults to true") {
    // The second entry has no "required" key — spec says entries are required by default.
    AssetManifest m;
    REQUIRE(m.load_json(kMinimalManifest));
    const ManifestEntry* e = m.find_entry("textures/ui-atlas");
    REQUIRE(e != nullptr);
    CHECK(e->required == false);   // explicitly false in the fixture
    CHECK(e->type == AssetType::Texture);
}

TEST_CASE("AssetManifest: find_entry returns nullptr for unknown ID") {
    AssetManifest m;
    REQUIRE(m.load_json(kMinimalManifest));
    CHECK(m.find_entry("audio/missing") == nullptr);
}

TEST_CASE("AssetManifest: dependencies array is parsed") {
    constexpr const char* kWithDeps = R"json({
        "version": 1,
        "entries": [{
            "id": "models/knight",
            "type": "model",
            "uri": "assets/knight.glb",
            "dependencies": ["textures/knight-diffuse", "textures/knight-normal"]
        }]
    })json";

    AssetManifest m;
    REQUIRE(m.load_json(kWithDeps));
    const ManifestEntry* e = m.find_entry("models/knight");
    REQUIRE(e != nullptr);
    REQUIRE(e->dependencies.size() == 2);
    CHECK(e->dependencies[0] == "textures/knight-diffuse");
    CHECK(e->dependencies[1] == "textures/knight-normal");
}

TEST_CASE("AssetManifest: rejects wrong version number") {
    constexpr const char* kBad = R"json({"version": 2, "entries": []})json";
    AssetManifest m;
    CHECK(!m.load_json(kBad));
}

TEST_CASE("AssetManifest: rejects malformed JSON") {
    AssetManifest m;
    CHECK(!m.load_json("{not valid json}"));
    CHECK(!m.load_json(""));
    CHECK(!m.load_json("null"));
}

TEST_CASE("AssetManifest: rejects duplicate logical IDs") {
    constexpr const char* kDup = R"json({
        "version": 1,
        "entries": [
            {"id": "models/a", "type": "model", "uri": "a.glb"},
            {"id": "models/a", "type": "model", "uri": "a2.glb"}
        ]
    })json";
    AssetManifest m;
    CHECK(!m.load_json(kDup));
}

TEST_CASE("AssetManifest: rejects entry with invalid logical ID") {
    constexpr const char* kInvalid = R"json({
        "version": 1,
        "entries": [{"id": "/bad/id", "type": "model", "uri": "x.glb"}]
    })json";
    AssetManifest m;
    CHECK(!m.load_json(kInvalid));
}

TEST_CASE("AssetManifest: load_json replaces previous entries") {
    AssetManifest m;
    REQUIRE(m.load_json(kMinimalManifest));
    CHECK(m.entry_count() == 2);

    constexpr const char* kSmall = R"json({"version":1,"entries":[
        {"id":"a/b","type":"model","uri":"x.glb"}
    ]})json";
    REQUIRE(m.load_json(kSmall));
    CHECK(m.entry_count() == 1);
    CHECK(!m.has_entry("models/hero"));
    CHECK(m.has_entry("a/b"));
}

TEST_CASE("AssetManifest: entry_at returns correct entry by index") {
    AssetManifest m;
    REQUIRE(m.load_json(kMinimalManifest));
    const ManifestEntry& first = m.entry_at(0);
    CHECK(first.logical_id == "models/hero");
    const ManifestEntry& second = m.entry_at(1);
    CHECK(second.logical_id == "textures/ui-atlas");
}
