# Main Character Full-Body Animation Pipeline

This document defines how the jungle-adventure hero is designed, modeled, rigged, animated, exported, validated, and played by the reusable engine. It supplements the animation and asset requirements in [the main requirements and implementation plan](pseudo-3d-side-scrolling-adventure-requirements-and-plan.md).

The production goal is one expressive full-body hero whose movement is responsive enough for platforming and natural enough for the cinematic visual style. Animation is produced offline; no AI service is required by the shipped game.

## 1. Production Overview

```text
Character brief
  -> concept and proportions
  -> game-resolution mesh and materials
  -> control rig and export skeleton
  -> skin weights
  -> blockout animation clips
  -> retargeting and manual cleanup
  -> GLB and animation metadata export
  -> engine validation scene
  -> gameplay state-machine integration
```

Recommended production approach:

- Use Blender as the authoritative character, rigging, and animation file.
- Use a Rigify-generated or custom control rig for animation.
- Export a smaller deform skeleton rather than control, IK, mechanism, or helper bones.
- Use actor video, pose estimation, or reusable motion as a first pass where useful.
- Manually author and clean contacts, balance, silhouettes, interaction poses, starts, stops, turns, jumps, climbs, and ledge movement.
- Validate a gray mannequin in the engine before investing in the final model and animation polish.

## 2. Required Deliverables

```text
assets_src/blender/hero/
  hero_master.blend
  hero_model.blend                 # optional split working file
  hero_rig.blend                   # optional split working file
  animations/
    locomotion.blend
    traversal.blend
    interactions.blend
  references/
    motion_briefs/
    approved_video/

assets_runtime/models/
  hero.glb
  hero.animations.json

assets_runtime/textures/hero/
  hero_basecolor.ktx2
  hero_normal.ktx2
  hero_orm.ktx2

docs/character/
  hero_rig_map.md
  hero_export_checklist.md
  hero_asset_provenance.json
```

The source files retain the animator-friendly control rig. `hero.glb` contains only runtime mesh, materials, deform skeleton, skin, and approved animation clips.

## 3. Character Modeling Requirements

### 3.1 Scale and Orientation

- Author in meters.
- Hero height is approximately 1.8 m unless the final design specifies otherwise.
- Place the feet on Y=0 in the bind pose.
- Place the root at the character's ground-projected origin.
- The validated runtime hero faces +X.
- Engine world axes are X horizontal travel, Y up, and Z visual depth.
- Apply object scale before rig binding and export.

### 3.2 Geometry Budget

| Item | Target |
| --- | ---: |
| Visible hero triangles | 25k–40k |
| Exported deform joints | 80 maximum |
| Joint influences | 4 maximum per vertex |
| Hero base-color texture | 2048×2048 maximum by default |
| Hero normal texture | 2048×2048 maximum by default |
| Hero ORM/data texture | 1024×1024 or 2048×2048 as justified |

Topology must support deformation around shoulders, elbows, wrists, hips, knees, ankles, neck, and face silhouette. Avoid unnecessary geometry hidden permanently under clothing.

### 3.3 Mesh Organization

- Prefer one principal skinned body/clothing mesh when this simplifies draw calls and avoids seams.
- Separate hair, cloth pieces, bags, or equipment are allowed when they require independent material, visibility, or bone attachment.
- Rigid accessories should use a rigid joint attachment or vertices weighted completely to one bone.
- Loose clothing may use a few authored secondary bones. Runtime cloth simulation is outside the MVP.
- Eye and facial geometry may remain static. Facial animation is optional and must not delay the required full-body animation set.

### 3.4 Materials

The runtime material subset is:

- Base color.
- Normal map.
- Metallic/roughness/ambient-occlusion data using the project channel convention.
- Emissive where explicitly required.
- Alpha mode and cutoff for hair cards or small transparent details.

Source textures remain lossless. Release textures use the project's KTX2/Basis pipeline, with development fallbacks where needed.

## 4. Skeleton and Rig

### 4.1 Separation of Rigs

The Blender file contains two logical layers:

1. **Control rig:** animator-facing IK/FK controls, pole targets, constraints, custom shapes, and helper mechanisms.
2. **Deform skeleton:** the stable joint hierarchy exported to GLB and consumed by the engine.

The control rig may exceed the runtime joint budget because it is not exported. Animation must be baked or evaluated onto the deform skeleton before export.

### 4.2 Suggested Deform Hierarchy

```text
root
└── pelvis
    ├── spine_01
    │   └── spine_02
    │       └── chest
    │           ├── neck
    │           │   └── head
    │           ├── clavicle.L
    │           │   └── upper_arm.L
    │           │       └── lower_arm.L
    │           │           └── hand.L
    │           └── clavicle.R
    │               └── upper_arm.R
    │                   └── lower_arm.R
    │                       └── hand.R
    ├── thigh.L
    │   └── shin.L
    │       └── foot.L
    │           └── toe.L
    └── thigh.R
        └── shin.R
            └── foot.R
                └── toe.R
```

Finger chains, arm/leg twist joints, accessory joints, and a jaw joint may be added while remaining under 80 exported joints.

### 4.3 Skeleton Rules

- Bone names are unique, stable, and never silently renamed after animation production begins.
- Use one root joint for the exported skeleton.
- Avoid negative or non-uniform animated joint scale.
- Use a consistent bind pose across all animation files.
- Do not change joint hierarchy, rest transforms, or inverse-bind assumptions after approved animation has been produced without revalidating every clip.
- Preserve a versioned `hero_rig_map.md` that maps control-rig controls and source-retarget joints to deform joints.
- Export deformation bones only.

### 4.4 Rig Controls

The animator control rig should provide:

- IK/FK switching for arms and legs.
- Foot roll and toe pivot.
- Hand and foot space switching.
- Pelvis, chest, and head isolation.
- Pole-vector controls.
- Copy/flip pose support.
- Stable root and center-of-mass controls.
- Optional finger curl controls.

Rigify may generate the control rig, but the final export mapping and deform hierarchy remain project-owned.

## 5. Skinning and Deformation

### 5.1 Weighting Rules

- Normalize all vertex weights.
- Remove zero and negligible weights.
- Limit every vertex to four non-zero influences before export.
- Never depend on runtime truncation to repair authoring errors.
- Keep left/right weights symmetrical where the design is symmetrical.
- Use corrective topology and careful weights before adding more bones.

### 5.2 Deformation Test Poses

The skin must be approved in at least these poses:

- Deep crouch.
- High knee and long stride.
- Arms overhead for ledge hang.
- Elbows bent past 90 degrees.
- Hands reaching forward for a lever.
- Torso twist in both directions.
- Foot roll onto toe.
- Climb pose with opposing hands and feet.
- Hard landing compression.

Approval checks include collapsing joints, candy-wrapper twisting, detached clothing, visible intersections, broken normals, and silhouette discontinuities.

## 6. Animation Production

### 6.1 Required Clip Set

| Clip ID | Loop | Root-motion policy | Important contacts/events |
| --- | --- | --- | --- |
| `hero.idle.breath` | Yes | Ignore | Optional breathing phase |
| `hero.idle.look` | No/variation | Ignore | Variation complete |
| `hero.walk` | Yes | Extract for analysis, play in place | Left/right foot contact |
| `hero.run` | Yes | Extract for analysis, play in place | Left/right foot contact |
| `hero.start` | No | Controller-owned | First committed foot |
| `hero.stop` | No | Controller-owned | Plant/contact frame |
| `hero.turn` | No | Controller-owned | Facing switch marker |
| `hero.jump.start` | No | Controller-owned | Takeoff marker |
| `hero.jump.air` | Yes or held pose | Ignore | None required |
| `hero.land.soft` | No | Controller-owned | Foot contact and sound |
| `hero.land.hard` | No | Controller-owned | Contact, impact, recovery |
| `hero.crouch.idle` | Yes | Ignore | None required |
| `hero.climb.loop` | Yes | Authored request, controller-clamped | Hand/foot contacts |
| `hero.ledge.hang` | Yes | Ignore | Stable hand contacts |
| `hero.ledge.pull_up` | No | Authored request, controller-clamped | Hands, chest clear, feet land |
| `hero.interact` | No | Snap-point aligned | Interaction commit |
| `hero.pickup` | No | Snap-point aligned | Object attach/collect |
| `hero.hurt` | No | Controller-owned | Fail/impact marker |

Additional variations may be added only after the required clips pass engine validation.

### 6.2 Motion Brief

Create a motion brief before animating each clip:

```text
Clip ID:
Gameplay purpose:
Emotional tone:
Start pose:
End pose:
Looping rules:
Target duration:
Root-motion policy:
Required contact frames:
Required event markers:
Interaction/snap targets:
Allowed controller speed range:
Reference footage and license/provenance:
```

The motion brief prevents animation polish from drifting away from gameplay timing.

### 6.3 Recommended Production Order

1. Bind-pose and skinning test.
2. Idle breathing.
3. Walk and run loops.
4. Start, stop, and turn.
5. Jump start, airborne, soft landing, and hard landing.
6. Crouch.
7. Climb loop and ledge hang.
8. Ledge pull-up.
9. Interact and pickup.
10. Hurt/fail and idle variation.

The first five groups should be tested with a gray mannequin in the engine before final hero modeling and traversal animation are considered locked.

## 7. Video and AI-Assisted Motion

### 7.1 Recording Reference

When recording an actor:

- Use a fixed camera where possible.
- Record at 60 FPS when available.
- Keep the entire body and feet visible.
- Use bright, even lighting and a contrasting background.
- Avoid loose clothing that hides joint locations.
- Capture side and three-quarter views for contact-heavy movement.
- Perform several takes at gameplay speed and slower analysis speed.
- Mark the ground or prop positions used for jumps, ledges, and interactions.

### 7.2 Pose Estimation

MediaPipe Pose Landmarker or another offline pose estimator may produce an initial body-landmark sequence from video. This is reference/first-pass data, not a finished animation.

Expected limitations:

- Landmarks are positions rather than a complete production skeleton solution.
- Joint rotations must be reconstructed and stabilized.
- Feet may slide or penetrate the ground.
- Occluded limbs can flip or jitter.
- Spine twist, shoulder mechanics, fingers, and contacts require manual work.
- Estimated world scale and root translation require calibration.

### 7.3 Retargeting

1. Map source hips, spine, chest, neck, head, limbs, hands, feet, and toes to the control rig.
2. Align source and target rest poses.
3. Calibrate actor and character proportions.
4. Solve or constrain root translation and facing.
5. Bake the retargeted result into a new Blender Action.
6. Remove high-frequency jitter without erasing intentional impacts.
7. Rebuild foot plants, hand contacts, center of mass, arcs, and silhouette manually.
8. Preserve the raw retargeted take for comparison; never destructively overwrite it.

AI-assisted animation must have the same approval, provenance, and technical validation as manually keyed animation.

## 8. Manual Cleanup and Quality Gates

### 8.1 Locomotion

- First and last loop poses represent the same phase one cycle apart.
- Foot velocity approaches zero during planted contact.
- Hip travel and vertical bounce match the intended speed.
- Walk/run phase remains stable when cross-fading.
- Arms and torso counter-rotate naturally without obscuring the silhouette.
- In-place clip velocity metadata matches the controller's intended speed.

### 8.2 Jumps and Landings

- Gameplay controls the ballistic arc.
- Jump start reaches the takeoff pose at the authored event marker.
- Airborne pose remains readable when ascending and descending.
- Landing contact matches controller ground contact without delaying collision response.
- Hard landing recovery may temporarily limit acceleration only if gameplay configuration explicitly requests it.

### 8.3 Climb, Ledge, and Interaction

- Hands and feet land on authored targets within 10 cm in the engine validation scene.
- The destination capsule is checked before pull-up begins.
- Root-motion data is converted into a controller displacement request and never bypasses collision.
- The clip begins from a known snap pose and ends in a compatible locomotion pose.
- Lever and pickup commit events occur only once.

### 8.4 Acceptance Thresholds

- No repeated visible foot slide longer than 150 ms during steady locomotion.
- No exported vertex has more than four influences.
- No clip references a missing or renamed joint.
- Loop seams have no visible pose pop at normal playback speed.
- Contact events fire once when the fixed simulation crosses their timestamp.
- The hero remains recognizable and readable at the target side-scrolling camera distance.

## 9. Root Motion and Snap Points

The engine controller owns authoritative position, velocity, collision, and facing.

Root-motion policies:

| Policy | Use |
| --- | --- |
| `ignore` | Idle and airborne clips |
| `analyze_only` | Walk/run clips; measure authored speed but play in place |
| `controller_owned` | Starts, stops, turns, jump, land, and hurt |
| `request_clamped` | Pull-up, climb transitions, and authored interactions |

For `request_clamped`, animation calculates a desired root delta. The character controller sweeps that motion, clamps it against collision, and reports the achieved delta back to visual alignment.

Required named snap points are game data, not exported control bones:

```text
ledge.left_hand
ledge.right_hand
ledge.destination_feet
interaction.primary_hand
pickup.object
```

The level authoring tool or JSON data places these points. The animation defines which body contact should reach each point.

## 10. Blender Action Organization

- Use one clearly named Blender Action per runtime clip.
- Set an explicit manual frame range for every action.
- Mark whether the Action is cyclic.
- Stash or organize actions using the Blender version's supported Action/NLA workflow so the glTF exporter includes them.
- Reset unkeyed pose channels between actions to avoid leaking a previous action's pose.
- Bake constraints to deform-bone transforms for export when the exporter cannot evaluate a control feature directly.
- Keep raw mocap, cleanup, and final actions distinguishable by suffix in source files; export only approved runtime names.

Example source naming:

```text
hero.walk.raw
hero.walk.cleanup
hero.walk                 # approved runtime action
```

## 11. GLB Export

Use Blender's glTF 2.0 exporter with a checked-in export checklist or export preset.

Required export behavior:

- Format: binary glTF (`.glb`).
- Export selected hero mesh and armature only.
- Export skinning and animations.
- Export deformation bones only.
- Export normals, tangents, UVs, and required materials.
- Keep four joint influences; do not enable unlimited influences.
- Apply/evaluate required mesh modifiers.
- Use the glTF Y-up convention and validate the engine's +X-facing result.
- Sample constraint-driven animation when necessary.
- Optimize duplicate animation keys without removing required contacts.
- Exclude unapproved control objects, control bones, cameras, lights, and reference geometry.

Blender exporter behavior changes between releases, so the project pins the Blender version used for release exports and validates every produced GLB rather than relying only on saved UI settings.

## 12. Animation Metadata

glTF stores skeleton and transform animation, but game-specific loop rules, events, speed ranges, and root-motion policy belong in `hero.animations.json`.

Representative metadata:

```json
{
  "schema_version": 1,
  "skeleton": "hero",
  "clips": [
    {
      "id": "hero.walk",
      "gltf_animation": "hero.walk",
      "loop": true,
      "root_motion": "analyze_only",
      "nominal_speed_mps": 2.2,
      "events": [
        { "time_seconds": 0.10, "name": "footstep", "foot": "left" },
        { "time_seconds": 0.60, "name": "footstep", "foot": "right" }
      ]
    },
    {
      "id": "hero.land.soft",
      "gltf_animation": "hero.land.soft",
      "loop": false,
      "root_motion": "controller_owned",
      "events": [
        { "time_seconds": 0.12, "name": "foot_contact" },
        { "time_seconds": 0.18, "name": "land_sound" }
      ]
    }
  ]
}
```

Validation rejects duplicate clip IDs, missing glTF animations, out-of-range events, unknown root-motion policies, and required clips without metadata.

## 13. Runtime Animation Implementation

For an active clip:

1. Find the two keys surrounding the current sample time for each animated joint channel.
2. Interpolate translation and scale linearly.
3. Interpolate rotation using normalized shortest-path quaternion interpolation.
4. Build each joint's local animated transform.
5. Propagate local transforms through the joint hierarchy.
6. Multiply each global animated joint transform by its inverse-bind matrix.
7. Upload the final palette to the skinning uniform buffer.
8. Skin position, normal, and tangent in the vertex shader using at most four weighted joints.

Conceptually:

```text
skin_matrix =
    weight0 * joint_palette[joint0] +
    weight1 * joint_palette[joint1] +
    weight2 * joint_palette[joint2] +
    weight3 * joint_palette[joint3]

skinned_position = skin_matrix * bind_position
```

The hero uses at most 80 palette matrices. Gameplay events and root-motion requests advance on the fixed 60 Hz simulation timeline. Rendering may interpolate visual poses but must not fire gameplay events.

## 14. Animation State Machine Integration

Gameplay supplies animation parameters:

```text
planar_speed
grounded
vertical_velocity
facing
crouch_amount
climb_phase
hard_landing
one_shot_request
```

Animation selects and blends clips but cannot authorize gameplay actions. A ledge grab, pickup, or jump begins only after gameplay has validated it.

Initial blend durations:

| Transition | Duration |
| --- | ---: |
| Idle ↔ walk | 120 ms |
| Walk ↔ run | 150 ms |
| Locomotion → jump | 80 ms |
| Fall → soft land | 100 ms |
| Fall → hard land | 60 ms |
| Locomotion → turn | 100 ms |
| Locomotion → interact/pickup | 120 ms |

## 15. Engine Validation Scene

`hero_animation_lab` should load without a jungle level and provide:

- Clip selection and timeline scrubbing.
- Loop and playback-speed controls.
- Skeleton, joint names, bounds, and skin-weight visualization.
- Root trajectory and requested controller displacement.
- Contact and event-marker display.
- Ground grid, ledge, ladder/climb target, lever, and pickup target.
- Native and browser rendering through the same runtime loader and skinning shader.
- Counters for joints, vertices, influences, animation memory, CPU sampling time, and GPU upload size.

The lab is an engine/game-development tool target, not part of the public demo.

## 16. Validation Checklist

Before accepting a hero export:

- [ ] Correct scale, axes, origin, and +X facing.
- [ ] At most 80 deform joints.
- [ ] At most four normalized influences per vertex.
- [ ] No missing inverse-bind matrices or invalid hierarchy.
- [ ] No exported control bones or helper objects.
- [ ] All required clips exist with exact approved names.
- [ ] Clip frame ranges and loop flags are correct.
- [ ] Animation metadata validates against its schema.
- [ ] Event markers fall within clip duration and fire once.
- [ ] Walk/run loops match configured controller speeds.
- [ ] Foot and hand contact gates pass.
- [ ] Root-motion policy is declared for every clip.
- [ ] Materials and textures stay within budgets.
- [ ] Native and browser animation-lab results match visually.
- [ ] Asset provenance and license records are approved.

## 17. Suggested Production Schedule

| Stage | Typical effort with an experienced character artist/animator |
| --- | ---: |
| Character brief and concept approval | 2–5 days |
| Game-resolution model, UVs, and textures | 1–3 weeks |
| Control rig, deform skeleton, and skinning | 3–7 days |
| Core locomotion blockout | 3–7 days |
| Traversal and interaction clips | 2–4 weeks |
| Cleanup, export, and engine validation | 1–2 weeks |

These stages overlap with engine work when the gray mannequin and final hero share the same deform skeleton contract. Animation production is a likely critical path; placeholder clips must be integrated early.

## 18. Sources

- Blender Rigify manual: https://docs.blender.org/manual/en/latest/addons/rigging/rigify/index.html
- Blender Actions manual: https://docs.blender.org/manual/en/latest/animation/actions.html
- Blender glTF 2.0 import/export manual: https://docs.blender.org/manual/en/latest/addons/import_export/scene_gltf2.html
- MediaPipe Pose Landmarker: https://developers.google.com/edge/mediapipe/solutions/vision/pose_landmarker
- Khronos glTF 2.0 specification: https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html
