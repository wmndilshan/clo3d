# SMPL Pose-Corrective Implementation

## Data availability (established)
The avatar is genuinely SMPL, not just an SMPL-compatible hierarchy: `data/avatars/smpl/` holds the SMPL neutral
model exported by ZD_ECN (template, faces, authored LBS weights, joint regressor, parents, 10 shape blendshapes).
Pose blend shapes were present in the ZD_ECN clone but had not been vendored:

| ZD_ECN file | Layout | Used |
|---|---|---|
| `prompt_motion_app/.../smpl_shader_data/posedirs_207_f32.bin` (17.1 MB) | float32 [207][6890][3] | reference only (parity checks) |
| `android_smpl_app/.../smpl/posedirs_207_f16.bin` (8.6 MB) | float16 [207][6890][3] (`metadata.json`) | **vendored** as `data/avatars/smpl/posedirs_207_f16.bin` |

Measured float16 vs float32 difference: max 3.8e-6 m per basis entry, RMS 1.2e-7 m (largest entry 0.0104 m).
Source model per `metadata.json`: `basicModel_neutral_lbs_10_207_0_v1.0.0.pkl`. Licence: SMPL Model License (MPI),
same status as the SMPL data already in use; supplied by the repository owner through ZD_ECN (see
`data/avatars/smpl/README.md`). No data was downloaded from elsewhere and nothing was synthesised.

## Formulation (verified against ZD_ECN code, not assumed)
From ZD_ECN `smpl_pose_kinematics.comp::write_pose_feature`, `smpl_skinning.comp`, and the numpy tools
(`floor_contact_by_phase.py`: `(rot[:, 1:] - I).reshape(n, -1) @ posedirs`):

    f[(j - 1) * 9 + 3 * row + col] = R_j[row][col] - I[row][col]      j = 1..23 (root excluded), local rotations
    v_posed = v_template + sum_k f[k] * posedirs[k][v]               (added in the bind pose)
    v       = sum_j w_vj * G_j * inverse(B_j) * v_posed               (linear blend skinning)

Implementation: `poseCorrectiveFeatures` and `applyPoseCorrectives` (`cpp/avatar/SkeletalPose.h`), applied in
`MotionController::deformMesh` before skinning; normals are recomputed from the result and the collision proxy is
updated from the same mesh (`SimulationSession::updateBody` -> `DeformableBodyCollider::update`). Rest pose: every
feature is exactly zero, so the bind mesh is reproduced. Toggle: `MotionController::setPoseCorrectives`, desktop
Avatar tab "SMPL pose correctives (posedirs)".

Side fix found while reading ZD_ECN's shaders: `shapedirs` is laid out [10][6890][3]
(`smpl_blendshapes.comp`); the loader had assumed [6890][3][10]. Latent (no betas are applied in the app); corrected
in `SmplAsset.h`.

## Verification
- Numerical parity against an independent numpy implementation of SMPL (Rodrigues, features, rigid transforms,
  LBS; float32 posedirs) on three real ZD_ECN poses: max |engine - reference| = 4.8e-6 m (Mandiya f60),
  4.8e-6 m (squat f55), 5.4e-6 m (walk f70); corrective magnitudes up to 0.040 m. Plain LBS differs from the
  reference by up to 0.038 m.
- `test_character_rig` (embedded numpy reference vertices for Mandiya f60): max error 2.2e-6 m, offsets 3.0e-6 m;
  feature layout for a known rotation; determinism; bind pose unchanged; shoulder vertices move > 1 mm with
  correctives in the A-pose and arms-up.

## Cost
Dense evaluation (207 x 6890 x 3 multiply-adds, skipping zero features) is part of the skinning step: skinning +
normals + collider refit measured 1.4 ms/frame with correctives in `test_garment_fitting` (0.7 ms without).

## What correctives do NOT fix
They do not remove upper-arm/torso self-intersection (see SHOULDER_ARMPIT_DEFORMATION_ANALYSIS.md): piercing edges
change by less than 10% in every tested pose.
