#include "platformer_app.hpp"

#include "render_submission_builder.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <utility>

using namespace mgl3d;

PlatformerApp::PlatformerApp(std::string scene_path)
    : scene_path_(std::move(scene_path)) {}

// ============================================================
// Lifecycle
// ============================================================

Status PlatformerApp::on_initialize(EngineServices& services) {
    services_ = &services;
    // Do not force a size here: the platform reports the real framebuffer size via
    // on_resize (on web, the HiDPI canvas size; on native, the window). The header
    // defaults (1280x720) stand only until the first resize is delivered.

    frontend_ = make_demo_frontend();
    (void)frontend_->initialize(services);

    // Built-in shaders.
    (void)services.render().register_built_in_shaders();
    (void)services.render().compile_programs();

    lighting_.initialize(services);
    particle_fx_.initialize(services);
    shuriken_projectiles_.initialize(services);

    // Single fixed scene: no registry/switcher. One entry keeps the reused UI
    // draw-context contract satisfied.
    single_scene_registry_.scenes.clear();
    single_scene_registry_.scenes.push_back({"Infinite Corridor", scene_path_});
    single_scene_registry_.startup_path = scene_path_;

    if (scene_path_.empty()) {
        return Status::failure(StatusCode::application_initialization_failed,
                               "platformer_playable_demo: no scene path configured");
    }
    return load_scene(services, scene_path_);
}

Status PlatformerApp::load_scene(EngineServices& services, const std::string& path) {
    hero_controller_.teardown(services);
    shuriken_projectiles_.clear();
    if (scene_manifest_.valid) {
        loader_.unload(scene_manifest_, services);
    }

    scene_path_     = path;
    scene_manifest_ = loader_.load(path, services);
    if (!scene_manifest_.valid) {
        return Status::failure(StatusCode::runtime_failure,
                               "failed to load scene: " + path);
    }

    lighting_.adopt_scene_lights(scene_manifest_, services);

    if (scene_manifest_.camera.present) {
        camera_.azimuth   = scene_manifest_.camera.azimuth;
        camera_.elevation = scene_manifest_.camera.elevation;
        camera_.distance  = scene_manifest_.camera.distance;
        camera_.target    = scene_manifest_.camera.target;
        if (scene_manifest_.camera.has_position) {
            camera_.set_from_eye(scene_manifest_.camera.position);
        }
    }

    hero_controller_.setup(scene_manifest_, services);

    // Snap path-follower entities to path start.
    for (auto& inst : scene_manifest_.entities) {
        if (!services.paths().follower_valid(inst.follower))  { continue; }
        if (!services.paths().path_valid(inst.follower_path)) { continue; }
        if (!services.scene().entity_valid(inst.entity_root)) { continue; }
        const PathSample s0 = services.paths().sample_by_distance(inst.follower_path, 0.0f);
        LocalTransform lt   = services.scene().local_transform(inst.entity_root);
        lt.translation      = s0.position;
        lt.translation.y    = std::max(lt.translation.y, 0.0f);
        services.scene().set_local_transform(inst.entity_root, lt);
    }

    hero_controller_.reset_motion(crate_obstacles_);

    particle_fx_.place_sources(scene_manifest_.particle_sources, lighting_.spot_lights(), services);
    crate_obstacles_.setup(scene_manifest_, hero_controller_.controlled_entity_index(), services);
    setup_infinite_corridor(services);

    return Status::success();
}

// ============================================================
// Infinite corridor (reused technique)
// ============================================================

void PlatformerApp::setup_infinite_corridor(EngineServices& services) {
    tile_segment_indices_.clear();
    tile_length_   = 0.0f;
    tile_center_x_ = 0.0f;
    tile_placed_   = false;

    for (std::size_t i = 0; i < scene_manifest_.entities.size(); ++i) {
        if (scene_manifest_.entities[i].tile_x) {
            tile_segment_indices_.push_back(static_cast<int>(i));
        }
    }
    if (tile_segment_indices_.size() < 2) { tile_segment_indices_.clear(); return; }

    auto& scene = services.scene();
    scene.propagate_transforms();
    const auto& seg = scene_manifest_.entities[static_cast<std::size_t>(tile_segment_indices_[0])];
    const ModelResource* res = services.assets().model(seg.model_handle);
    float xmin = std::numeric_limits<float>::max();
    float xmax = std::numeric_limits<float>::lowest();
    if (res) {
        for (const auto& prim : res->primitives) {
            Mat4 xf = Mat4::identity();
            if (prim.node_index >= 0
                    && static_cast<std::size_t>(prim.node_index) < seg.node_entities.size()
                    && scene.entity_valid(seg.node_entities[static_cast<std::size_t>(prim.node_index)])) {
                xf = scene.world_transform(seg.node_entities[static_cast<std::size_t>(prim.node_index)]);
            }
            const Aabb wb = aabb_transform(prim.bounds, xf);
            xmin = std::min(xmin, wb.min.x);
            xmax = std::max(xmax, wb.max.x);
        }
    }
    if (xmax <= xmin) { tile_segment_indices_.clear(); return; }
    const float bounds_w = xmax - xmin;
    const float overlap  = clamp(scene_manifest_.segment_overlap, 0.0f, bounds_w * 0.9f);
    tile_length_   = bounds_w - overlap;
    tile_center_x_ = 0.5f * (xmin + xmax);
    crate_obstacles_.set_tile_metrics(tile_center_x_, tile_length_);

    std::fprintf(stdout,
        "[PlatformerDemo] Infinite corridor: %zu segments, bounds %.2f, overlap %.2f, step %.2f\n",
        tile_segment_indices_.size(), bounds_w, overlap, tile_length_);

    update_infinite_corridor();
}

void PlatformerApp::update_infinite_corridor() {
    if (tile_segment_indices_.size() < 2 || tile_length_ <= 0.0f) { return; }
    const int controlled_entity_idx = hero_controller_.controlled_entity_index();
    if (controlled_entity_idx < 0 || !services_) { return; }
    auto& scene = services_->scene();

    const auto& hero =
        scene_manifest_.entities[static_cast<std::size_t>(controlled_entity_idx)];
    if (!scene.entity_valid(hero.entity_root)) { return; }
    const float hero_x = scene.local_transform(hero.entity_root).translation.x;

    const float L  = tile_length_;
    const int   n  = static_cast<int>(std::lround((hero_x - tile_center_x_) / L));
    const float off0 = static_cast<float>(n) * L;
    const int   s  = (hero_x - (tile_center_x_ + off0)) >= 0.0f ? 1 : -1;
    const float off1 = static_cast<float>(n + s) * L;

    auto place = [&](int ent_idx, float ox) {
        const auto& e = scene_manifest_.entities[static_cast<std::size_t>(ent_idx)];
        if (!scene.entity_valid(e.entity_root)) { return; }
        LocalTransform lt = scene.local_transform(e.entity_root);
        lt.translation.x  = ox;
        scene.set_local_transform(e.entity_root, lt);
    };
    place(tile_segment_indices_[0], off0);
    place(tile_segment_indices_[1], off1);

    if (tile_placed_ && off0 == tile_off0_ && off1 == tile_off1_) { return; }
    tile_off0_ = off0;
    tile_off1_ = off1;
    tile_placed_ = true;

    lighting_.set_tiled_spot_lights(off0, off1, *services_);
    particle_fx_.place_sources(scene_manifest_.particle_sources, lighting_.spot_lights(), *services_);
    crate_obstacles_.regenerate_tiles(n, off0, n + s, off1);
}

// ============================================================
// Simulation
// ============================================================

void PlatformerApp::on_fixed_update(const FixedUpdateContext& ctx) {
    if (!services_) { return; }

    auto& input = services_->input();
    particle_fx_.rebuild_pending(*services_);
    const InputSnapshot& snap = input.current_snapshot();

    if (snap.key_pressed(KeyCode::Escape)) { services_->request_exit(); }

    if (snap.key_pressed(KeyCode::R)) {
        camera_.reset();
        for (const auto& inst : scene_manifest_.entities) {
            if (!services_->paths().follower_valid(inst.follower)) { continue; }
            if (services_->scene().entity_valid(inst.entity_root)) {
                camera_.target = services_->scene()
                    .local_transform(inst.entity_root).translation;
            }
            break;
        }
    }

    const Vec2 mouse_pos   = snap.mouse_position();
    const Vec2 mouse_delta = snap.mouse_delta();
    const bool ui_pointer  = frontend_->captures_pointer();

    if (snap.mouse_button_pressed(MouseButton::Left)) {
        left_dragging_ = true;
        prev_mouse_    = mouse_pos;
    }
    if (snap.mouse_button_released(MouseButton::Left)) { left_dragging_ = false; }
    if (left_dragging_ && !ui_pointer) {
        const Vec3 eye_before = camera_.eye();
        camera_.azimuth   -= mouse_delta.x * 0.008f;
        camera_.elevation += mouse_delta.y * 0.008f;
        camera_.elevation  = clamp(camera_.elevation, -k_half_pi + 0.05f, k_half_pi - 0.05f);
        camera_.target = eye_before - (camera_.eye() - camera_.target);
    }

    if (snap.mouse_button_pressed(MouseButton::Right))  { right_dragging_ = true; }
    if (snap.mouse_button_released(MouseButton::Right)) { right_dragging_ = false; }
    if (right_dragging_ && !ui_pointer) {
        const float pan_scale = camera_.distance * 0.001f;
        camera_.target.x -= mouse_delta.x * pan_scale;
        camera_.target.y += mouse_delta.y * pan_scale;
    }

    const float scroll = snap.scroll_y();
    if (scroll != 0.0f && !ui_pointer) {
        camera_.distance *= (1.0f - scroll * 0.1f);
        camera_.distance = clamp(camera_.distance, 0.1f, 500.0f);
    }

    {
        const float spd = camera_.distance * 0.01f;
        const float az  = camera_.azimuth;
        const Vec3 forward = camera_.forward();
        const Vec3 right_dir{ std::cos(az), 0.0f, -std::sin(az) };
        if (snap.key_held(KeyCode::W)) { camera_.target = camera_.target + forward * spd; }
        if (snap.key_held(KeyCode::S)) { camera_.target = camera_.target - forward * spd; }
        if (snap.key_held(KeyCode::A)) { camera_.target = camera_.target - right_dir * spd; }
        if (snap.key_held(KeyCode::D)) { camera_.target = camera_.target + right_dir * spd; }
    }

    hero_controller_.update_motion(
        ctx, snap, scene_manifest_, *services_, crate_obstacles_, camera_);
    if (hero_controller_.has_controlled_entity()) {
        update_infinite_corridor();
    }
    hero_controller_.update_animation_state(
        ctx, snap, scene_manifest_, *services_, crate_obstacles_);
    hero_controller_.update_animation_shortcuts(
        snap, scene_manifest_, *services_, crate_obstacles_);

    HeroController::ShurikenThrowRequest throw_request;
    if (hero_controller_.consume_shuriken_throw(throw_request)) {
        ShurikenProjectileSystem::ThrowRequest projectile_request;
        projectile_request.position       = throw_request.position;
        projectile_request.direction      = throw_request.direction;
        projectile_request.from_left_hand = throw_request.from_left_hand;
        shuriken_projectiles_.spawn(projectile_request);
    }
    shuriken_projectiles_.update(static_cast<float>(ctx.delta_seconds), crate_obstacles_);

    if (snap.key_pressed(KeyCode::F)) { particle_fx_.burst_sparks(32, *services_); }
    if (snap.key_pressed(KeyCode::Q)) { particle_fx_.cycle_density(-1, *services_); }
    if (snap.key_pressed(KeyCode::E)) { particle_fx_.cycle_density(+1, *services_); }

    frontend_->handle_shortcuts(snap);

    {
        auto& paths = services_->paths();
        auto& scene = services_->scene();
        for (auto& inst : scene_manifest_.entities) {
            if (inst.player_controlled) { continue; }
            if (!paths.follower_valid(inst.follower)) { continue; }
            const FollowerResult fr = paths.update_follower(inst.follower, static_cast<float>(ctx.delta_seconds));
            if (scene.entity_valid(inst.entity_root)) {
                LocalTransform lt = scene.local_transform(inst.entity_root);
                lt.translation   = fr.sample.position;
                lt.translation.y = std::max(lt.translation.y, 0.0f);
                scene.set_local_transform(inst.entity_root, lt);
            }
        }
    }

    hero_controller_.update_socket_particle(particle_fx_, *services_);
    particle_fx_.cull_distant_sources(camera_.target, *services_);
}

// ============================================================
// Presentation
// ============================================================

void PlatformerApp::on_frame(const FrameContext& ctx) {
    if (!services_) { return; }
    auto& renderer = services_->render();

    renderer.set_time(static_cast<float>(ctx.elapsed_seconds));
    fps_counter_.update(ctx.elapsed_seconds);

    submissions_.clear();
    hero_controller_.update_post_animation_throw_collision(
        scene_manifest_, *services_, crate_obstacles_);

    const float aspect = viewport_h_ > 0
        ? static_cast<float>(viewport_w_) / static_cast<float>(viewport_h_)
        : 16.0f / 9.0f;
    const float fov = renderer.active_camera_fov();

    RenderSubmissionBuilder::append_scene_entities(scene_manifest_, *services_, submissions_);
    crate_obstacles_.submit(submissions_);
    shuriken_projectiles_.submit(submissions_);

    particle_fx_.bridge_to_renderer(*services_);
    services_->render().clear_debug_submissions();

    RenderViewDesc view;
    view.id         = 0;
    view.view       = camera_.view_matrix();
    view.projection = camera_.projection_matrix(fov, aspect);
    view.viewport   = {0.0f, 0.0f,
                       static_cast<float>(viewport_w_),
                       static_cast<float>(viewport_h_)};
    view.clear.clear_color = true;
    view.clear.color       = {0.05f, 0.07f, 0.12f, 1.0f};
    view.clear.clear_depth = true;
    view.include_debug     = frontend_->debug_overlays_enabled();
    view.post_profile      = 0;

    renderer.set_render_mode(frontend_->render_mode());
    (void)renderer.build_view(view, submissions_);

    services_->ui().populate_particle_health(services_->particles());
}

void PlatformerApp::on_imgui() noexcept {
    if (!services_ || !frontend_) { return; }
    DemoFrontendContext ctx{
        *services_,
        single_scene_registry_,
        0,
        scene_manifest_,
        lighting_,
        hero_controller_,
        particle_fx_,
        fps_counter_,
        camera_,
        viewport_w_,
        viewport_h_,
    };
    frontend_->draw(ctx);
}

void PlatformerApp::on_resize(int width, int height) noexcept {
    viewport_w_ = width  > 0 ? width  : 1;
    viewport_h_ = height > 0 ? height : 1;
}

void PlatformerApp::on_shutdown() noexcept {
    if (frontend_) { frontend_->shutdown(); }
    if (services_) {
        particle_fx_.shutdown(*services_);
        shuriken_projectiles_.clear();
        hero_controller_.teardown(*services_);
        loader_.unload(scene_manifest_, *services_);
    }
    services_ = nullptr;
}
