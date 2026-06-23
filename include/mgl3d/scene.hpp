#pragma once

// ============================================================
// mgl3d/scene.hpp — Public scene system surface (E5a)
//
// Covers §12 (scene graph, entity generations, hierarchy,
// transform propagation, visibility, bounds) and atomic
// model/scene-resource instantiation (§10/§12 overlap).
// All types are engine-owned values and opaque service classes.
// ============================================================

#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

#include <mgl3d/asset.hpp>
#include <mgl3d/export.hpp>
#include <mgl3d/handle.hpp>
#include <mgl3d/math.hpp>

namespace mgl3d {

// ============================================================
// Entity and scene-instance handles
// ============================================================

struct EntityTag {};
using EntityHandle = Handle<EntityTag>;

struct SceneInstanceTag {};
using SceneInstanceHandle = Handle<SceneInstanceTag>;

// ============================================================
// Local TRS transform stored on each entity
// ============================================================

struct LocalTransform {
    Vec3 translation{};
    Quat rotation{Quat::identity()};
    Vec3 scale{1.0f, 1.0f, 1.0f};
};

// ============================================================
// Destruction policy — what happens to children when an entity
// is destroyed.
// ============================================================

enum class DestroyPolicy : std::uint8_t {
    DestroyChildren,   // recursively destroy all descendants (default)
    ReparentToParent,  // reparent children to the destroyed entity's parent
    ReparentToRoot,    // detach children, making them root entities
};

// ============================================================
// Reparent policy — how local transform is adjusted when the
// parent changes.
// ============================================================

enum class ReparentPolicy : std::uint8_t {
    KeepWorldTransform, // recompute local so world transform is preserved
    KeepLocalTransform, // keep local as-is; world changes after next propagate
};

// ============================================================
// EntityGroup — which update group the entity is bound to.
// An entity with group == None is inactive; active_in_hierarchy
// returns false for it and all its descendants.
// ============================================================

enum class EntityGroup : std::uint8_t {
    Running,    // receives fixed updates
    Paused,     // no fixed updates, time preserved
    SingleStep, // advances one tick then reverts to Paused
    None,       // excluded from all updates (inactive)
};

// ============================================================
// Model instantiation options and result
// ============================================================

struct ModelInstanceOptions {
    Mat4        world_transform{Mat4::identity()};
    EntityGroup group{EntityGroup::Running};
    bool        visible{true};
};

struct ModelInstanceResult {
    SceneInstanceHandle       instance{};
    EntityHandle              root_entity{};
    std::vector<EntityHandle> node_entities{};  // index i → entity for nodes[i]
};

// ============================================================
// SceneSystem — entity lifecycle, hierarchy, transforms,
// visibility, bounds, and atomic model instantiation (§12)
// ============================================================

class MGL3D_API SceneSystem final {
public:
    SceneSystem();
    ~SceneSystem();

    SceneSystem(const SceneSystem&) = delete;
    SceneSystem& operator=(const SceneSystem&) = delete;

    void shutdown() noexcept;

    // -- Entity lifecycle ------------------------------------

    [[nodiscard]] EntityHandle   create_entity();
    void                         destroy_entity(EntityHandle h,
                                                DestroyPolicy policy =
                                                    DestroyPolicy::DestroyChildren) noexcept;
    [[nodiscard]] bool           entity_valid(EntityHandle h) const noexcept;
    [[nodiscard]] std::uint32_t  entity_count()               const noexcept;

    // -- Hierarchy -------------------------------------------

    // Attach child to parent.  No-op if either handle is invalid
    // or if it would create a cycle.
    void set_parent(EntityHandle child, EntityHandle parent,
                    ReparentPolicy policy = ReparentPolicy::KeepWorldTransform) noexcept;

    // Remove child from its current parent (becomes a root entity).
    void detach_from_parent(EntityHandle child,
                            ReparentPolicy policy = ReparentPolicy::KeepWorldTransform) noexcept;

    [[nodiscard]] EntityHandle  parent(EntityHandle child)                      const noexcept;
    [[nodiscard]] std::uint32_t child_count(EntityHandle parent)                const noexcept;
    [[nodiscard]] EntityHandle  child_at(EntityHandle parent, std::uint32_t i)  const noexcept;

    // -- Transform -------------------------------------------

    void                       set_local_transform(EntityHandle h, const LocalTransform& t) noexcept;
    [[nodiscard]] LocalTransform local_transform(EntityHandle h)      const noexcept;
    [[nodiscard]] Mat4           world_transform(EntityHandle h)      const noexcept;
    [[nodiscard]] Mat4           prev_world_transform(EntityHandle h) const noexcept;

    // -- Visibility ------------------------------------------

    void               set_visible(EntityHandle h, bool visible)     noexcept;
    [[nodiscard]] bool visible(EntityHandle h)                       const noexcept;
    [[nodiscard]] bool visible_in_hierarchy(EntityHandle h)          const noexcept;

    // -- Update group / active state -------------------------

    void                         set_entity_group(EntityHandle h, EntityGroup group) noexcept;
    [[nodiscard]] EntityGroup    entity_group(EntityHandle h)                        const noexcept;
    // Returns false if this entity OR any ancestor has group == None.
    [[nodiscard]] bool           active_in_hierarchy(EntityHandle h)                 const noexcept;

    // -- Bounds ----------------------------------------------

    void               set_local_bounds(EntityHandle h, const Aabb& bounds) noexcept;
    [[nodiscard]] Aabb local_bounds(EntityHandle h)                          const noexcept;
    [[nodiscard]] Aabb world_bounds(EntityHandle h)                          const noexcept;

    // -- Model instantiation (§10/§12) ----------------------
    // Returns false and leaves out unchanged if the model is not Ready
    // or an internal allocation fails.  On failure, any partially created
    // entities are rolled back atomically.
    [[nodiscard]] bool instantiate_model(ModelHandle              model,
                                          const AssetSystem&       assets,
                                          const ModelInstanceOptions& opts,
                                          ModelInstanceResult&     out);

    void               destroy_instance(SceneInstanceHandle h)   noexcept;
    [[nodiscard]] bool instance_valid(SceneInstanceHandle h)      const noexcept;
    [[nodiscard]] ModelHandle instance_model(SceneInstanceHandle h) const noexcept;

    // -- Frame update ----------------------------------------

    // Propagate world transforms in parent-before-child BFS order.
    // Also saves prev_world_transform from the previous call.
    void propagate_transforms() noexcept;

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

}  // namespace mgl3d
