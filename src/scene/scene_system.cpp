// ============================================================
// scene_system.cpp — E5a scene graph implementation
// ============================================================

#include <mgl3d/scene.hpp>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <vector>

#include <mgl3d/math.hpp>

namespace mgl3d {

// ============================================================
// Internal helpers
// ============================================================

namespace {

// Build a column-major Mat4 from TRS components.
Mat4 trs_to_mat4(const LocalTransform& t) noexcept {
    Mat4 m = quat_to_mat4(t.rotation);
    m.columns[0] = Vec4{m.columns[0].xyz() * t.scale.x, 0.0f};
    m.columns[1] = Vec4{m.columns[1].xyz() * t.scale.y, 0.0f};
    m.columns[2] = Vec4{m.columns[2].xyz() * t.scale.z, 0.0f};
    m.columns[3] = Vec4{t.translation.x, t.translation.y, t.translation.z, 1.0f};
    return m;
}

// Decompose a column-major Mat4 into TRS.
// Assumes no shear or negative scale on more than one axis.
LocalTransform mat4_to_trs(const Mat4& m) noexcept {
    LocalTransform t;
    t.translation = {m.columns[3].x, m.columns[3].y, m.columns[3].z};

    const Vec3 sx = m.columns[0].xyz();
    const Vec3 sy = m.columns[1].xyz();
    const Vec3 sz = m.columns[2].xyz();

    t.scale.x = sx.length();
    t.scale.y = sy.length();
    t.scale.z = sz.length();

    // Rebuild a pure-rotation matrix for quat_from_mat4.
    Mat4 rot = Mat4::identity();
    if (t.scale.x > 1e-7f) rot.columns[0] = Vec4{sx / t.scale.x, 0.0f};
    if (t.scale.y > 1e-7f) rot.columns[1] = Vec4{sy / t.scale.y, 0.0f};
    if (t.scale.z > 1e-7f) rot.columns[2] = Vec4{sz / t.scale.z, 0.0f};
    t.rotation = quat_from_mat4(rot);
    return t;
}

}  // namespace

// ============================================================
// SceneSystem::Impl
// ============================================================

struct EntityRecord {
    bool        alive{false};
    LocalTransform local{};
    Mat4           world_xf{Mat4::identity()};
    Mat4           prev_world_xf{Mat4::identity()};
    EntityHandle   parent{};
    std::vector<EntityHandle> children{};
    bool        self_visible{true};
    EntityGroup group{EntityGroup::Running};
    Aabb        local_bounds{};
};

struct SceneInstanceRecord {
    bool      alive{false};
    ModelHandle model{};
    std::vector<EntityHandle> node_entities{};
};

struct SceneSystem::Impl {
    HandlePool<EntityTag>        entity_pool;
    std::vector<EntityRecord>       entities;

    HandlePool<SceneInstanceTag> instance_pool;
    std::vector<SceneInstanceRecord> instances;

    std::uint32_t alive_entity_count{0};

    // ---- helpers -------------------------------------------

    EntityRecord* get(EntityHandle h) noexcept {
        if (!h.is_valid() || !entity_pool.is_valid(h)) { return nullptr; }
        return &entities[h.index];
    }
    const EntityRecord* get(EntityHandle h) const noexcept {
        if (!h.is_valid() || !entity_pool.is_valid(h)) { return nullptr; }
        return &entities[h.index];
    }

    SceneInstanceRecord* get(SceneInstanceHandle h) noexcept {
        if (!h.is_valid() || !instance_pool.is_valid(h)) { return nullptr; }
        return &instances[h.index];
    }
    const SceneInstanceRecord* get(SceneInstanceHandle h) const noexcept {
        if (!h.is_valid() || !instance_pool.is_valid(h)) { return nullptr; }
        return &instances[h.index];
    }

    EntityHandle acquire_entity() {
        EntityHandle h = entity_pool.acquire();
        if (h.index >= entities.size()) { entities.resize(h.index + 1); }
        entities[h.index] = EntityRecord{};
        entities[h.index].alive = true;
        ++alive_entity_count;
        return h;
    }

    void release_entity(EntityHandle h) {
        if (!entity_pool.is_valid(h)) { return; }
        auto& e = entities[h.index];
        e.alive = false;
        e.parent = {};
        e.children.clear();
        if (alive_entity_count > 0) { --alive_entity_count; }
        entity_pool.release(h);
    }

    // Detach child from its current parent (without touching the child's parent field yet).
    void remove_from_parent_children(EntityHandle child, EntityHandle parent_h) noexcept {
        auto* p = get(parent_h);
        if (!p) { return; }
        auto& ch = p->children;
        ch.erase(std::remove_if(ch.begin(), ch.end(),
            [child](EntityHandle c){ return c.index == child.index && c.generation == child.generation; }),
            ch.end());
    }

    // Recursively destroy, returning nothing (children destroyed first).
    void destroy_recursive(EntityHandle h) noexcept {
        auto* e = get(h);
        if (!e) { return; }

        auto children_copy = e->children;
        for (EntityHandle ch : children_copy) {
            destroy_recursive(ch);
        }
        release_entity(h);
    }
};

// ============================================================
// SceneSystem
// ============================================================

SceneSystem::SceneSystem() : impl_(std::make_unique<Impl>()) {}
SceneSystem::~SceneSystem() { shutdown(); }

void SceneSystem::shutdown() noexcept {
    if (!impl_) { return; }
    impl_->entities.clear();
    impl_->entity_pool.clear();
    impl_->instances.clear();
    impl_->instance_pool.clear();
    impl_->alive_entity_count = 0;
}

// ---- Entity lifecycle --------------------------------------

EntityHandle SceneSystem::create_entity() {
    return impl_->acquire_entity();
}

void SceneSystem::destroy_entity(EntityHandle h, DestroyPolicy policy) noexcept {
    auto* e = impl_->get(h);
    if (!e) { return; }

    auto children_copy = e->children;

    switch (policy) {
        case DestroyPolicy::DestroyChildren:
            for (EntityHandle ch : children_copy) { destroy_entity(ch, policy); }
            break;
        case DestroyPolicy::ReparentToParent:
            for (EntityHandle ch : children_copy) {
                set_parent(ch, e->parent, ReparentPolicy::KeepWorldTransform);
            }
            break;
        case DestroyPolicy::ReparentToRoot:
            for (EntityHandle ch : children_copy) {
                detach_from_parent(ch, ReparentPolicy::KeepWorldTransform);
            }
            break;
    }

    // Detach from own parent
    impl_->remove_from_parent_children(h, e->parent);
    impl_->release_entity(h);
}

bool SceneSystem::entity_valid(EntityHandle h) const noexcept {
    return impl_->get(h) != nullptr;
}

std::uint32_t SceneSystem::entity_count() const noexcept {
    return impl_->alive_entity_count;
}

// ---- Hierarchy ---------------------------------------------

void SceneSystem::set_parent(EntityHandle child, EntityHandle parent_h,
                              ReparentPolicy policy) noexcept {
    auto* ce = impl_->get(child);
    if (!ce) { return; }
    if (parent_h.is_valid() && !impl_->entity_pool.is_valid(parent_h)) { return; }

    // Guard against cycles: walk up from new parent and check for child.
    EntityHandle cursor = parent_h;
    while (cursor.is_valid() && impl_->entity_pool.is_valid(cursor)) {
        if (cursor.index == child.index && cursor.generation == child.generation) { return; }
        cursor = impl_->entities[cursor.index].parent;
    }

    // Save world transform before reparenting if needed.
    Mat4 world_before = ce->world_xf;

    // Remove from old parent
    impl_->remove_from_parent_children(child, ce->parent);
    ce->parent = parent_h;

    // Attach to new parent
    if (parent_h.is_valid() && impl_->entity_pool.is_valid(parent_h)) {
        impl_->entities[parent_h.index].children.push_back(child);
    }

    // Adjust local so world stays the same.
    if (policy == ReparentPolicy::KeepWorldTransform) {
        if (parent_h.is_valid() && impl_->entity_pool.is_valid(parent_h)) {
            Mat4 inv_parent = inverse(impl_->entities[parent_h.index].world_xf);
            ce->local = mat4_to_trs(inv_parent * world_before);
        } else {
            ce->local = mat4_to_trs(world_before);
        }
    }
}

void SceneSystem::detach_from_parent(EntityHandle child, ReparentPolicy policy) noexcept {
    set_parent(child, EntityHandle::null(), policy);
}

EntityHandle SceneSystem::parent(EntityHandle child) const noexcept {
    const auto* e = impl_->get(child);
    return e ? e->parent : EntityHandle::null();
}

std::uint32_t SceneSystem::child_count(EntityHandle parent_h) const noexcept {
    const auto* e = impl_->get(parent_h);
    return e ? static_cast<std::uint32_t>(e->children.size()) : 0u;
}

EntityHandle SceneSystem::child_at(EntityHandle parent_h, std::uint32_t i) const noexcept {
    const auto* e = impl_->get(parent_h);
    if (!e || i >= e->children.size()) { return {}; }
    return e->children[i];
}

// ---- Transform ---------------------------------------------

void SceneSystem::set_local_transform(EntityHandle h, const LocalTransform& t) noexcept {
    auto* e = impl_->get(h);
    if (e) { e->local = t; }
}

LocalTransform SceneSystem::local_transform(EntityHandle h) const noexcept {
    const auto* e = impl_->get(h);
    return e ? e->local : LocalTransform{};
}

Mat4 SceneSystem::world_transform(EntityHandle h) const noexcept {
    const auto* e = impl_->get(h);
    return e ? e->world_xf : Mat4::identity();
}

Mat4 SceneSystem::prev_world_transform(EntityHandle h) const noexcept {
    const auto* e = impl_->get(h);
    return e ? e->prev_world_xf : Mat4::identity();
}

// ---- Visibility --------------------------------------------

void SceneSystem::set_visible(EntityHandle h, bool v) noexcept {
    auto* e = impl_->get(h);
    if (e) { e->self_visible = v; }
}

bool SceneSystem::visible(EntityHandle h) const noexcept {
    const auto* e = impl_->get(h);
    return e && e->self_visible;
}

bool SceneSystem::visible_in_hierarchy(EntityHandle h) const noexcept {
    EntityHandle cursor = h;
    while (cursor.is_valid()) {
        const auto* e = impl_->get(cursor);
        if (!e) { return false; }
        if (!e->self_visible) { return false; }
        cursor = e->parent;
    }
    return true;
}

// ---- Active / update group ---------------------------------

void SceneSystem::set_entity_group(EntityHandle h, EntityGroup group) noexcept {
    auto* e = impl_->get(h);
    if (e) { e->group = group; }
}

EntityGroup SceneSystem::entity_group(EntityHandle h) const noexcept {
    const auto* e = impl_->get(h);
    return e ? e->group : EntityGroup::None;
}

bool SceneSystem::active_in_hierarchy(EntityHandle h) const noexcept {
    EntityHandle cursor = h;
    while (cursor.is_valid()) {
        const auto* e = impl_->get(cursor);
        if (!e) { return false; }
        if (e->group == EntityGroup::None) { return false; }
        cursor = e->parent;
    }
    return true;
}

// ---- Bounds ------------------------------------------------

void SceneSystem::set_local_bounds(EntityHandle h, const Aabb& bounds) noexcept {
    auto* e = impl_->get(h);
    if (e) { e->local_bounds = bounds; }
}

Aabb SceneSystem::local_bounds(EntityHandle h) const noexcept {
    const auto* e = impl_->get(h);
    return e ? e->local_bounds : Aabb{};
}

Aabb SceneSystem::world_bounds(EntityHandle h) const noexcept {
    const auto* e = impl_->get(h);
    if (!e) { return {}; }
    return aabb_transform(e->local_bounds, e->world_xf);
}

// ---- Model instantiation -----------------------------------

bool SceneSystem::instantiate_model(ModelHandle                   model,
                                    const AssetSystem&            assets,
                                    const ModelInstanceOptions&   opts,
                                    ModelInstanceResult&          out) {
    if (assets.model_state(model) != AssetState::Ready) { return false; }
    const ModelResource* res = assets.model(model);
    if (!res) { return false; }

    const std::size_t node_count = res->nodes.size();
    std::vector<EntityHandle> node_entities(node_count);

    // Allocate all entities (rollback on failure — though create_entity doesn't fail currently).
    for (std::size_t i = 0; i < node_count; ++i) {
        node_entities[i] = create_entity();
    }

    // Wire up hierarchy and set local transforms.
    for (std::size_t i = 0; i < node_count; ++i) {
        const ModelNode& node = res->nodes[i];
        EntityHandle     ent  = node_entities[i];

        // Local transform from the node.
        LocalTransform local;
        local.translation = node.translation;
        local.rotation    = node.rotation;
        local.scale       = node.scale;
        set_local_transform(ent, local);

        // Parent.
        if (node.parent_index >= 0 &&
            static_cast<std::size_t>(node.parent_index) < node_count) {
            // Use KeepLocalTransform: we want the authored local; world propagates later.
            set_parent(ent, node_entities[static_cast<std::size_t>(node.parent_index)],
                       ReparentPolicy::KeepLocalTransform);
        }

        set_entity_group(ent, opts.group);
        set_visible(ent, opts.visible);
    }

    // Apply the root world transform to every root node.
    // (Root nodes have no parent in the scene.)
    for (std::size_t i = 0; i < node_count; ++i) {
        const ModelNode& node = res->nodes[i];
        EntityHandle     ent  = node_entities[i];
        if (node.parent_index < 0) {
            // Compose opts.world_transform with the node's local.
            auto& e    = impl_->entities[ent.index];
            Mat4 local = trs_to_mat4(e.local);
            e.local    = mat4_to_trs(opts.world_transform * local);
        }
    }

    // Propagate transforms so world matrices are up-to-date immediately.
    propagate_transforms();

    // Register the scene instance.
    SceneInstanceHandle ih = impl_->instance_pool.acquire();
    if (ih.index >= impl_->instances.size()) {
        impl_->instances.resize(ih.index + 1);
    }
    auto& inst          = impl_->instances[ih.index];
    inst.alive         = true;
    inst.model         = model;
    inst.node_entities = node_entities;

    // Fill result.
    out.instance      = ih;
    out.node_entities = node_entities;
    out.root_entity   = EntityHandle::null();
    for (std::size_t i = 0; i < node_count; ++i) {
        if (res->nodes[i].parent_index < 0) {
            out.root_entity = node_entities[i];
            break;
        }
    }

    return true;
}

void SceneSystem::destroy_instance(SceneInstanceHandle h) noexcept {
    auto* inst = impl_->get(h);
    if (!inst) { return; }

    for (EntityHandle ent : inst->node_entities) {
        // Destroy only the root entities; others will be destroyed via DestroyChildren.
        if (entity_valid(ent)) {
            const auto* e = impl_->get(ent);
            if (e && !e->parent.is_valid()) {
                destroy_entity(ent, DestroyPolicy::DestroyChildren);
            }
        }
    }

    inst->alive = false;
    inst->node_entities.clear();
    impl_->instance_pool.release(h);
}

bool SceneSystem::instance_valid(SceneInstanceHandle h) const noexcept {
    return impl_->get(h) != nullptr;
}

ModelHandle SceneSystem::instance_model(SceneInstanceHandle h) const noexcept {
    const auto* inst = impl_->get(h);
    return inst ? inst->model : ModelHandle::null();
}

// ---- Transform propagation ---------------------------------

void SceneSystem::propagate_transforms() noexcept {
    // BFS from all root entities (those with no parent).
    // Use a simple work queue.
    std::vector<std::uint32_t> queue;
    queue.reserve(impl_->alive_entity_count);

    const std::size_t n = impl_->entities.size();
    for (std::size_t i = 0; i < n; ++i) {
        const auto& e = impl_->entities[i];
        if (!e.alive) { continue; }
        if (!e.parent.is_valid() || !impl_->entity_pool.is_valid(e.parent)) {
            queue.push_back(static_cast<std::uint32_t>(i));
        }
    }

    std::size_t head = 0;
    while (head < queue.size()) {
        const std::uint32_t idx = queue[head++];
        auto& e = impl_->entities[idx];
        if (!e.alive) { continue; }

        e.prev_world_xf = e.world_xf;
        const Mat4 local_mat = trs_to_mat4(e.local);

        if (e.parent.is_valid() && impl_->entity_pool.is_valid(e.parent)) {
            e.world_xf = impl_->entities[e.parent.index].world_xf * local_mat;
        } else {
            e.world_xf = local_mat;
        }

        for (const EntityHandle child : e.children) {
            if (child.is_valid() && impl_->entity_pool.is_valid(child)) {
                queue.push_back(child.index);
            }
        }
    }
}

}  // namespace mgl3d
