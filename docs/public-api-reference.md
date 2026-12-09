# Engine Public API — Host Application Surface

Derived from the [Engine Specification](minimal-opengl-3d-engine-specification.md).
Architecture realization, milestone sequencing, and verification are covered in
the [Architecture and Implementation Plan](minimal-opengl-3d-engine-architecture-and-implementation-plan.md).
Covers every API surface the engine exposes to the host (client) application,
grouped by subsystem. Internal implementation details and offline tool
interfaces are out of scope.

---

## 1. Application Boundary & Lifecycle

The host implements a single interface with four callbacks:

- `on_initialize(EngineServices&) → Status` — receive engine services, load assets, configure scene
- `on_fixed_update(FixedUpdateContext&)` — deterministic simulation tick (default 1/60 s)
- `on_frame(FrameContext&)` — interpolated render-scene construction
- `on_shutdown()` — release application state before devices are destroyed

Engine provides `EngineConfig` with: app identity, display size, fixed-step
duration, catch-up limit, audio enable, debug-service enable.

All fallible operations return `Result<T>` / `Status` with stable diagnostic codes.

---

## 2. Math & Value Types

All coordinate math is **right-handed, +Y up, radians, meters, seconds**.

| Type | Purpose |
|---|---|
| `Vec2`, `Vec3`, `Vec4` | Spatial and general vectors |
| `Mat3`, `Mat4` | Transform and projection matrices |
| `Quat` | Rotation; shortest-path slerp, normalization, composition |
| `Color` | RGBA float color |
| `Rect` | 2D screen rectangle |
| `Ray` | Origin + direction |
| `Plane` | Normal + distance |
| `Aabb` | Axis-aligned bounding box |
| `Sphere` | Center + radius |
| `Frustum` | Six-plane view frustum |

Operations available: compose, invert, decompose, project/unproject,
interpolate, overlap, containment, union, closest-point, distance,
finite-value validation.

---

## 3. Resource Handles

All engine resources are represented by **typed generation-checked handles**.
Stale handles are detected and rejected.

| Handle | Resource |
|---|---|
| `ModelHandle` | Loaded GLB model |
| `MeshHandle` | GPU mesh (static or skinned) |
| `MaterialHandle` | Base material + shader package |
| `MaterialInstanceHandle` | Per-instance parameter overrides |
| `TextureHandle` | 2D texture / cubemap / atlas |
| `SamplerHandle` | Sampler state |
| `ShaderPackageHandle` | GLSL vertex+fragment package with variants |
| `SkeletonHandle` | Joint hierarchy |
| `AnimationClipHandle` | Skeletal animation clip |
| `TransformAnimationClipHandle` | Node-transform animation clip |
| `AudioClipHandle` | Short WAV/OGG clip |
| `ParticleEmitterResourceHandle` | Emitter preset data |
| `CurveHandle` | Reusable interpolated curve |
| `EntityHandle` | Scene entity (index + generation) |
| `SceneInstanceHandle` | Instantiated model in a scene |
| `UpdateGroupHandle` | Named update group |
| `LoadSessionHandle` | Grouped asset load session |

---

## 4. Renderer

### Shader Packages

The application registers portable GLSL shader packages. The engine owns
compilation, variant generation, program linking, and resource lifetime.

`ShaderPackageDecl` fields: `name`, `vertex_source`, `fragment_source`,
`vertex_contract`, `pipeline` (alpha mode, blend, cull, depth test/write),
`variant_dimensions`, `texture_slots`, `parameters`.

- `renderer.register_shader_package(decl) → ShaderPackageHandle`

### Materials

- `renderer.create_material(ShaderPackageHandle) → MaterialHandle`
- `renderer.set_material_texture(MaterialHandle, name, TextureHandle)`
- `renderer.set_material_parameter(MaterialHandle, name, value)`
- `renderer.create_material_instance(MaterialHandle) → MaterialInstanceHandle`
- `renderer.set_instance_texture(MaterialInstanceHandle, name, TextureHandle)`
- `renderer.set_instance_parameter(MaterialInstanceHandle, name, value)`

Typed parameter values: `float`, `int`, `bool`, `Vec2`, `Vec3`, `Vec4`,
`Color`, `Mat4`, `TextureHandle`, `SamplerHandle`, UV transform.

Per-draw overrides without cloning: tint, opacity, emissive strength,
UV offset/scale, one custom `Vec4`.

### Meshes

`MeshDesc` fields: topology, interleaved vertex data, index data (U16/U32),
vertex semantic declarations (Position, Normal, Tangent, TexCoord0, Color0,
Joints0, Weights0).

- `renderer.create_mesh(MeshDesc, MeshHandle&, MeshInfo&) → Status`

### Textures

`TextureDesc` fields: width, height, format (RGBA8 sRGB/linear, RG8, R8,
depth, compressed), mip count, pixel data.

- `renderer.create_texture(TextureDesc, TextureHandle&) → Status`
- `renderer.update_texture(TextureHandle, std::span<const uint8_t> pixels) → Status`
- `renderer.native_texture_handle(TextureHandle) → uint64_t`

`update_texture` replaces all of a texture's pixels, for images that change
every frame (a video feed). The data must be width × height pixels of the
texture's format (RGBA8, RGBA8 sRGB, R8 or RG8), rows top first and tightly
packed; anything else returns `invalid_argument`. A texture created with no
pixels gets its GPU copy on the first update. Mipmaps are regenerated when
the texture was created with them; memory accounting doesn't change.
Headless, it only validates.

`native_texture_handle` gives the backend's name for the texture (an OpenGL
texture name) to UI integration code, for example
`ImGui::Image(static_cast<ImTextureID>(handle), size)`. It is 0 for an
invalid handle, in headless mode and before the texture has pixels on the
GPU. Like `native_window_handle`, it is an exception to keeping backend types
out of the API ([ADR-0002](decisions/0002-native-texture-handle.md)).

Sampler options: nearest/linear/trilinear filtering, repeat/clamp/mirror
wrapping, anisotropy.

### Render Submission

Called from `on_frame`:

`RenderSubmission` fields: `mesh`, `material`, `transform` (Mat4),
`world_bounds` (Aabb), `layer_mask`, `visible`, `joint_palette`
(non-empty → skinned draw).

- `renderer.build_view(RenderViewDesc, submissions) → culled order`

`RenderViewDesc` fields: `view` (Mat4), `projection` (Mat4), `viewport`,
`clear` (flags + color), `layer_mask`, `target` (optional offscreen),
`post` (PostProcessingProfile), UI/debug inclusion flags, stable view ID.

Up to two additional offscreen views per frame (Portable Baseline). View
dependency order is validated; cycles and read/write aliases are rejected.

### Post-Processing Profile

Per-view options: `tonemap`, `exposure`, `fog` (enabled, color, density),
`bloom` (enabled, threshold, intensity), `vignette` (enabled, strength),
`fxaa`, `color_matrix`.

### Shadows

The renderer casts shadows for visible meshes using a selectable technique,
configured on the renderer (disabled by default):

- `renderer.set_shadow_volume_settings(ShadowVolumeSettings)`
- `renderer.shadow_volume_settings() → ShadowVolumeSettings`

`ShadowVolumeSettings` fields: `enabled`, `method` (`ShadowMethod`), `opacity`,
`extrusion_distance`, `max_volume_vertices`, `max_shadowed_spot_lights` (also
caps the number of shadow-map lights).

`ShadowMethod` values:

| Method | Approach |
|---|---|
| `StencilVolumes` | Silhouette extrusion darkened via the stencil buffer; casts on any surface, most expensive |
| `PlanarProjected` | Caster hulls flattened onto the ground plane; cheapest, but shadows land on the floor only |
| `ShadowMap` | One depth map per shadow-casting light (a depth texture-array atlas) sampled with 3×3 PCF; casts on all surfaces |

### Debug Draw

Submitted per-frame, allocation-free:

- `renderer.debug_draw_line(Vec3, Vec3, Color)`
- `renderer.debug_draw_aabb(Aabb, Color)`
- `renderer.debug_draw_sphere(Vec3 center, float radius, Color)`

### Frame Capture

- `services.capture_frame(std::vector<uint8_t>& rgba, int& width, int& height) → Status`

Copies the frame just drawn as RGBA8 rows, top row first, at framebuffer
resolution (screenshots, golden-image tests). Valid only inside
`Application::on_imgui`, after the scene is drawn and before present;
elsewhere it returns `invalid_state`. Render ImGui first to include it.
`renderer.read_back_buffer(width, height, rgba)` is the underlying read.

---

## 5. Asset System

### File Loading

- `services.files().load(uri, callback) → RequestHandle` — async, cancellable

Completion states: `Success`, `Cancelled`, `NotFound`, `IOFailure`,
`DecodeFailure`, `HashMismatch`.

### Model Loading

- `services.assets().load_model(uri, ModelHandle&) → Status`
- `services.assets().state(ModelHandle) → AssetState`

Asset states: `Unloaded → Queued → Reading → Decoding → UploadPending → Ready | Failed`

On Ready, enumerate subresources by stable ID or source name:
scenes, nodes, mesh primitives, materials, skins, skeletal clips,
transform clips, cameras, punctual lights.

Lookup by name returns exactly one match, `NotFound`, or `Ambiguous`.

### Load Sessions

- `services.assets().create_session() → LoadSessionHandle`
- `session.add_required(id, handle)` / `session.add_optional(id, handle)`
- `session.start()` / `session.cancel()` / `session.reset()`
- `session.progress() → LoadSessionProgress` — state, item counts, byte counts, stage

Session states: `Queued → Loading → Ready | Failed | Cancelling → Cancelled`

### Persistent User Storage

- `services.user_storage().write(key, bytes, callback)`
- `services.user_storage().read(key, callback)`
- `services.user_storage().exists(key, callback)`
- `services.user_storage().remove(key, callback)`

The application owns serialization schemas and version migration.

### Built-In Fallback Resources

Always available:

| Method | Resource |
|---|---|
| `assets.fallback_mesh()` | Unit cube with valid normals, tangents, UVs |
| `assets.fallback_texture()` | 2×2 magenta/black checker (sRGB) |
| `assets.fallback_material_instance()` | Unlit error material |
| `assets.fallback_audio_clip()` | Silent one-frame clip |
| `assets.fallback_animation_clip()` | Zero-pose clip |

---

## 6. Scene Graph

All functionality lives on a single **`SceneSystem`** accessed via `services.scene()`.

### Entities

- `scene.create_entity() → EntityHandle`
- `scene.destroy_entity(EntityHandle, DestroyPolicy)` — `DestroyChildren`, `ReparentToParent`, or `ReparentToRoot`
- `scene.entity_valid(EntityHandle) → bool`
- `scene.entity_count() → uint32_t`

### Hierarchy

- `scene.set_parent(child, parent, ReparentPolicy)` — `KeepWorldTransform` or `KeepLocalTransform`
- `scene.detach_from_parent(child, ReparentPolicy)`
- `scene.parent(child) → EntityHandle`
- `scene.child_count(parent) → uint32_t` / `child_at(parent, i) → EntityHandle`

### Transform

`LocalTransform` fields: `translation` (Vec3), `rotation` (Quat), `scale` (Vec3).

- `scene.set_local_transform(EntityHandle, LocalTransform)`
- `scene.local_transform(EntityHandle) → LocalTransform`
- `scene.world_transform(EntityHandle) → Mat4`
- `scene.prev_world_transform(EntityHandle) → Mat4` — for render interpolation

### Visibility & Activation

- `scene.set_visible(EntityHandle, bool)` — gates render submission only
- `scene.visible_in_hierarchy(EntityHandle) → bool`
- `scene.set_entity_group(EntityHandle, EntityGroup)` — `Running`, `Paused`, `SingleStep`, or `None`
- `scene.active_in_hierarchy(EntityHandle) → bool`

### Bounds

- `scene.set_local_bounds(EntityHandle, Aabb)`
- `scene.world_bounds(EntityHandle) → Aabb`

### Model Instantiation

`ModelInstanceOptions` fields: `world_transform` (Mat4), `group` (EntityGroup), `visible` (bool).

- `scene.instantiate_model(ModelHandle, AssetSystem&, ModelInstanceOptions, ModelInstanceResult&) → bool`
- `scene.destroy_instance(SceneInstanceHandle)` / `instance_valid(SceneInstanceHandle) → bool`

`ModelInstanceResult` fields: `instance` (SceneInstanceHandle), `root_entity` (EntityHandle),
`node_entities` (index-matched to model nodes).

Instantiation is **atomic**: any failure destroys provisional entities and
leaves the scene unchanged.

---

## 7. Animation

### Playback Metadata

Application supplies immutable metadata bound to a resolved clip handle.
`AnimationMetadataDesc` fields: `app_clip_id`, `clip`, `loop` policy,
`default_rate`, `markers`, `sync_group`, `sync_marker`, `root_node_id`,
`root_motion` policy, `authored_speed`.

- `anim_system.create_metadata(desc, AnimationMetadataHandle&) → Status`

### Animator Controls

- `anim.play(AnimationMetadataHandle)`
- `anim.stop()` / `anim.pause()` / `anim.resume()` / `anim.restart()`
- `anim.seek(seconds)` / `anim.seek_normalized(0..1)`
- `anim.set_rate(float)` / `anim.cross_fade(meta, duration)` / `anim.one_shot(meta)`

Queries: `state()`, `playback_time()`, `normalized_time()`, `duration()`,
`last_event()`, `root_motion_request()`.

### Locomotion Blend

`LocomotionBlendDesc` fields: clip/speed pairs, sync group name.

- `anim_system.create_locomotion_blend(desc, LocomotionBlendHandle&)`
- `anim.play_blend(LocomotionBlendHandle)`
- `anim.set_blend_parameter(speed_m_per_s)`

### Additive Layers

`AdditiveLayerDesc` fields: `clip`, `weight`, `joint_mask` (joint name list).

- `anim.set_additive_layer(slot, AdditiveLayerDesc)` — slot 0 or 1
- `anim.set_layer_weight(slot, float)`

### Root Motion

| Policy | Behavior |
|---|---|
| `Ignore` | Authored root pose applied; no displacement request |
| `AnalyzeOnly` | Exposes desired speed/distance; does not move entity |
| `ControllerOwned` | Host supplies delta; engine compensates visual root |
| `RequestClamped` | Engine produces desired delta; host acknowledges achieved |

- `anim.acknowledge_root_motion(handle, tick, achieved_translation, achieved_rotation)`

Engine compensates the visual root for any rejected portion.

### Joint & Socket Queries

- `anim.joint_world_transform(name) → Mat4` — presentation pose
- `anim.joint_fixed_transform(name) → Mat4` — fixed-tick pose
- `anim_system.create_socket(anim, joint_name, local_offset) → SocketHandle`
- `scene.attach_to_socket(EntityId, SocketHandle, AttachPolicy)`
- `scene.detach_from_socket(EntityId, DetachPolicy)`

### Transform Animator (non-joint node clips)

- `transform_animator.play(clip, mode)` / `stop()` / `pause()` / `resume()`
- `transform_animator.seek(seconds)` / `set_rate(float)` / `cross_fade(clip, duration)`

---

## 8. Path Following

### Path Resources

Path types: `Polyline`, `CatmullRom`, `CubicBezier`.

`Path3DDesc` fields: `type`, `closed`, `points` (Vec3 list),
`arc_length_table_samples`.

- `path_system.create_path(Path3DDesc, Path3DHandle&)`

### Sampling

- `path.sample_by_parameter(t) → PathSample` — position, tangent, normal, segment index
- `path.sample_by_distance(meters) → PathSample`
- `path.nearest_distance(world_point) → float`
- `path.total_length() → float`

### Path Follower Component

- `follower.set_path(Path3DHandle)` / `set_speed(m_per_s)` / `set_mode(Once|Loop|PingPong)`
- `follower.set_orientation_mode(mode, up)` / `pause()` / `resume()`
- `follower.on_marker(callback)` / `on_complete(callback)`
- `follower.desired_displacement() → Vec3` — apply via collision or transform

---

## 9. Curves & Tweens

### Curves

Value types: `float`, `Vec2`, `Vec3`, `Vec4`, `Color`.

Interpolation modes: `Step`, `Linear`, `SmoothStep`, `CubicBezier`,
`EaseIn`, `EaseOut`, `EaseInOut`.

- `curve_system.create_curve(CurveDesc, CurveHandle&)`
- `curve.sample(t) → T` — by normalized parameter
- `curve.sample_time(elapsed, duration) → T`

### Tweens

`TweenOptions` fields: `duration`, `delay`, `rate`, `mode`
(Once/Loop/PingPong), `time_domain` (FixedSimulation or Presentation).

- `tween_system.create(target_handle, parameter_name, from, to, options) → TweenHandle`
- `tween.pause()` / `resume()` / `seek(t)` / `cancel()`

Driveable targets: camera parameters, lights, material-instance parameters,
UI values, and other declared engine values.

### Tween Groups

- `tween_system.create_group(Parallel|Sequence) → TweenGroupHandle`
- `group.add(TweenHandle)` / `start()` / `pause()` / `cancel()`
- `group.on_complete(callback)`

---

## 10. Collision — 2D

### Primitives & Components

Shapes: line segment, AABB, circle, vertical capsule, trigger box.

`Collider2DDesc` fields: `shape`, dimensions, `layer`, `mask`,
`response` (Solid/Trigger/OneWay).

- `scene.add_component<Collider2D>(EntityId, Collider2DDesc)`
- `scene.add_component<Trigger2D>(EntityId, Trigger2DDesc)`

`Trigger2DDesc` includes `on_enter` and `on_exit` callbacks.

### Collision Filter

`CollisionFilter` fields: `layer_mask`, `include_triggers`,
`ignored_ids`, optional `callback(QueryMeta, CandidateMeta) → Ignore|Overlap|Block`.

Callback is invoked in stable collider-ID order; must be deterministic,
allocation-free, and non-mutating.

### Queries (all allocation-free)

- `collision.overlap(shape, filter) → [ColliderHit]`
- `collision.ray_cast(ray, filter) → optional<RayCastHit>` — point, normal, distance
- `collision.shape_cast(shape, delta, filter) → optional<ShapeCastHit>`
- `collision.closest_point(shape, point) → Vec2`
- `collision.ground_probe(pos, dir, dist, filter) → optional<GroundHit>` — normal, distance, slope class

### Kinematic Body

- `body.move(displacement) → KinematicResult`

`KinematicResult` fields: `achieved_displacement`, `is_grounded`,
`support_collider`, `ground_normal`, `slope_class`, `ceiling_contact`,
`contacts`.

### Step/Slope/Grounding Helper

`GroundingHelperConfig` fields: `max_step_height`, `max_walkable_slope`,
`skin_width`, `ground_probe_dist`, `ground_snap_dist`, `max_iterations`.

- `helper.move(body, displacement) → GroundingResult`

`GroundingResult` fields: `grounded`, `support_collider`,
`accepted_step_height`, `achieved_displacement`, `ceiling_contact`,
`all_contacts`.

---

## 11. Collision — 3D Spatial Queries

Allocation-free; no scene physics required:

- `spatial.ray_plane(ray, plane) → optional<float>` — distance
- `spatial.ray_aabb(ray, aabb) → optional<float>`
- `spatial.ray_sphere(ray, sphere) → optional<float>`
- `spatial.sphere_aabb_overlap(sphere, aabb) → bool`
- `spatial.frustum_aabb(frustum, aabb) → Visibility` — Outside | Intersects | Inside
- `spatial.frustum_sphere(frustum, sphere) → Visibility`

---

## 12. Particles

### Emitter Resource

`EmitterResourceDesc` fields:

| Field group | Fields |
|---|---|
| Emission | `emission_modes` (Continuous / TimedBurst / ExplicitBurst), `emission_rate`, `bursts` list |
| Spawn | `spawn_shape` (Point / LineSegment / Box / Circle / Sphere / Shell / BoundedVolume + local transform) |
| Per-particle ranges | `lifetime`, `speed`, `direction`, `spread_angle`, `acceleration`, `drag` |
| Visual ranges | `initial_size`, `end_size_scale`, `color_start/end`, `opacity_start/end`, `rotation_initial`, `angular_velocity` |
| Atlas | `atlas_cols`, `atlas_rows`, frame mode, frame rate |
| Capacity | `max_particles`, `overflow_policy` (DropNewest / DropOldest / ReduceEmission) |
| Classification | `blend_mode` (Additive / PremultipliedAlpha), `simulation_space` (World / Local), `readability` (Essential / Decorative) |

- `particle_system.create_emitter_resource(desc, ParticleEmitterResourceHandle&)`

### Emitter Instance Controls

- `particles.create_emitter(resource) → EmitterHandle`
- `emitter.start()` / `stop_emitting()` / `stop_and_clear()`
- `emitter.pause()` / `resume()` / `restart()` / `seek_to_zero()`
- `emitter.burst(count)`
- `emitter.set_transform(Mat4)` / `set_enabled(bool)`

### Diagnostics

- `particle_system.emitter_stats(EmitterHandle) → ParticleStats`

`ParticleStats` fields: `live_count`, `spawned_total`, `dropped_count`,
`expired_count`, `overflow_reason`.

---

## 13. Audio

### Loading

- `assets.load_audio_clip(uri, AudioClipHandle&) → Status` — short WAV/OGG, memory-backed
- `assets.open_audio_stream(uri, StreamHandle&) → Status` — long music/ambience

### Playback

`PlayOptions` fields: `bus`, `gain`, `pitch`, `loop`, `loop_start`,
`loop_end`, `priority`, `positional`.

- `audio.play(AudioClipHandle|StreamHandle, options) → AudioSourceHandle`
- `audio.stop(src)` / `pause(src)` / `resume(src)` / `seek(src, seconds)`
- `audio.fade_in(src, duration)` / `fade_out(src, duration)`
- `audio.cross_fade(from, to, duration, mode)` — `EqualPower` or `Linear`
- `audio.set_gain(src, float)` / `set_pitch(src, float)`

### Positional Audio

- `audio.set_position(src, Vec3)`
- `audio.set_listener(world_transform)` — supplied by host/camera

### Buses

Available buses: `Master`, `Music`, `Effects`, `Ambient`, `UI`.

- `audio.set_bus_gain(AudioBus, float)`
- `audio.set_bus_mute(AudioBus, bool)`

---

## 14. Update Groups

- `services.create_update_group(name) → UpdateGroupHandle`
- `services.pause_group(handle)` / `resume_group(handle)` / `single_step_group(handle)`
- `services.group_state(handle) → Running | Paused | SingleStep`

Components (emitters, audio sources) accept an optional group handle at
creation. Pausing a group freezes simulation clocks and event cursors.
Resuming continues from preserved time without retroactive ticks, markers,
particle bursts, or audio one-shots.

---

## 15. Quality Service

### Capability Report (immutable, detected at init)

`CapabilityReport` fields: API/version limits, `max_texture_size`,
`max_joint_count` (≥128), `max_local_lights` (≥4), `supports_depth_sampling`,
`supports_compressed_textures`, `audio_device_available`, `active_modules`.

### Quality Settings (mutable)

`QualitySettings` fields: `preset`, `render_scale`, `shadow` (Off/Standard/High),
`shadow_map_size` (shadow-map resolution in px), `height_mapping`
(Off/Low/Standard), `particle_capacity`, `audio_voices`, `anisotropy`,
`reduced_atmosphere`.

Named presets:

| Preset | Key settings |
|---|---|
| `PortableBaseline` | Portability floor; 2000 particles, 32 voices, 1.0 scale |
| `Low` | 0.75 render scale, shadows Off, 1000 particles, 24 voices |
| `Standard` | Inherits Portable Baseline |
| `High` | 2048² shadow map, Standard height mapping, 4000 particles |

### Quality Requests

- `services.request_quality(QualityPreset | QualitySettings)`
- `services.quality_state() → Requested | Applying | Active | Failed`
- `services.quality_failure_reason() → string`

A failed change retains the previous active settings with an actionable reason.

---

## 16. Diagnostics & Debug Services

### Per-Frame Counters

- `renderer.counters() → RenderCounters` — `draw_calls`, `triangles`, `submitted`, `culled`, `state_changes`, `program_binds`, `instanced_batches`, `particle_instances`, plus shadow diagnostics (`shadow_lights`, `shadow_casters`, `shadow_batches`)
- `anim_system.counters() → AnimationCounters` — `samples_this_frame`, `palette_uploads`
- `collision.counters() → CollisionCounters` — `queries`, `filter_callbacks`, `broad_phase_candidates`
- `particle_system.counters() → ParticleCounters` — `live_particles`, `spawned_total`, `dropped_total`

### Shader Hot Reload (debug builds only)

- `renderer.reload_shader(ShaderPackageHandle) → Status`

If compilation fails, the previous valid program is retained and `Status`
carries the GLSL error message.

### Immediate Diagnostic UI

The engine provides an ImGui-backed diagnostic overlay (default toggle: F1)
showing: engine version, build profile, platform, GL version, capability
report, active quality preset, frame time, draw stats, scene hierarchy,
animation state, particle counts, and audio voice state.

The host application adds custom panels by issuing ImGui calls from
`on_imgui()`.

---

## Appendix A — Vertex Semantics

| Semantic | Attribute location | Required for |
|---|---|---|
| `Position` | 0 | Every mesh |
| `Normal` | 1 | Lit materials |
| `Tangent` | 2 | Normal/height mapping |
| `TexCoord0` | 3 | Textured materials |
| `Color0` | 4 | Vertex color / AO |
| `Joints0` | 5 | Skinned meshes |
| `Weights0` | 6 | Skinned meshes |

Instance attributes (fixed locations): four world-transform rows, one
color-tint value, one custom parameter value.

## Appendix B — Render Queue IDs

| Queue | Usage |
|---|---|
| `Opaque` | Fully opaque surfaces; depth-sorted front-to-back |
| `Masked` | Alpha-cutoff; renders with opaque depth semantics |
| `Transparent` | Alpha-blend; sorted back-to-front per coarse layer |
| `Overlay` | Screen-space elements drawn after post-processing |

## Appendix C — Collision Layer Conventions

The engine provides 32 user-definable layer bits. Recommended baseline
assignments:

| Bit | Suggested name |
|---|---|
| 0 | `World` — static geometry |
| 1 | `Character` — player and NPCs |
| 2 | `Trigger` — non-blocking event volumes |
| 3 | `Projectile` |
| 4 | `Platform` — moving platforms |
| 5–31 | Application-defined |
