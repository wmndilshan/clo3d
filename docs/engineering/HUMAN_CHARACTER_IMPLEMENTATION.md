# Human Character Implementation

## Before
`MotionController.h` held a hard-coded 24-joint table (with left/right reversed relative to SMPL and arms placed
below the asset's actual T-pose arms), Euler-angle procedural poses, and inverse-distance weights to the 4 nearest
joints. The avatar was the low-poly Antonia OBJ (open mesh, 13 components). `Skeleton.h`/`BodyDeformer.h` exist but
are unreferenced and do not compile against glm (`Mat4::identity()`); they are left untouched.

## Character representation (now)
| Concern | Implementation |
|---|---|
| Render mesh | SMPL neutral template, 6890 vertices / 13776 triangles, lifted so the soles rest on y = 0 (`SmplAsset.h`) |
| Collision mesh | `DeformableBodyCollider` builds its own compacted proxy from a triangle selection (`rig.collisionTriangle`); for SMPL all triangles are used because the mesh is closed. For Antonia, eyes/tongue/mouth interior are excluded |
| Skeleton / hierarchy | SMPL-24 order and parents (`CharacterRig.h`), checked against the asset's `parents_i32.bin` at load |
| Joint positions | SMPL joint regressor applied to the template (authored) |
| Skin weights | SMPL authored LBS weights, reduced to the 4 largest per vertex and renormalised |
| Pose | `SkeletonPose`: per-joint local quaternion relative to the identity-oriented bind pose + root offset |
| Body surface queries | `DeformableBodyCollider` (closest point, signed distance, barycentric surface binding) |
| Garment attachments | surface bindings (triangle, barycentric, normal offset) stored by `GarmentSimulation` |
| Landmarks | `BodyLandmarks` (neck, shoulder, elbow, hip joints; chest/hip half-widths; torso depth; arm radius) used to size and arrange patterns |

Measured SMPL topology: closed, edge-manifold, consistently oriented, 1 component, outward winding (signed volume
+0.0748 m^3), height 1.717 m.

Fallback paths kept: `CharacterRigBuilder::fromSegmentedMesh` derives joints from Poser body-part group boundaries
(the OBJ importer now preserves `g` groups and `vt` UVs) and weights with a boundary falloff. This is derived, not
authored, rigging. `fromBoundingBox` gives the old nearest-joint behaviour for arbitrary meshes.

## Animation (`SkeletalPose.h`, `ProceduralClips.h`, `MotionController.h`, `BvhImporter.h`)
- FK: `G_j = G_parent * T(rest_j - rest_parent) * R_j`, skinning `S_j = G_j * T(-rest_j)`, evaluated from the bind
  pose every time (no accumulation). Linear blend skinning; dual-quaternion skinning is not implemented.
- Clips are keyframed `AnimationClip`s (quaternion slerp, translation lerp, binary-searched keys). Idle, Walk, Squat
  and Arms Up are procedural phase functions with minimum-jerk easing, baked at 30 fps, with a vertical
  foot-planting root correction. Walk lowers the arms 57 deg (reduced from 69 deg after the armpit pinch found in
  validation).
- Playback: play / pause / stop / rest pose, loop, speed, seek, crossfades (min-jerk blend from the pose at switch
  time; default 0.35 s).
- BVH import: hierarchy + motion parsing, Mixamo/CMU/SMPL name aliases, FK over the full source hierarchy (unmapped
  intermediate joints still contribute), per-joint rest-bone alignment (handles A-pose vs T-pose sources; bone twist
  not corrected), root translation scaled by the hip-height ratio. Tested with authored fixtures (T- and A-pose rest),
  including mesh playback through the controller. glTF import is not implemented.

## Tests
`test_character_rig`: SMPL asset validity, anatomical joint order, weight normalisation, bind-pose identity
skinning, FK composition (knee flexion, hip+knee chain), deterministic and seek-equivalent clip evaluation for all
4 clips, walk loop closure, squat foot planting, crossfade continuity (< 8 deg per frame), BVH import/retargeting,
segmented-OBJ fallback. Existing `test_human_motion` and `test_animation` still pass.
