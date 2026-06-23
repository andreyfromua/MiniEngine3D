#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/asset.hpp>

using namespace mgl3d;

// ============================================================
// SubresourceId value semantics
// ============================================================

TEST_CASE("SubresourceId default is invalid") {
    SubresourceId id{};
    CHECK(!id.is_valid());
    CHECK(id.local_id == 0);
}

TEST_CASE("SubresourceId with non-zero local_id is valid") {
    SubresourceId id;
    id.local_id = 7;
    id.type     = SubresourceType::Node;
    CHECK(id.is_valid());
}

// ============================================================
// SubresourceType enum distinctness
// ============================================================

TEST_CASE("SubresourceType enum values are distinct") {
    CHECK(SubresourceType::Scene        != SubresourceType::Node);
    CHECK(SubresourceType::Node         != SubresourceType::MeshPrimitive);
    CHECK(SubresourceType::MeshPrimitive != SubresourceType::Material);
    CHECK(SubresourceType::Material     != SubresourceType::Skin);
    CHECK(SubresourceType::Skin         != SubresourceType::Camera);
    CHECK(SubresourceType::Camera       != SubresourceType::Light);
    CHECK(SubresourceType::Light        != SubresourceType::AnimationClip);
    CHECK(SubresourceType::AnimationClip != SubresourceType::TransformClip);
}

// ============================================================
// SubresourceLookup enum distinctness
// ============================================================

TEST_CASE("SubresourceLookup enum values are distinct") {
    CHECK(SubresourceLookup::Found    != SubresourceLookup::NotFound);
    CHECK(SubresourceLookup::NotFound != SubresourceLookup::Ambiguous);
    CHECK(SubresourceLookup::Found    != SubresourceLookup::Ambiguous);
}

// ============================================================
// ModelResource name-based lookup  (§10.3)
// ============================================================

// Helper: build a ModelResource with hand-crafted nodes
static ModelResource make_model_with_nodes() {
    ModelResource r;

    // Named node "root"
    ModelNode n1;
    n1.id.local_id    = 1;
    n1.id.type        = SubresourceType::Node;
    n1.id.source_name = "root";
    r.nodes.push_back(std::move(n1));

    // Named node "arm"
    ModelNode n2;
    n2.id.local_id    = 2;
    n2.id.type        = SubresourceType::Node;
    n2.id.source_name = "arm";
    r.nodes.push_back(std::move(n2));

    // Unnamed node
    ModelNode n3;
    n3.id.local_id    = 3;
    n3.id.type        = SubresourceType::Node;
    n3.id.source_name = "";
    r.nodes.push_back(std::move(n3));

    // Duplicate named node "arm"
    ModelNode n4;
    n4.id.local_id    = 4;
    n4.id.type        = SubresourceType::Node;
    n4.id.source_name = "arm";
    r.nodes.push_back(std::move(n4));

    return r;
}

TEST_CASE("ModelResource::find_node returns Found for a unique name") {
    ModelResource r = make_model_with_nodes();
    SubresourceId out{};
    const SubresourceLookup result = r.find_node("root", out);
    CHECK(result == SubresourceLookup::Found);
    CHECK(out.local_id == 1);
    CHECK(out.source_name == "root");
}

TEST_CASE("ModelResource::find_node returns NotFound for unknown name") {
    ModelResource r = make_model_with_nodes();
    SubresourceId out{};
    CHECK(r.find_node("nonexistent", out) == SubresourceLookup::NotFound);
    CHECK(!out.is_valid());
}

TEST_CASE("ModelResource::find_node returns Ambiguous for duplicate names") {
    ModelResource r = make_model_with_nodes();
    SubresourceId out{};
    CHECK(r.find_node("arm", out) == SubresourceLookup::Ambiguous);
}

TEST_CASE("ModelResource::find_node NotFound does not modify out") {
    ModelResource r = make_model_with_nodes();
    SubresourceId out{};
    out.local_id    = 99;
    out.source_name = "sentinel";
    const SubresourceLookup lr = r.find_node("missing", out);
    CHECK(lr == SubresourceLookup::NotFound);
    // Out was not modified on NotFound
    CHECK(out.local_id == 99);
}

// ============================================================
// find_primitive
// ============================================================

static ModelResource make_model_with_primitives() {
    ModelResource r;
    ModelPrimitive p1;
    p1.id.local_id    = 10;
    p1.id.type        = SubresourceType::MeshPrimitive;
    p1.id.source_name = "body";
    r.primitives.push_back(p1);

    ModelPrimitive p2;
    p2.id.local_id    = 11;
    p2.id.type        = SubresourceType::MeshPrimitive;
    p2.id.source_name = "";
    r.primitives.push_back(p2);
    return r;
}

TEST_CASE("ModelResource::find_primitive returns Found for named primitive") {
    ModelResource r = make_model_with_primitives();
    SubresourceId out{};
    CHECK(r.find_primitive("body", out) == SubresourceLookup::Found);
    CHECK(out.local_id == 10);
}

TEST_CASE("ModelResource::find_primitive returns Found for empty-name primitive") {
    ModelResource r = make_model_with_primitives();
    SubresourceId out{};
    const SubresourceLookup result = r.find_primitive("", out);
    CHECK(result == SubresourceLookup::Found);
    CHECK(out.local_id == 11);
}

// ============================================================
// find_camera / find_light
// ============================================================

static ModelResource make_model_with_camera_and_light() {
    ModelResource r;

    ModelCamera cam;
    cam.id.local_id    = 20;
    cam.id.type        = SubresourceType::Camera;
    cam.id.source_name = "main-cam";
    r.cameras.push_back(cam);

    ModelLight light;
    light.id.local_id    = 30;
    light.id.type        = SubresourceType::Light;
    light.id.source_name = "sun";
    light.type           = ModelLight::Type::Directional;
    r.lights.push_back(light);

    return r;
}

TEST_CASE("ModelResource::find_camera returns Found for named camera") {
    ModelResource r = make_model_with_camera_and_light();
    SubresourceId out{};
    CHECK(r.find_camera("main-cam", out) == SubresourceLookup::Found);
    CHECK(out.local_id == 20);
}

TEST_CASE("ModelResource::find_camera returns NotFound for missing camera") {
    ModelResource r = make_model_with_camera_and_light();
    SubresourceId out{};
    CHECK(r.find_camera("no-cam", out) == SubresourceLookup::NotFound);
}

TEST_CASE("ModelResource::find_light returns Found for named light") {
    ModelResource r = make_model_with_camera_and_light();
    SubresourceId out{};
    CHECK(r.find_light("sun", out) == SubresourceLookup::Found);
    CHECK(out.local_id == 30);
}

// ============================================================
// ModelLight type enum
// ============================================================

TEST_CASE("ModelLight::Type enum values are distinct") {
    CHECK(ModelLight::Type::Directional != ModelLight::Type::Point);
    CHECK(ModelLight::Type::Point       != ModelLight::Type::Spot);
}
