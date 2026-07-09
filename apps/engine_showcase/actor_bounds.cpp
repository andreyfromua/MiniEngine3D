#include "actor_bounds.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace {

void include_point(mgl3d::Aabb& bounds, mgl3d::Vec3 p) noexcept {
    if (!bounds.is_valid()) {
        bounds = mgl3d::Aabb{p, p};
        return;
    }

    bounds.min.x = std::min(bounds.min.x, p.x);
    bounds.min.y = std::min(bounds.min.y, p.y);
    bounds.min.z = std::min(bounds.min.z, p.z);
    bounds.max.x = std::max(bounds.max.x, p.x);
    bounds.max.y = std::max(bounds.max.y, p.y);
    bounds.max.z = std::max(bounds.max.z, p.z);
}

std::vector<mgl3d::Mat4> current_skin_matrices(mgl3d::AnimatorSystem& anim,
                                               mgl3d::AnimatorHandle animator) {
    std::vector<mgl3d::Mat4> skin_mats;
    const std::uint32_t joint_count = anim.joint_palette_count(animator);
    const mgl3d::JointPaletteEntry* palette = anim.joint_palette(animator);
    if (!palette || joint_count == 0U) { return skin_mats; }

    skin_mats.resize(joint_count);
    for (std::uint32_t ji = 0; ji < joint_count; ++ji) {
        const mgl3d::JointPaletteEntry& e = palette[ji];
        skin_mats[ji] = mgl3d::Mat4{
            mgl3d::Vec4{e.row0.x, e.row1.x, e.row2.x, 0.0f},
            mgl3d::Vec4{e.row0.y, e.row1.y, e.row2.y, 0.0f},
            mgl3d::Vec4{e.row0.z, e.row1.z, e.row2.z, 0.0f},
            mgl3d::Vec4{e.row0.w, e.row1.w, e.row2.w, 1.0f},
        };
    }
    return skin_mats;
}

[[nodiscard]] std::uint32_t joint_index(float value,
                                        std::size_t joint_count) noexcept {
    const float rounded = value + 0.5f;
    const auto index = static_cast<std::uint32_t>(std::max(0.0f, rounded));
    if (joint_count == 0U) { return 0U; }
    return std::min(index, static_cast<std::uint32_t>(joint_count - 1U));
}

[[nodiscard]] mgl3d::Vec3 skin_position(
    const mgl3d::ModelPrimitive::SkinVertex& vertex,
    const std::vector<mgl3d::Mat4>& skin_mats) noexcept {
    const mgl3d::Vec4 local{
        vertex.position.x,
        vertex.position.y,
        vertex.position.z,
        1.0f
    };
    mgl3d::Vec4 skinned{};

    const float joints[4] = {
        vertex.joints.x, vertex.joints.y, vertex.joints.z, vertex.joints.w
    };
    const float weights[4] = {
        vertex.weights.x, vertex.weights.y, vertex.weights.z, vertex.weights.w
    };

    for (int i = 0; i < 4; ++i) {
        if (weights[i] == 0.0f) { continue; }
        const std::uint32_t ji = joint_index(joints[i], skin_mats.size());
        skinned += (skin_mats[ji] * local) * weights[i];
    }
    return skinned.xyz();
}

}  // namespace

bool compute_animated_actor_bounds(const SceneEntityInstance& actor,
                                   mgl3d::EngineServices& services,
                                   mgl3d::Aabb& out_bounds,
                                   float padding) {
    auto& scene = services.scene();
    auto& anim = services.animators();
    const mgl3d::ModelResource* res = services.assets().model(actor.model_handle);
    if (!res || !actor.has_skin || !anim.animator_valid(actor.animator)) {
        return false;
    }

    const std::vector<mgl3d::Mat4> skin_mats =
        current_skin_matrices(anim, actor.animator);
    if (skin_mats.empty()) { return false; }

    mgl3d::Aabb bounds;
    for (const mgl3d::ModelPrimitive& prim : res->primitives) {
        if (prim.node_index < 0
                || static_cast<std::size_t>(prim.node_index) >= actor.node_entities.size()) {
            continue;
        }

        const mgl3d::EntityHandle node =
            actor.node_entities[static_cast<std::size_t>(prim.node_index)];
        if (!scene.entity_valid(node)) { continue; }

        const mgl3d::Mat4 node_world = scene.world_transform(node);
        if (prim.skin_vertices.empty()) {
            const mgl3d::Aabb rest_bounds =
                mgl3d::aabb_transform(prim.bounds, node_world);
            if (rest_bounds.is_valid()) {
                include_point(bounds, rest_bounds.min);
                include_point(bounds, rest_bounds.max);
            }
            continue;
        }

        for (const mgl3d::ModelPrimitive::SkinVertex& vertex : prim.skin_vertices) {
            include_point(bounds,
                mgl3d::transform_point(node_world, skin_position(vertex, skin_mats)));
        }
    }

    if (!bounds.is_valid()) { return false; }
    out_bounds = bounds.expanded(std::max(0.0f, padding));
    return true;
}

