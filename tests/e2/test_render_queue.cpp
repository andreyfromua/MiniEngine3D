#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <mgl3d/render.hpp>

#include <vector>

using namespace mgl3d;

namespace {

ShaderPackageHandle register_opaque(RenderSystem& render) {
    ShaderPackageDecl decl;
    decl.name = "opaque";
    decl.vertex_source = "void main() {}";
    decl.fragment_source = "void main() {}";
    decl.vertex_contract.push_back({VertexSemantic::Position, 0});
    decl.pipeline.queue = RenderQueueId::Opaque;
    ShaderPackageHandle handle;
    REQUIRE(render.register_shader_package(decl, handle).is_ok());
    return handle;
}

MeshHandle make_triangle(RenderSystem& render) {
    MeshDesc desc;
    desc.topology = PrimitiveTopology::Triangles;
    desc.layout.attributes.push_back({VertexSemantic::Position, 0});
    desc.layout.stride_floats = 3;
    desc.vertex_data = {-0.5f, -0.5f, 0.0f, 0.5f, -0.5f, 0.0f, 0.0f, 0.5f, 0.0f};
    desc.vertex_count = 3;
    desc.bounds = Aabb::from_center_half(Vec3::zero(), Vec3{0.5f, 0.5f, 0.5f});
    MeshHandle mesh;
    MeshInfo info;
    REQUIRE(render.create_mesh(desc, mesh, info).is_ok());
    CHECK(info.vertex_count == 3);
    CHECK(info.index_type == MeshIndexType::None);
    return mesh;
}

MaterialInstanceHandle make_instance(RenderSystem& render, ShaderPackageHandle pkg) {
    MaterialDesc mat_desc;
    mat_desc.package = pkg;
    MaterialHandle material;
    REQUIRE(render.create_material(mat_desc, material).is_ok());
    MaterialInstanceDesc inst_desc;
    inst_desc.base = material;
    MaterialInstanceHandle instance;
    REQUIRE(render.create_material_instance(inst_desc, instance).is_ok());
    return instance;
}

RenderSubmission submission(MeshHandle mesh, MaterialInstanceHandle inst, Vec3 center) {
    RenderSubmission s;
    s.mesh = mesh;
    s.material = inst;
    s.transform = make_translation(center);
    s.world_bounds = Aabb::from_center_half(center, Vec3{0.5f, 0.5f, 0.5f});
    return s;
}

}  // namespace

TEST_CASE("Frustum culling removes off-screen submissions") {
    RenderSystem render;
    const ShaderPackageHandle pkg = register_opaque(render);
    const MeshHandle mesh = make_triangle(render);
    const MaterialInstanceHandle inst = make_instance(render, pkg);

    RenderViewDesc view;
    view.id = 0;
    view.view = look_at(Vec3{0.0f, 0.0f, 5.0f}, Vec3::zero(), Vec3::up());
    view.projection = make_perspective(radians(60.0f), 1.0f, 0.1f, 100.0f);

    std::vector<RenderSubmission> subs;
    subs.push_back(submission(mesh, inst, Vec3{0.0f, 0.0f, 0.0f}));    // in front
    subs.push_back(submission(mesh, inst, Vec3{0.0f, 0.0f, 60.0f}));   // behind camera

    render.reset_counters();
    const std::vector<std::uint32_t> order = render.build_view(view, subs);
    CHECK(render.counters().submitted == 2);
    CHECK(render.counters().culled == 1);
    CHECK(render.counters().drawn == 1);
    CHECK(order.size() == 1);
}

TEST_CASE("Visibility flag and layer mask cull submissions") {
    RenderSystem render;
    const ShaderPackageHandle pkg = register_opaque(render);
    const MeshHandle mesh = make_triangle(render);
    const MaterialInstanceHandle inst = make_instance(render, pkg);

    RenderViewDesc view;
    view.view = look_at(Vec3{0.0f, 0.0f, 5.0f}, Vec3::zero(), Vec3::up());
    view.projection = make_perspective(radians(60.0f), 1.0f, 0.1f, 100.0f);
    view.layer_mask = 0x1;

    std::vector<RenderSubmission> subs;
    RenderSubmission hidden = submission(mesh, inst, Vec3::zero());
    hidden.visible = false;
    RenderSubmission other_layer = submission(mesh, inst, Vec3::zero());
    other_layer.layer_mask = 0x2;  // not in the view mask
    RenderSubmission shown = submission(mesh, inst, Vec3::zero());
    shown.layer_mask = 0x1;
    subs.push_back(hidden);
    subs.push_back(other_layer);
    subs.push_back(shown);

    render.reset_counters();
    (void)render.build_view(view, subs);
    CHECK(render.counters().submitted == 3);
    CHECK(render.counters().culled == 2);
    CHECK(render.counters().drawn == 1);
}

TEST_CASE("Identical mesh/material submissions fold into one instanced batch") {
    RenderSystem render;
    const ShaderPackageHandle pkg = register_opaque(render);
    const MeshHandle mesh = make_triangle(render);
    const MaterialInstanceHandle inst_a = make_instance(render, pkg);
    const MaterialInstanceHandle inst_b = make_instance(render, pkg);

    RenderViewDesc view;
    view.view = look_at(Vec3{0.0f, 0.0f, 5.0f}, Vec3::zero(), Vec3::up());
    view.projection = make_perspective(radians(60.0f), 1.0f, 0.1f, 100.0f);

    std::vector<RenderSubmission> subs;
    subs.push_back(submission(mesh, inst_a, Vec3{0.0f, 0.0f, 0.0f}));
    subs.push_back(submission(mesh, inst_a, Vec3{0.2f, 0.0f, 0.0f}));  // same mesh+material
    subs.push_back(submission(mesh, inst_b, Vec3{-0.2f, 0.0f, 0.0f}));  // different material

    render.reset_counters();
    (void)render.build_view(view, subs);
    CHECK(render.counters().drawn == 3);
    CHECK(render.counters().draw_calls == 2);          // batch(inst_a) + single(inst_b)
    CHECK(render.counters().instanced_batches == 1);   // the inst_a pair
    CHECK(render.counters().program_binds == 1);       // shared package
}
