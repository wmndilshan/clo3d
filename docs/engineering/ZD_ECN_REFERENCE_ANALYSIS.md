# ZD_ECN Reference Analysis

Reference: https://github.com/wmndilshan/ZD_ECN, cloned at commit `e93f7b55f31c8b7a33d3f5a2defbae4c61a34101` (2026-10-22).
The repository has no root LICENSE/COPYING file. It is owned by the same account as this project, and the
project owner explicitly instructed that the ZD_ECN SMPL human be used. The SMPL model data inside it is separately
licensed by the Max Planck Institute (see "Asset use" below).

## What was studied and what was done with it

| Reference file | Concept | Outcome in CLO3D |
|---|---|---|
| `prompt_motion_app/.../assets/smpl_shader_data/*.bin`, `smpl_uv_cylindrical_f32.bin`, `android_smpl_app/.../smpl/metadata.json` | SMPL neutral body exported to raw binaries: template, faces, LBS weights, joint regressor, parents, shape basis, cylindrical UVs | **Used directly** (copied unchanged to `data/avatars/smpl/`) as the desktop avatar, loaded by `cpp/avatar/SmplAsset.h` |
| `prompt_motion_app/.../shaders/skin.vert` | model matrix + normal matrix vertex transform, world-space varyings | Independently re-implemented in GLSL 3.30 (`cpp/rendering/CharacterShaders.h`), plus a real view-projection camera |
| `prompt_motion_app/.../shaders/skin.frag` | wrapped diffuse, warm subsurface tint, Blinn-Phong skin specular, rim, hemisphere ambient, `pow(1/2.2)` | Same concepts, re-derived in linear space: per-channel wrap, back-light transmission, two-lobe GGX + Schlick (F0 0.028), Fresnel-weighted rim, ACES-fit tone curve, single sRGB encode |
| `prompt_motion_app/.../shaders/floor.frag` | grid floor, soft contact shadow under the pelvis, radial fade | Re-implemented (`kFloorFragment`) |
| `prompt_motion_app/.../shaders/normals.comp` | per-vertex normal = normalised sum of incident face normals | CPU equivalent already existed (`GarmentMesh::computeNormals`, area weighted); it now runs after every skinning update. A GPU port was not needed: CPU normals for 6890 vertices are part of the 0.7 ms skin + refit cost |
| `zd_ecn_motion/generator/kinematics.py` | SMPL-24 joint order and parents, recursive SE(3) FK, analytic two-bone leg IK | Same joint order/parents (`kSmplParents`, verified against the SMPL `parents_i32.bin`); quaternion FK in `SkeletalPose.h`. The analytic IK was **not** ported; clips use a vertical foot-planting correction instead |
| `zd_ecn_motion/generator/actions.py` | phase-based gait, minimum-jerk easing `10s^3-15s^4+6s^5`, contralateral arm swing, contact scheduling | `ProceduralClips.h`: minimum-jerk easing and phase-based clips baked to keyframes; independent joint angles for the T-pose bind skeleton |
| `prompt_motion_app/.../cpp/prompt_motion_renderer.cpp` | perspective + look-at camera, depth test, floor-first lifecycle | Orbit camera (`cpp/scene/Camera.h`), depth-tested viewport pass with floor first (`ViewportRenderer.h`) |

Not used: ZD-ECN neural network weights (`zdecn_weights_*.bin`), SMPL pose-corrective blendshapes (`posedirs`,
17 MB; linear blend skinning only), the GPU SMPL compute pipeline (desktop skinning is on the CPU), skin textures
(`texture_skin_*.png`; the desktop has no PNG decoder dependency yet), Android/GLES code.

## Asset use

`data/avatars/smpl/README.md` records file provenance. Per `metadata.json` the data derives from
`basicModel_neutral_lbs_10_207_0_v1.0.0.pkl` (SMPL). SMPL is distributed under the MPI SMPL Model License
(non-commercial research unless separately licensed). Anyone distributing this project or using it commercially
must confirm they hold the appropriate SMPL licence. The CC0 Antonia OBJ is retained (`data/avatars/antonia-low.obj`)
and still loads through the segmented-OBJ rig path, but it is no longer the default avatar.
