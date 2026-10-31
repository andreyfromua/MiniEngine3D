#include "render_submission_builder.hpp"

#include <memory>

void RenderSubmissionBuilder::append_scene_entities(
    const SceneManifest& manifest,
    EngineServices& services,
    std::vector<RenderSubmission>& submissions) {

    for (const auto& inst : manifest.entities) {
        const ModelResource* res = services.assets().model(inst.model_handle);
        if (!res) { continue; }

        std::shared_ptr<std::vector<Mat4>> joint_palette;
        if (inst.has_skin && services.animators().animator_valid(inst.animator)) {
            auto& anim = services.animators();
            const std::uint32_t jcount = anim.joint_palette_count(inst.animator);
            const JointPaletteEntry* pal = anim.joint_palette(inst.animator);
            if (pal && jcount > 0) {
                joint_palette = std::make_shared<std::vector<Mat4>>();
                joint_palette->resize(jcount);
                for (std::uint32_t ji = 0; ji < jcount; ++ji) {
                    const JointPaletteEntry& e = pal[ji];
                    (*joint_palette)[ji] = Mat4{
                        Vec4{e.row0.x, e.row1.x, e.row2.x, 0.0f},
                        Vec4{e.row0.y, e.row1.y, e.row2.y, 0.0f},
                        Vec4{e.row0.z, e.row1.z, e.row2.z, 0.0f},
                        Vec4{e.row0.w, e.row1.w, e.row2.w, 1.0f},
                    };
                }
            }
        }

        for (const auto& prim : res->primitives) {
            RenderSubmission sub;
            sub.mesh = prim.mesh;
            sub.material = prim.material_instance.is_valid()
                ? prim.material_instance
                : services.assets().fallback_material_instance();

            bool have_node_xf = false;
            if (prim.node_index >= 0
                    && static_cast<std::size_t>(prim.node_index) < inst.node_entities.size()
                    && services.scene().entity_valid(
                           inst.node_entities[static_cast<std::size_t>(prim.node_index)])) {
                sub.transform = services.scene().world_transform(
                    inst.node_entities[static_cast<std::size_t>(prim.node_index)]);
                have_node_xf = true;
            }

            Aabb world_bounds;
            if (!inst.has_skin) {
                world_bounds = prim.bounds;
                if (have_node_xf) {
                    world_bounds = aabb_transform(prim.bounds, sub.transform);
                } else if (services.scene().entity_valid(inst.entity_root)) {
                    const Vec3 off = services.scene().local_transform(inst.entity_root).translation;
                    world_bounds = Aabb{world_bounds.min + off, world_bounds.max + off};
                }
            }

            sub.world_bounds = world_bounds;
            sub.visible = true;
            sub.casts_shadow = inst.player_controlled || inst.has_skin || inst.follower.is_valid();
            sub.joint_palette_ref = joint_palette;
            submissions.push_back(std::move(sub));
        }
    }
}
