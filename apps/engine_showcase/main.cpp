// ============================================================
// engine_showcase — Interactive Engine Showcase Application (E6)
//
// Demonstrates the full engine feature surface through public
// APIs only.  Scene content is loaded from a JSON manifest;
// the startup scene is read from game.cfg (overrideable with
// --scene <path>).
//
// Controls:
//   Mouse drag (left)  — orbit camera
//   Mouse drag (right) — pan target
//   Mouse scroll       — zoom
//   WASD               — move camera target
//   Space              — throw shuriken when hero is controlled; play/pause otherwise
//   Left / Right arrow — move hero along path (play/pause animation automatically)
//                        (seeks animation ±1 s when no player-controlled entity)
//   Up arrow           — jump when hero is controlled; speed +0.25 otherwise
//   Down arrow         — speed -0.25 when no player-controlled entity
//   L                  — toggle loop mode
//   N / P              — next / previous clip
//   F                  — fire particle burst
//   Q / E              — decrease / increase density tier
//   F1                 — toggle diagnostic overlay
//   F2                 — toggle lighting panel
//   F3                 — toggle animation panel
//   F4                 — toggle particle panel
//   F5                 — toggle render mode panel
//   F6                 — toggle path debug overlay
//   F7                 — toggle scene selector panel
//   F8                 — toggle debug panel (bounding boxes)
//   R                  — reset camera
//   Escape             — exit
// ============================================================

#include <mgl3d/mgl3d.hpp>

#include "crate_obstacle_system.hpp"
#include "debug_drawer.hpp"
#include "fps_counter.hpp"
#include "hero_controller.hpp"
#include "lighting_controller.hpp"
#include "orbit_camera.hpp"
#include "particle_fx_controller.hpp"
#include "render_submission_builder.hpp"
#include "scene_loader.hpp"
#include "showcase_gui_controller.hpp"
#include "shuriken_projectile_system.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace mgl3d;

// ============================================================
// ShowcaseApplication
// ============================================================

class ShowcaseApplication final : public Application {
public:
    ShowcaseApplication(std::string config_path, std::string cli_scene)
        : config_path_(std::move(config_path))
        , cli_scene_(std::move(cli_scene)) {}

    // -- Application interface ----------------------------------

    Status on_initialize(EngineServices& services) override;
    void   on_fixed_update(const FixedUpdateContext& ctx) override;
    void   on_frame(const FrameContext& ctx) override;
    void   on_imgui() noexcept override;
    void   on_resize(int width, int height) noexcept override;
    void   on_shutdown() noexcept override;

private:
    // -- Helpers ------------------------------------------------
    // Tear down the current scene and load the manifest at `path`.
    Status load_scene(EngineServices& services, const std::string& path);

    void setup_shaders(EngineServices& services);
    // Infinite corridor: measure the tile period and (re)position the two
    // tiling segments so they always straddle the hero, recycling out-of-sight.
    void setup_infinite_corridor(EngineServices& services);
    void update_infinite_corridor();

    // -- State --------------------------------------------------
    EngineServices* services_{nullptr};

    std::string config_path_;  // path to game.cfg (scene registry)
    std::string cli_scene_;    // --scene override (empty when unused)
    std::string scene_path_;   // path to currently loaded manifest

    // Scene registry (selectable scenes) and switching
    SceneRegistry scene_registry_;
    int         current_scene_idx_{-1};

    // Window
    int viewport_w_{1280};
    int viewport_h_{720};

    // Camera
    OrbitCamera camera_;
    Vec2  prev_mouse_{};
    bool  left_dragging_{false};
    bool  right_dragging_{false};

    // Scene — loaded from manifest
    SceneLoader   loader_;
    SceneManifest scene_manifest_;

    // Infinite corridor: indices of the (up to two) X-tiling segment entities,
    // the tile period (segment X extent), and the model's centre X at zero
    // offset. The two segments are recycled around the hero as it moves.
    std::vector<int> tile_segment_indices_;
    float tile_length_{0.0f};
    float tile_center_x_{0.0f};
    float tile_off0_{0.0f};
    float tile_off1_{0.0f};
    bool  tile_placed_{false};   // false => force a rebuild of tiled lights

    CrateObstacleSystem crate_obstacles_;
    HeroController hero_controller_;

    ParticleFxController particle_fx_;
    ShurikenProjectileSystem shuriken_projectiles_;

    // Render submissions
    std::vector<RenderSubmission> submissions_;

    LightingController lighting_;

    FpsCounter fps_counter_;
    ShowcaseGuiController gui_;
};

// ============================================================
// on_initialize
// ============================================================

Status ShowcaseApplication::on_initialize(EngineServices& services) {
    services_ = &services;
    viewport_w_ = 1280;
    viewport_h_ = 720;

    // -- Showcase GUI ----------------------------------------
    (void)gui_.initialize(services);

    // -- Built-in shaders ------------------------------------
    setup_shaders(services);

    // -- Lighting and post-processing defaults ----------------
    lighting_.initialize(services);

    // -- Particle effects ------------------------------------
    particle_fx_.initialize(services);
    shuriken_projectiles_.initialize(services);

    // -- Scene registry --------------------------------------
    scene_registry_ = load_scene_registry(config_path_);

    // Startup scene: a --scene CLI override wins; otherwise the registry's
    // startup scene. The override is added to the registry so the UI can
    // still switch back to it.
    const std::string startup = cli_scene_.empty() ? scene_registry_.startup_path
                                                    : cli_scene_;
    if (startup.empty()) {
        return Status::failure(StatusCode::application_initialization_failed,
            "no scene to load — check apps/engine_showcase/game.cfg or pass --scene");
    }
    if (!cli_scene_.empty()) {
        bool present = false;
        for (const auto& e : scene_registry_.scenes) {
            if (e.path == startup) { present = true; break; }
        }
        if (!present) { scene_registry_.scenes.push_back({"CLI Scene", startup}); }
    }

    const Status loaded = load_scene(services, startup);
    if (!loaded) { return loaded; }

    return Status::success();
}

// ============================================================
// load_scene — tear down the current scene (if any) and load a new
// manifest, then re-derive per-scene state (entity, camera, effects).
// ============================================================

Status ShowcaseApplication::load_scene(EngineServices& services,
                                       const std::string& path) {
    // -- Tear down the previous scene ------------------------
    // The socket references the old animator, so it must go first.
    hero_controller_.teardown(services);
    shuriken_projectiles_.clear();
    if (scene_manifest_.valid) {
        loader_.unload(scene_manifest_, services);
    }

    // -- Load the new manifest -------------------------------
    scene_path_     = path;
    scene_manifest_ = loader_.load(path, services);
    if (!scene_manifest_.valid) {
        return Status::failure(StatusCode::runtime_failure,
                               "failed to load scene: " + path);
    }

    // -- Lighting --------------------------------------------
    lighting_.adopt_scene_lights(scene_manifest_, services);

    // -- Camera ----------------------------------------------
    if (scene_manifest_.camera.present) {
        camera_.azimuth   = scene_manifest_.camera.azimuth;
        camera_.elevation = scene_manifest_.camera.elevation;
        camera_.distance  = scene_manifest_.camera.distance;
        camera_.target    = scene_manifest_.camera.target;
        // An explicit eye position overrides azimuth/elevation/distance.
        if (scene_manifest_.camera.has_position) {
            camera_.set_from_eye(scene_manifest_.camera.position);
        }
    }

    // -- Identify primary entity and setup socket ------------
    hero_controller_.setup(scene_manifest_, services);

    // -- Snap path-follower entities to path start -----------
    // Entity roots are created at the scene origin; position them at path
    // distance 0 so they appear at the correct spot on the first frame.
    for (auto& inst : scene_manifest_.entities) {
        if (!services.paths().follower_valid(inst.follower))   { continue; }
        if (!services.paths().path_valid(inst.follower_path))  { continue; }
        if (!services.scene().entity_valid(inst.entity_root))  { continue; }
        const PathSample s0 = services.paths().sample_by_distance(inst.follower_path, 0.0f);
        LocalTransform lt   = services.scene().local_transform(inst.entity_root);
        lt.translation      = s0.position;
        lt.translation.y    = std::max(lt.translation.y, 0.0f);
        services.scene().set_local_transform(inst.entity_root, lt);
    }

    // -- Point camera at the hero's starting position --------
    // Sample the first valid path at distance 0. If there is no path (e.g. the
    // hero showcase), the camera keeps the manifest target (the hero at origin).
    for (const auto& [pname, ph] : scene_manifest_.paths) {
        if (!services.paths().path_valid(ph)) { continue; }
        PathSample s0    = services.paths().sample_by_distance(ph, 0.0f);
        camera_.target   = s0.position;
        camera_.target.y = std::max(camera_.target.y, 0.0f);
        std::fprintf(stdout,
            "[ShowcaseApp] Camera targeting '%s' start (%.2f, %.2f, %.2f)\n",
            pname.c_str(), camera_.target.x, camera_.target.y, camera_.target.z);
        break;
    }

    // Reset hero-follow tracking so the first frame records the hero's start
    // position without shifting the camera by a stale delta.
    hero_controller_.reset_motion(crate_obstacles_);

    // -- Data-driven fire/smoke sources (e.g. at spot lights) --
    particle_fx_.place_sources(scene_manifest_.particle_sources, lighting_.spot_lights(), services);

    // -- Procedural obstacle crates (prepare mesh + hero height first) --------
    crate_obstacles_.setup(scene_manifest_, hero_controller_.controlled_entity_index(), services);

    // -- Infinite corridor: place segments, tile lights, and per-tile crates --
    setup_infinite_corridor(services);

    // -- Track which registry entry is active ----------------
    current_scene_idx_ = -1;
    for (std::size_t i = 0; i < scene_registry_.scenes.size(); ++i) {
        if (scene_registry_.scenes[i].path == path) {
            current_scene_idx_ = static_cast<int>(i);
            break;
        }
    }
    return Status::success();
}

void ShowcaseApplication::setup_shaders(EngineServices& services) {
    (void)services.render().register_built_in_shaders();
    (void)services.render().compile_programs();
}

void ShowcaseApplication::setup_infinite_corridor(EngineServices& services) {
    tile_segment_indices_.clear();
    tile_length_   = 0.0f;
    tile_center_x_ = 0.0f;
    tile_placed_   = false;   // force the first update to build tiled lights

    for (std::size_t i = 0; i < scene_manifest_.entities.size(); ++i) {
        if (scene_manifest_.entities[i].tile_x) {
            tile_segment_indices_.push_back(static_cast<int>(i));
        }
    }
    if (tile_segment_indices_.size() < 2) { tile_segment_indices_.clear(); return; }

    // Measure the tile period from the first segment's world-space X extent
    // (with its entity_root still at the origin). For a "repeatable" mesh this
    // equals the seamless repeat length.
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
    // The step between segments is the bounds width minus a configurable overlap
    // ("negative offset"), so pillar columns at the seam meet with no gap. The
    // overlap is clamped so the step stays positive.
    const float bounds_w = xmax - xmin;
    const float overlap  = clamp(scene_manifest_.segment_overlap, 0.0f, bounds_w * 0.9f);
    tile_length_   = bounds_w - overlap;
    tile_center_x_ = 0.5f * (xmin + xmax);
    crate_obstacles_.set_tile_metrics(tile_center_x_, tile_length_);

    std::fprintf(stdout,
        "[ShowcaseApp] Infinite corridor: %zu segments, bounds %.2f, overlap %.2f, step %.2f\n",
        tile_segment_indices_.size(), bounds_w, overlap, tile_length_);

    update_infinite_corridor();
}

void ShowcaseApplication::update_infinite_corridor() {
    if (tile_segment_indices_.size() < 2 || tile_length_ <= 0.0f) { return; }
    const int controlled_entity_idx = hero_controller_.controlled_entity_index();
    if (controlled_entity_idx < 0 || !services_) { return; }
    auto& scene = services_->scene();

    const auto& hero =
        scene_manifest_.entities[static_cast<std::size_t>(controlled_entity_idx)];
    if (!scene.entity_valid(hero.entity_root)) { return; }
    const float hero_x = scene.local_transform(hero.entity_root).translation.x;

    // Nearest segment centre to the hero, plus the neighbour on the side the
    // hero leans toward — so the two segments always straddle the hero. As the
    // hero crosses a segment centre, the far segment jumps two tiles ahead while
    // it is behind the camera (out of sight), giving a seamless endless corridor.
    const float L  = tile_length_;
    const int   n  = static_cast<int>(std::lround((hero_x - tile_center_x_) / L));
    const float off0 = static_cast<float>(n) * L;
    const int   s  = (hero_x - (tile_center_x_ + off0)) >= 0.0f ? 1 : -1;
    const float off1 = static_cast<float>(n + s) * L;

    // Position the two geometry segments.
    auto place = [&](int ent_idx, float ox) {
        const auto& e = scene_manifest_.entities[static_cast<std::size_t>(ent_idx)];
        if (!scene.entity_valid(e.entity_root)) { return; }
        LocalTransform lt = scene.local_transform(e.entity_root);
        lt.translation.x  = ox;
        scene.set_local_transform(e.entity_root, lt);
    };
    place(tile_segment_indices_[0], off0);
    place(tile_segment_indices_[1], off1);

    // Only rebuild the tiled lights + particle sources when the segments were
    // recycled (offsets changed) — this happens once per tile the hero crosses,
    // not every frame, so the expensive emitter rebuild is amortized.
    if (tile_placed_ && off0 == tile_off0_ && off1 == tile_off1_) { return; }
    tile_off0_ = off0;
    tile_off1_ = off1;
    tile_placed_ = true;

    // Two X-offset copies of each authored light — one per active segment — so
    // torches and their lighting line the endless corridor with the geometry.
    lighting_.set_tiled_spot_lights(off0, off1, *services_);

    // Fire/smoke follow the (now tiled) spot positions.
    particle_fx_.place_sources(scene_manifest_.particle_sources, lighting_.spot_lights(), *services_);

    // Recycle obstacle crates with the segments: regenerate each active tile's
    // crate set at its current offset (seeded by tile index, so a recycled tile
    // reproduces its layout). The far segment's crates recycle out of sight and
    // new ones appear ahead as the hero advances.
    crate_obstacles_.regenerate_tiles(n, off0, n + s, off1);
}

// ============================================================
// on_fixed_update
// ============================================================

void ShowcaseApplication::on_fixed_update(const FixedUpdateContext& ctx) {
    if (!services_) { return; }

    // -- Deferred scene switch (requested from the UI) -------
    // Done here so we never unload GL resources while the GUI is mid-frame
    // building draw data against the current scene.
    if (auto requested_scene = gui_.consume_scene_switch_request()) {
        const Status s = load_scene(*services_, *requested_scene);
        if (!s) {
            std::fprintf(stderr, "[ShowcaseApp] Scene switch failed: %s\n",
                         s.message().c_str());
        }
    }

    auto& input = services_->input();

    // -- Rebuild fire/smoke emitters when UI parameters changed --
    particle_fx_.rebuild_pending(*services_);
    const InputSnapshot& snap = input.current_snapshot();

    // -- Exit ------------------------------------------------
    if (snap.key_pressed(KeyCode::Escape)) {
        services_->request_exit();
    }

    // -- Camera reset (back to hero current position) --------
    if (snap.key_pressed(KeyCode::R)) {
        camera_.reset();
        // Prefer entity_root live position; fall back to path start.
        bool found = false;
        for (const auto& inst : scene_manifest_.entities) {
            if (!services_->paths().follower_valid(inst.follower)) { continue; }
            if (services_->scene().entity_valid(inst.entity_root)) {
                camera_.target = services_->scene()
                    .local_transform(inst.entity_root).translation;
                found = true;
            }
            break;
        }
        if (!found) {
            for (const auto& [pname, ph] : scene_manifest_.paths) {
                (void)pname;
                if (!services_->paths().path_valid(ph)) { continue; }
                PathSample s0    = services_->paths().sample_by_distance(ph, 0.0f);
                camera_.target   = s0.position;
                camera_.target.y = std::max(camera_.target.y, 0.0f);
                break;
            }
        }
    }

    // -- Camera look (mouse left drag) -----------------------
    const Vec2 mouse_pos = snap.mouse_position();
    const Vec2 mouse_delta = snap.mouse_delta();

    if (snap.mouse_button_pressed(MouseButton::Left)) {
        left_dragging_ = true;
        prev_mouse_    = mouse_pos;
    }
    if (snap.mouse_button_released(MouseButton::Left)) {
        left_dragging_ = false;
    }
    if (left_dragging_) {
        if (!gui_.wants_mouse_capture()) {
            // Free-look: rotate about the camera's own position rather than
            // orbiting the target. Pin the eye, then move the target so the
            // view direction changes while the eye stays put in space.
            const Vec3 eye_before = camera_.eye();
            camera_.azimuth   -= mouse_delta.x * 0.008f;
            camera_.elevation += mouse_delta.y * 0.008f;
            camera_.elevation  = clamp(camera_.elevation, -k_half_pi + 0.05f, k_half_pi - 0.05f);
            camera_.target = eye_before - (camera_.eye() - camera_.target);
        }
    }

    // -- Camera pan (mouse right drag) -----------------------
    if (snap.mouse_button_pressed(MouseButton::Right)) {
        right_dragging_ = true;
    }
    if (snap.mouse_button_released(MouseButton::Right)) {
        right_dragging_ = false;
    }
    if (right_dragging_) {
        if (!gui_.wants_mouse_capture()) {
            const float pan_scale = camera_.distance * 0.001f;
            camera_.target.x -= mouse_delta.x * pan_scale;
            camera_.target.y += mouse_delta.y * pan_scale;
        }
    }

    // -- Camera zoom (scroll) --------------------------------
    const float scroll = snap.scroll_y();
    if (scroll != 0.0f) {
        if (!gui_.wants_mouse_capture()) {
            camera_.distance *= (1.0f - scroll * 0.1f);
            camera_.distance = clamp(camera_.distance, 0.1f, 500.0f);
        }
    }

    // -- WASD target movement --------------------------------
    {
        const float spd = camera_.distance * 0.01f;
        const float az  = camera_.azimuth;
        // W/S move along the full 3D view direction (includes vertical pitch);
        // A/D strafe horizontally.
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
        projectile_request.position = throw_request.position;
        projectile_request.direction = throw_request.direction;
        projectile_request.from_left_hand = throw_request.from_left_hand;
        shuriken_projectiles_.spawn(projectile_request);
    }
    shuriken_projectiles_.update(static_cast<float>(ctx.delta_seconds), crate_obstacles_);

    // -- Particle controls (keyboard) ------------------------
    if (snap.key_pressed(KeyCode::F)) {
        particle_fx_.burst_sparks(32, *services_);
    }
    if (snap.key_pressed(KeyCode::Q)) { particle_fx_.cycle_density(-1, *services_); }
    if (snap.key_pressed(KeyCode::E)) { particle_fx_.cycle_density(+1, *services_); }

    // -- UI panel toggles ------------------------------------
    gui_.handle_shortcuts(snap);

    // -- Path follower updates --------------------------------
    {
        auto& paths = services_->paths();
        auto& scene = services_->scene();
        for (auto& inst : scene_manifest_.entities) {
            if (inst.player_controlled) { continue; }  // driven by input, not here
            if (!paths.follower_valid(inst.follower)) { continue; }
            const FollowerResult fr = paths.update_follower(inst.follower, static_cast<float>(ctx.delta_seconds));
            if (scene.entity_valid(inst.entity_root)) {
                LocalTransform lt = scene.local_transform(inst.entity_root);
                lt.translation   = fr.sample.position;
                // Floor constraint: Blender ground plane is Z=0 → engine Y=0.
                // Clamp so the entity never sinks below the floor regardless of
                // minor path-authoring variance.
                lt.translation.y = std::max(lt.translation.y, 0.0f);
                scene.set_local_transform(inst.entity_root, lt);
            }
        }
    }

    // -- Update socket-attached emitter transform ------------
    hero_controller_.update_socket_particle(particle_fx_, *services_);

    // -- Cull off-screen torch particle sources --------------
    particle_fx_.cull_distant_sources(camera_.target, *services_);
}

// ============================================================
// on_frame
// ============================================================

void ShowcaseApplication::on_frame(const FrameContext& ctx) {
    if (!services_) { return; }
    auto& renderer = services_->render();

    // Feed wall-clock time to the renderer for animated shader effects
    // (torch-fire flicker on spot lights).
    renderer.set_time(static_cast<float>(ctx.elapsed_seconds));

    // -- Framerate (real present rate from the engine wall clock) ----
    // elapsed_seconds is monotonic time since start; the per-frame delta is the
    // true frame time. Average over ~0.5 s so the number does not flicker.
    fps_counter_.update(ctx.elapsed_seconds);

    // -- Submit model primitives -----------------------------
    submissions_.clear();
    hero_controller_.update_post_animation_throw_collision(
        scene_manifest_, *services_, crate_obstacles_);

    const float aspect = viewport_h_ > 0
        ? static_cast<float>(viewport_w_) / static_cast<float>(viewport_h_)
        : 16.0f / 9.0f;
    const float fov = renderer.active_camera_fov();

    // -- Submit scene manifest entity primitives -------------
    RenderSubmissionBuilder::append_scene_entities(scene_manifest_, *services_, submissions_);

    // -- Submit procedural obstacle crates -------------------
    crate_obstacles_.submit(submissions_);
    shuriken_projectiles_.submit(submissions_);

    // -- Bridge particle render data -------------------------
    particle_fx_.bridge_to_renderer(*services_);

    // -- Debug overlays --------------------------------------
    services_->render().clear_debug_submissions();
    if (gui_.path_debug_visible()) {
        DebugDrawer::draw_paths(scene_manifest_, *services_);
    }
    if (gui_.bounds_visible()) {
        DebugDrawer::draw_actor_bounds(
            scene_manifest_, hero_controller_.controlled_entity_index(),
            crate_obstacles_.hero_height(), crate_obstacles_, *services_);
    }
    if (gui_.obstacle_vectors_visible()) {
        DebugDrawer::draw_obstacle_test_vectors(
            scene_manifest_, hero_controller_.controlled_entity_index(),
            hero_controller_.locomotion_telemetry(),
            crate_obstacles_.hero_height(), crate_obstacles_, *services_);
    }

    // -- Build render view -----------------------------------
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
    view.include_debug     = gui_.diagnostics_visible()
        || gui_.path_debug_visible()
        || gui_.bounds_visible()
        || gui_.obstacle_vectors_visible();
    view.post_profile      = 0;

    renderer.set_render_mode(gui_.render_mode());
    (void)renderer.build_view(view, submissions_);

    // -- UiSystem diagnostic data ----------------------------
    auto& ui = services_->ui();
    ui.populate_particle_health(services_->particles());
}

// ============================================================
// on_imgui
// ============================================================

void ShowcaseApplication::on_imgui() noexcept {
    if (!services_) { return; }

    ShowcaseGuiController::DrawContext gui_ctx{
        *services_,
        scene_registry_,
        current_scene_idx_,
        scene_manifest_,
        lighting_,
        hero_controller_,
        particle_fx_,
        fps_counter_,
        camera_,
        viewport_w_,
        viewport_h_,
    };
    gui_.render(gui_ctx);
}

// ============================================================
// on_resize
// ============================================================

void ShowcaseApplication::on_resize(int width, int height) noexcept {
    viewport_w_ = width  > 0 ? width  : 1;
    viewport_h_ = height > 0 ? height : 1;
}

// ============================================================
// on_shutdown
// ============================================================

void ShowcaseApplication::on_shutdown() noexcept {
    gui_.shutdown();

    if (services_) {
        particle_fx_.shutdown(*services_);
        shuriken_projectiles_.clear();

        // Socket must be destroyed before loader_.unload() destroys the animator
        hero_controller_.teardown(*services_);

        loader_.unload(scene_manifest_, *services_);
    }

    services_ = nullptr;
}

// ============================================================
// main
// ============================================================

namespace {

struct Args {
    std::string scene_path;   // overrides game.cfg startup_scene
    bool hidden{false};
    bool no_vsync{false};
    std::uint64_t max_frames{0};
    bool help{false};
    bool error{false};
};

Args parse_args(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg{argv[i]};
        if (arg == "--hidden")    { a.hidden = true; }
        else if (arg == "--no-vsync") { a.no_vsync = true; }
        else if (arg == "--scene") {
            if (i + 1 < argc) { a.scene_path = argv[++i]; }
            else { a.error = true; }
        } else if (arg == "--frames") {
            if (i + 1 < argc) { a.max_frames = static_cast<std::uint64_t>(std::stoll(argv[++i])); }
            else { a.error = true; }
        } else if (arg == "--help") {
            a.help = true;
        } else {
            std::fprintf(stderr, "Unknown argument: %s\n", argv[i]);
            a.error = true;
        }
    }
    return a;
}

}  // namespace

int main(int argc, char** argv) {
    const Args args = parse_args(argc, argv);

    if (args.help) {
        std::puts("engine_showcase [--scene <path.json>] [--hidden] [--no-vsync] [--frames N]");
        return 0;
    }
    if (args.error) { return 2; }

    // The app reads its scene registry from game.cfg; --scene overrides the
    // startup scene. Both are resolved inside on_initialize.
    const std::string config_path = "apps/engine_showcase/game.cfg";

    EngineConfig config;
    config.application_name = "MGL3D Engine Showcase";
    config.display_width    = 1280;
    config.display_height   = 720;
    config.window_visible   = !args.hidden;
    config.vertical_sync    = !args.no_vsync;
    config.maximum_frames   = args.max_frames;
    config.clear_color      = {0.22f, 0.22f, 0.22f, 1.0f};  // Blender-style light grey

#if defined(__EMSCRIPTEN__)
    static ShowcaseApplication application{config_path, args.scene_path};
    static Engine engine;
#else
    ShowcaseApplication application{config_path, args.scene_path};
    Engine engine;
#endif

    const Status status = engine.initialize(application, config);
    if (!status) {
        std::fprintf(stderr, "Engine initialization failed: %s\n", status.message().c_str());
        return 1;
    }
    return engine.run();
}
