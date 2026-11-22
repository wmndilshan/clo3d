# SMPL Avatar Deformation Validation and Close-Fit Pose Envelope

Date: 2026-11-21. Repository: `main` at `557dac1` plus the uncommitted working tree; build `build-main-post-merge` (RelWithDebInfo, MinGW GCC). Related documents:
- `BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md` section 14: the dynamic-fit investigation;
- `CLOSE_FIT_KNIT_CHARACTERIZATION_AND_INTEGRATION.md`: the fabric side.

**What this document can and cannot claim.** It verifies the *software* that deforms the avatar, and it measures how the *skinned SMPL mesh surface* deforms. **It is not a measurement of human skin.** The avatar has not been compared with any measured body (no subject scans, posed scans or marker data exist in the project), so its surface deformation is unvalidated as a physical quantity. Every "body surface strain" below is the membrane deformation of the triangle mesh, defined in section 3.

## 1. Deformation pipeline (as implemented)

| Stage | Implementation | File |
|---|---|---|
| Shape | SMPL neutral template `v_template` (6,890 vertices, 13,776 triangles). Shape coefficients (`betas`, 10) are supported but **not used** (template shape). Lifted so the lowest vertex is at y = 0; axes unchanged (+Y up, +Z forward, +X = body left) | `SmplAsset.h` |
| Skeleton | 24 SMPL joints regressed from the shaped vertices (`joint_regressor`); SMPL parent table, checked against the file | `SmplAsset.h`, `CharacterRig.h` |
| Skin weights | Authored SMPL LBS weights reduced to the 4 largest per vertex and renormalised. **Lossless for this asset**: every vertex has exactly 4 non-zero weights (section 2) | `CharacterRig.h` |
| Bind pose | The template T-pose; all bind joint orientations are identity (world aligned) | `CharacterRig.h` |
| Animation input | ZD_ECN `SMPLMOT1` clips: per-frame local axis-angle rotations (30 fps) plus a pelvis position. The root is mapped from ZD_ECN's Z-up world (`R0 = D L0`, D = Rx(−90°)), and horizontal root travel is removed (`inPlace`) | `SmplMotionClip.h` |
| Interpolation | Keyframe slerp (rotations) and lerp (root offset); played at 60 Hz. Crossfades slerp per joint from the shown pose | `Animation.h`, `SkeletalPose.h`, `MotionController.h` |
| Forward kinematics | `G_j = G_parent · T(J_j − J_parent) · R_j`, root `T(J_0 + offset) · R_0`; skinning matrix `S_j = G_j · T(−J_j)` | `SkeletalPose.h` |
| Pose correctives | SMPL pose blend shapes: `v = v_bind + Σ_k (R_j − I)_k · posedirs_k`, for joints 1–23 (the root is excluded), applied **before** skinning. Stored as float16 (max error 3.8e-6 m against float32) | `SkeletalPose.h`, `MotionController.h` |
| Skinning | Linear blend skinning, `x = Σ w_k S_{j_k} v` (no dual-quaternion or other method) | `SkeletalPose.h` |
| Collision surface | The same 6,890-vertex skinned mesh, every frame (all triangles flagged as collision triangles), in an overlap-aware `DeformableBodyCollider` with the substep body interpolation and friction reference of section 14 | `MotionClothHarness.h`, `DeformableBodyCollider.h` |

**Visual and collision geometry are identical.** Everything above, including the pose correctives, affects garment contact. This is SMPL's own formulation (template + pose blend shapes + LBS with regressed joints). The independent checks are in section 2 and the existing `test_character_rig` (identity pose, FK order, composition, and pose correctives against an independent numpy SMPL implementation on 7 vertices).

**Reference poses** (each comparison below names its own):

| Name | Definition |
|---|---|
| Template / bind | T-pose, floor-lifted |
| Trouser fitting pose | Bind pose with both hips abducted 0.25 rad (14.3°); the BoxerBriefs fitting pose. **Default reference for body surface strain** |
| Clip first pose | The clip at t = 0, reached through the 0.5 s crossfade |
| Current pose | The pose at the frame in question |
| Frozen / static pose | A clip or envelope pose held after a crossfade |

**Vertex correspondence:** LBS keeps topology and vertex order, so vertex i is the same material point in every pose; `meshSurfaceStrain` refuses meshes of different sizes.

**Pelvis-frame angles** (diagnostic kinematics, section 14): hip flexion is measured about the pelvis left–right axis, with "up" taken from pelvis → spine1. At the trouser fitting pose this reads −14° / −16°, not 0, because the template's pelvis → spine1 axis is not vertical. The commanded local flexion angle is therefore about 14° more than the measured pelvis-frame flexion. Section 14's "start stance 17° hip flexion" is a pelvis-frame value, about 31° commanded.

## 2. Software verification (`test_smpl_surface_deformation`, new CTest, 10.6 s)

| Check | Result | Gate |
|---|---|---|
| Surface deformation gradient: identity, rigid motion, uniform scale, uniaxial stretch along an off-edge direction, simple shear, collinear and collapsed triangles | Exact to 1e-4. Degenerate triangles are flagged, not reported as huge stretches | Pass |
| Engine weights against the raw SMPL binary | Max non-zero influences per vertex 4. Max \|engine − raw\| 1.2e-7. Dropped weight mass 6e-8 | Pass |
| Joint regressor rows sum to 1 (joints follow the shape affinely) | [1.0000000, 1.0000000] | Pass |
| Root-only pose (rotation 0.9 rad about an oblique axis plus a 0.37 m translation), correctives on | Positions match an exact double-precision rigid transform to **0.49 µm**. Stretch deviation p99 8.8e-5 (float32 rounding on centimetre edges) | Pass |
| Same flexed pose with and without that root transform | Stretch difference p99 8.3e-5: the pose correctives do not depend on the root | Pass |
| Mirror symmetry (left hip 60° + knee 70° against the mirrored right pose) | Median excess over the template's own mirror mismatch: 0.32 mm without correctives, 2.5 mm with them. Off the 6 mm midline band: p99 9.5 / 9.6 mm, max 18 / 11 mm (template mismatch over lever arms). The tail inside the band (up to 143 mm) is a mirror-map limitation at the midline (section 4.3). An independent numpy LBS gives the same distribution | Pass (median; off-midline p99 < 12 mm, max < 25 mm) |
| Asset fingerprint and weight integrity (2026-11-22) | SHA-256 of 8 binaries pinned. All 6,890 vertices valid (finite, in range, sorted, unique, sum 1). The 33 flagged midline vertices are each their own mirror with a coherent neighbourhood | Pass |
| 11 ZD_ECN clips at 60 Hz | All finite. **No degenerate pelvis/thigh triangle.** One collapsed triangle in one frame at the left shoulder (Dance mandiya) | Pass (lower body) |
| Pure hip flexion sweep | Surface stretch increases monotonically with angle | Pass |

**No software defect was found in the avatar deformation pipeline.** It reproduces the SMPL equations, the weight reduction is lossless, global transforms are rigid, and the deformation is symmetric where the asset is symmetric.

## 3. Surface deformation measure

For each triangle, with reference vertices `A0, B0, C0` and current `A, B, C` (`cpp/avatar/SurfaceDeformation.h`):

- **Reference tangent basis:** `e1 = (B0 − A0)/|B0 − A0|`, `e2 = n0 × e1`.
- **Reference edge matrix (2 × 2):** `D0`, the edges `B0 − A0` and `C0 − A0` expressed in (`e1`, `e2`).
- **Current edge matrix (3 × 2):** `Ds = [B − A, C − A]`.
- **Surface deformation gradient:** `F = Ds D0⁻¹` (3 × 2).
- **Surface right Cauchy–Green tensor:** `C = FᵀF` (2 × 2). Its eigenvalues are λ1² ≥ λ2².
- **Reported quantities:**
  - principal stretches λ1 and λ2, and the major principal direction;
  - area ratio λ1λ2;
  - engineering principal strain λ − 1, comparable with the cloth solver's edge strain (len − rest)/rest;
  - Green–Lagrange membrane strain `E = (C − I)/2`.

**Why this measure.** λ1 − 1 is the largest elongation of any material line in the triangle. It is invariant to rigid motion and independent of how the triangle's edges happen to be oriented.

**Comparison with section 14.** That section used body-edge elongation clamped at 0. That measure underestimates principal stretch because a mesh edge is rarely aligned with the principal direction. At the same frames it reads about half: Walk 24% by edges against 47% by λ1; Spin 41% against 79%.

**Degeneracy:**
- A reference triangle with area ≤ 1e-12 m², or with height/longest edge < 1e-4, is flagged.
- A current triangle with area ratio < 1e-3 is flagged.
- Flagged triangles produce no stretch value.
- Orientation flips cannot be detected from one triangle in 3D and are not classified.

**Limits:** this is a membrane measure of the mesh surface. It is not a 3D tissue strain tensor: it has no thickness, no through-thickness shear and no skin sliding over tissue.

## 4. Measured avatar surface deformation

### 4.1 Hip-flexion sweep

Pelvis/thigh skin: 1,668 triangles whose three vertices are driven mainly by the pelvis or a hip joint. Reference: the trouser fitting pose. Commanded local angles. Pose correctives on.

| Hip / knee (°) | λ1 − 1 p50 | p95 | max | λ2 − 1 p05 | Area ratio p05 / p95 | Edge elongation p95 (old measure) |
|---|---|---|---|---|---|---|
| 15 / 0 | 0.021 | 0.119 | 0.263 | −0.144 | 0.86 / 1.13 | 0.062 |
| 30 / 0 | 0.044 | 0.228 | 0.498 | −0.282 | 0.72 / 1.24 | 0.120 |
| 45 / 0 | 0.068 | 0.324 | 0.710 | −0.417 | 0.59 / 1.33 | 0.175 |
| 60 / 0 | 0.092 | 0.404 | 0.908 | −0.528 | 0.48 / 1.43 | 0.223 |
| 90 / 0 | 0.139 | 0.578 | 1.294 | −0.602 | 0.37 / 1.60 | 0.300 |
| 17 / 58 | 0.063 | 0.234 | 0.445 | −0.267 | 0.77 / 1.23 | 0.138 |
| 45 / 90 | 0.142 | 0.409 | 0.894 | −0.536 | 0.50 / 1.43 | 0.270 |
| 90 / 110 | 0.223 | 0.626 | 1.445 | −0.735 | 0.28 / 1.75 | 0.373 |

- Without correctives, the p95 values are larger (for example 0.413 against 0.324 at 45°): the correctives partly counteract LBS collapse.
- Relative to the template bind pose, the fitting pose itself already has p95 0.119: abducting the hips for fitting stretches the inner-thigh and groin skin.
- The skinned surface deforms strongly. At 30° hip flexion, 5% of the pelvis/thigh skin is stretched by more than 23% and compressed to 72% of its area. The groin and buttock creases carry the extremes, which is where LBS is known to fold and collapse.

### 4.2 ZD_ECN clips

Reference: the fitting pose. Correctives on.

| Clip | Lower-body λ1 − 1 p95, worst frame | Area ratio p05 / p95 | Whole-body λ1 max (segment) | Whole-body λ2 min (segment) | Max single-frame step relative to the pelvis |
|---|---|---|---|---|---|
| Walk | 0.454 | 0.46 / 1.40 | 2.29 (L hip) | 0.002 (L hip) | 61 mm |
| Jump | 0.535 | 0.32 / 1.57 | 2.36 (pelvis) | 0.002 (R shoulder) | 202 mm |
| Squat | 0.622 | 0.32 / 1.63 | 2.53 (pelvis) | 0.003 (R shoulder) | 15 mm |
| Spin | 0.879 | 0.39 / 1.65 | 3.61 (L hip) | 0.003 (R collar) | 84 mm |
| Dance step | 1.224 | 0.40 / 1.73 | 8.64 (R hip) | 0.006 (L hip) | 217 mm |
| Dance mandiya | 1.292 | 0.42 / 1.63 | 8.71 (R hip) | 0.005 (L shoulder) | 197 mm |
| Dance turn | 1.307 | 0.40 / 1.64 | 9.11 (R hip) | 0.008 (L hip) | 190 mm |
| Moonwalk | 0.539 | 0.42 / 1.48 | 2.74 (L hip) | 0.002 (L shoulder) | 60 mm |
| Pop hits | 0.516 | 0.45 / 1.46 | 2.40 (L foot) | 0.007 (L shoulder) | 285 mm |
| Pose point | 0.556 | 0.46 / 1.46 | 2.88 (L hip) | 0.005 (L hip) | 281 mm |
| Toe stand | 0.599 | 0.47 / 1.44 | 3.32 (L hip) | 0.009 (R collar) | 80 mm |

- The hip and groin triangles reach λ1 ≈ 9 and λ2 ≈ 0.002 in the dance clips. This is local folding of the skinned mesh, not a physically plausible skin state.
- Single-frame steps of 200–285 mm (relative to the pelvis, rotation included) are clip discontinuities. They are reported, not removed.

Under the garment (covered triangles, from the diagnostic), λ1 − 1 p95 at each clip's gated frame is:

| Walk | Jump | Squat | Spin | Dance step | Mandiya | Dance turn | Moonwalk | Pop hits | Pose point | Toe stand |
|---|---|---|---|---|---|---|---|---|---|---|
| 0.47 | 0.59 | 0.66 | 0.79 | 0.52 | 0.65 | 0.54 | 0.54 | 0.53 | 0.53 | 0.53 |

### 4.3 Crotch-midline skin weights (audited 2026-11-22)

The first pass (2026-11-21) reported 33 "asymmetric" midline vertices. A closer audit changes the interpretation. Reproduce with `tools/smpl_midline_audit.py` (read-only, numpy); the pinned values are in `test_smpl_surface_deformation`.

**Asset provenance.**
- **Source:** the vendored binaries are SMPL neutral, `basicModel_neutral_lbs_10_207_0_v1.0.0.pkl` per `metadata.json`. They were exported by ZD_ECN with the smplx loader (reference commit `1265df7`) and copied unchanged from ZD_ECN commit `e93f7b5` (`data/avatars/smpl/README.md`).
- **License:** the SMPL Model License (MPI-IS), which restricts use to non-commercial research unless separately licensed.
- **Checksums:** the SHA-256 of each binary is pinned in the test (for example `lbs_weights_f32.bin` = `95c92eeb…db02`, `v_template_f32.bin` = `5f4f94e4…f56d`).
- **No canonical comparison possible:** the original `.pkl` is not in the project or on this machine. It was not downloaded, because of the license.
- **Indirect evidence:** `metadata.json` records a sparse export at `sparse_threshold` 0.0 with `lbs_weights_nnz` = 27,560 = 6,890 × 4. The dense file also has exactly 4 non-zeros per vertex. So the 4-sparse weights are recorded at export with no thresholding, and are not a truncation introduced later.
- **In this repository:** the conversion is the file read plus the top-4 reduction, which is lossless (engine against raw: max difference 1.2e-7, dropped mass 6e-8). No index, ordering, scale or normalization defect was found:
  - every weight is finite and in [0, 1], and every row sums to 1 ± 5e-8;
  - influences are sorted and unique;
  - 6,890 vertices, 13,776 triangles, 24 joints, with the parents checked against the SMPL table.

**What the 33 vertices are.**
- **Self-mirrors:** all lie within 3.1 mm of the midline (y 0.709–0.802 m, just below the crotch at 0.807 m). The template is only mirror-symmetric to a median of 4.3 mm, so for these vertices the nearest reflected vertex is the vertex itself. The "mirror L1" then compares a vertex with its own swapped weights, which flags any vertex that is not 50/50. **This is a limitation of the mirror map at the midline, not evidence of bad weights.**
- **Coherent:** each has 4–6 of its 6 neighbours dominated by the same hip. All weights are hip, pelvis or spine1, plus traces of knee or ankle below 0.008.
- **Boundary shape:** the left/right boundary runs along the midline. The mean L_Hip − R_Hip weight is −0.64 at 5–10 mm right of the plane, +0.01 / −0.06 within ±5 mm, and +0.76 at 5–10 mm left. Inside ±5 mm the vertices **interleave** between the two hips (15 left- and 14 right-dominated on the right half; 22 and 20 on the left half). The boundary is jagged at vertex level, with a transition only about 10 mm wide.
- **Example:** vertex 4449 (x − cx = −3.1 mm, y 0.709) is weighted R_Hip 0.962, Pelvis 0.019, Spine1 0.013, L_Hip 0.006, and its 6 neighbours are all right-hip dominated.

| Vertex | x − cx (mm) | y (m) | L_Hip | R_Hip | Pelvis | Other |
|---|---|---|---|---|---|---|
| 936 | +2.38 | 0.751 | 0.846 | 0.047 | 0.081 | Spine1 0.027 |
| 1359 | −0.07 | 0.740 | 0.913 | 0.027 | 0.053 | Spine1 0.006 |
| 1453 | +1.83 | 0.716 | 0.927 | 0.012 | 0.035 | Spine1 0.026 |
| 1514 | +0.40 | 0.801 | 0.565 | 0.266 | 0.163 | L_Ankle 0.006 |
| 4420 | −1.08 | 0.752 | 0.049 | 0.850 | 0.082 | Spine1 0.019 |
| 4449 | −3.09 | 0.709 | 0.006 | 0.962 | 0.019 | Spine1 0.013 |
| 4834 | +2.52 | 0.756 | 0.035 | 0.904 | 0.060 | Spine1 0.002 |
| 5005 | +0.51 | 0.802 | 0.282 | 0.548 | 0.164 | L_Ankle 0.005 |

The full 33-row table is printed by the tool. All rows sum to 1.000000, and the conversion delta against the raw file is ≤ 1.2e-7.

**Deformation.** Independent numpy SMPL (pose correctives + LBS), reference = bind pose:

| Pose | Max λ1 (where) | Triangles λ1 > 2 | Turned over |
|---|---|---|---|
| Left hip flexion 60° | 7.13 (midline triangle) | 17 | 9 |
| Right hip flexion 60° | 5.97 (midline) | 21 | 3 |
| Both hips 60° | 2.81 | 5 | 2 |
| Left hip 90° + knee 90° | 12.0 (midline) | 30 | 37 |
| Left knee 90° / right knee 90° | 2.64 / 3.10 | 2 | 2 |
| Pelvis yaw 30° (root) | 1.00 | 0 | 0 |

"Turned over" means the normal reverses relative to the rest normal carried by the triangle's blended rotation.

- **Mirror check:** off the 6 mm band, mirrored single-leg poses agree to ≤ 4.6 mm, or ≤ 18 mm with the knee bent and the fitting abduction, at the outer hip and feet, where the template's own mismatch is amplified by the lever arm. Inside the band the "excess" reaches 116–143 mm, because the band's vertices are compared with themselves.
- **Weight experiment (in memory only, not adopted):** replacing the strip's hip weights (|x − cx| < 6 mm, 79 vertices) by their mean **lowers the peak** (7.1 → 4.1; 12.0 → 5.3) but **spreads the shear**:
  - triangles with λ1 > 2 rise 17 → 39 and 30 → 56;
  - the p95 on the midline triangles rises 0.69 → 1.73;
  - bilateral flexion is unchanged.
  - Naive symmetrisation is not an improvement.

**Conclusion.** The midline weights are an **asset property**: coherent, normalised, recorded at export, and passed unchanged through this repository.
- In **asymmetric** leg poses (stride, single leg), the jagged boundary concentrates shear in the few triangles that straddle it. That is the groin-crease extreme (λ1 up to 7–12, with triangles turning over) and the gusset contact region.
- Symmetric flexion is not affected.
- Whether the canonical SMPL file has the same values **cannot be verified here (unverified against the canonical asset)**. Nothing indicates a conversion defect, and the weights were not modified.

## 5. Close-fit pose envelope (static, BoxerBriefs)

`diagnostic_boxer_briefs_motion_strain envelope=1 crossfade=2 holdSeconds=3 returnSeconds=2`. Each pose:
1. starts from the registered fitted garment (fingerprint `40462b5dfd4e413a`) and the Accurate settings (8 substeps, 6 iterations, corrected friction reference);
2. crossfades from the fitting pose to the target over 2 s, and holds for 3 s;
3. crossfades back to the fitting pose over 2 s, and settles for 3 s.

The table shows values at the end of the hold; "max" is the maximum over the pose phase. Commanded local angles are in `envelope.csv`. The controls behave as expected: the fit pose gives 9.3%, the same pose translated 0.2 m gives 8.7%, and both have zero body surface strain.

| Pose (commanded) | Cloth p95 | Max | Front / back / gusset / band / hem L / R p95 | Thigh band p95 | Penetrating max | Seam gap max | Residual RMS | Body λ1 − 1 p50 / p95 | Measured flexion L/R, knee | After return |
|---|---|---|---|---|---|---|---|---|---|---|
| Fit pose (control) | 0.093 | 0.097 | .08/.09/.09/.08/.08/.14 | .10 | 0 | 0.1 mm | .054 | 0 / 0 | −14/−16, 9 | 0.095 |
| Translated 0.2 m (control) | 0.087 | 0.097 | .08/.09/.09/.08/.10/.07 | .09 | 0 | 0.1 | .051 | 0 / 0 | same | 0.090 |
| Bind legs (no abduction) | 0.127 | 0.132 | .12/.11/**.48**/.09/.15/.17 | .20 | **2.2%** | 1.5 | .077 | .02 / .13 | −14/−15, 9 | 0.095 |
| Hip flexion 15 | 0.137 | 0.139 | .13/.14/.09/.11/.19/.18 | .17 | 0 | 0.4 | .070 | .02 / .13 | 2/0, 9 | 0.091 |
| Hip flexion 30 | 0.166 | 0.167 | .14/.17/.13/.14/.23/.23 | .20 | 0 | 0.9 | .084 | .05 / .24 | 17/16, 9 | 0.093 |
| Hip flexion 45 | **0.203** | 0.204 | .18/.21/.23/.17/.25/.21 | .25 | 0 | 0.8 | .101 | .08 / .34 | 33/32, 9 | 0.093 |
| Hip flexion 60 | 0.217 | 0.223 | .18/.22/**.41**/.18/.25/.27 | .26 | 0 | 0.8 | .116 | .11 / .44 | 48/47, 9 | 0.090 |
| Hip flexion 90 | 0.299 | 0.300 | .29/.28/.35/.27/.36/.35 | .34 | 0.4% | 0.4 | .159 | .16 / .62 | 77/76, 9 | 0.104 |
| Knee flexion 30 | 0.099 | 0.105 | .09/.09/.11/.09/.13/.14 | .11 | 0 | 0.4 | .056 | .02 / .06 | −14/−16, 36 | 0.093 |
| Knee flexion 60 | 0.101 | 0.106 | .10/.10/.10/.09/.08/.13 | .12 | 0 | 0.1 | .056 | .04 / .14 | −14/−16, 66 | 0.092 |
| Knee flexion 90 | 0.111 | 0.120 | .11/.11/.11/.10/.12/.12 | .14 | 0 | 0.4 | .060 | .08 / .22 | −14/−16, 96 | 0.094 |
| Hip 17 / knee 58 | 0.160 | 0.162 | .14/.16/.10/.11/.24/.26 | .19 | 0 | 0.7 | .079 | .06 / .20 | 4/2, 64 | 0.088 |
| Hip 45 / knee 90 | 0.214 | 0.218 | .19/.21/**.40**/.19/.28/.28 | .26 | 0 | 2.1 | .110 | .14 / .41 | 33/32, 96 | 0.093 |
| Squat: hip 90 / knee 110 | **0.371** | 0.378 | .45/.29/.46/.30/.39/.43 | .45 | 0.55% | 0.8 | .183 | .23 / .66 | 77/76, 116 | **0.126** |
| Abduction 25 | 0.087 | 0.095 | .08/.09/.08/.07/.09/.12 | .09 | 0 | 1.3 | .051 | .01 / .07 | −14/−16, abd 31 | 0.094 |
| Abduction 35 | 0.115 | 0.119 | .12/.11/.12/.08/.15/.16 | .14 | 0 | 0.1 | .061 | .02 / .13 | abd 41 | 0.091 |
| Internal rotation 20 | 0.094 | 0.106 | .08/.10/.14/.09/.10/.10 | .11 | 0 | 0.2 | .052 | .03 / .16 | −12/−13 | 0.091 |
| External rotation 20 | 0.089 | 0.096 | .08/.09/.10/.09/.15/.12 | .10 | 0 | 0.9 | .053 | .03 / .23 | −16/−18 | 0.089 |
| Pelvic tilt anterior 15 | 0.126 | 0.129 | .11/.14/.10/.11/.15/.14 | .14 | 0 | 0.8 | .069 | .03 / .16 | 1/−1 | 0.092 |
| Pelvic tilt posterior 15 | 0.106 | 0.109 | .11/.09/.10/.08/.15/.16 | .12 | 0 | 0.1 | .061 | .02 / .13 | −29/−31 | 0.087 |
| Pelvic yaw 20 | 0.110 | 0.118 | .11/.11/.12/.09/.09/.14 | .13 | 0 | 0.1 | .062 | .04 / .19 | −7/−23 | 0.093 |
| Stride L30 / R−15 | 0.159 | 0.160 | .16/.15/.21/.12/.22/.18 | .18 | 0 | 1.3 | .080 | .04 / .22 | 17/−31, 17 | 0.089 |
| Stride L60 / R−20 | 0.181 | 0.186 | .20/.17/.26/.14/.30/.17 | .24 | 0 | 1.6 | .104 | .07 / .37 | 48/−37, 36 | 0.106 |
| Single leg L90 / knee 90 | 0.231 | 0.233 | .25/.22/**.45**/.19/.37/.20 | .24 | 0.18% | 1.8 | .132 | .10 / .44 | 77/−16, 96 | 0.086 |

Findings:
1. **The static envelope crosses the 20% gate at about 45° commanded hip flexion** (about 32° in the pelvis frame), reached slowly and settled.
   - Knee flexion alone (up to 96°) stays at or below 11%.
   - Abduction up to 41°, thigh rotation ±20°, pelvic tilt ±15° and pelvic yaw 20° stay at or below 13%.
   - So the BoxerBriefs strain is governed by **hip flexion** and by combinations that include it.
2. Cloth p95 tracks the body surface deformation under the garment: body λ1 − 1 p95 of 0.24 / 0.34 / 0.44 / 0.62 gives cloth p95 of 0.17 / 0.20 / 0.22 / 0.30. **The cloth stretches about half as much as the skinned skin.** It slides partly, but cannot avoid the skin's growth.
3. **The gusset is the outlier:**
   - 48% in the bind-legs pose (the inner thighs touch, the reason for the 14° fitting abduction);
   - 40–45% in the hip-60, hip/knee and single-leg poses.
   - It sits on the jagged left/right weight boundary at the crotch midline (section 4.3).
4. **Return (hysteresis):** after the slow return and 3 s of settling, most poses come back to the control value (8.6–9.5%). The deepest poses do not:
   - squat 12.6% (fitted-relative 11.3%);
   - hip 90° 10.4%;
   - stride 60 10.6%.
   - Near-stick friction leaves part of the deformation in place: the cloth does not slide back.
5. Penetration appears only where the body itself closes up (bind legs 2.2%, squat 0.55%). The seam gap stays at or below 2.1 mm everywhere.
6. The XPBD residual grows with pose severity (0.05 → 0.18), consistent with the iteration sensitivity in section 14.6.

## 6. Dynamic versus quasi-static

Accurate settings with the corrected friction reference. For each clip:
- **Dynamic:** the registered run, reproduced exactly by the diagnostic.
- **Slow static:** the clip pose at time T, reached over a 2 s crossfade from the fitting pose, held for 3 s, then returned to the fitting pose over 2 s and settled for 3 s.
- **Hold:** the clip played to T and frozen, settled for 3 s, then returned the same way.

T is the section 14 worst time. Caveat: the hold freezes the clip at clip time T + 0.5 s (the clip advances during the crossfade), while the static run uses clip time T, so the two poses coincide only where the body-surface strain matches (Spin).

| Clip | Dynamic p95 (body λ1−1 p95) | Slow static: end / max (body) | Hold: peak / after 3 s (body) | After return: static / hold (control 0.095) | Fitted-relative p95 after return: static / hold |
|---|---|---|---|---|---|
| Walk | 0.216 (0.47) | 0.172 / 0.178 (0.35) | 0.214 / 0.202 (0.47) | 0.091 / 0.105 | 0.052 / 0.070 |
| Jump | 0.253 (0.59) | 0.188 / 0.196 (0.39) | 0.253 / 0.226 (0.53) | 0.091 / 0.110 | 0.058 / 0.085 |
| Squat | 0.254 (0.66) | 0.215 / 0.216 (0.50) | 0.254 / 0.242 (0.66) | 0.106 / 0.091 | 0.089 / 0.062 |
| Spin | 0.257 (0.79) | 0.229 / 0.240 (0.80) | 0.257 / 0.246 (0.80) | 0.090 / 0.112 | 0.062 / 0.097 |
| Dance mandiya | 0.243 (0.65) | 0.164 / 0.178 (0.83) | 0.230 / 0.201 (0.68) | 0.092 / 0.093 | 0.056 / 0.060 |

Interpretation (per clip; one mechanism does not explain all of them):
- **Pose-induced (dominant).** At every gated frame the body surface under the garment is stretched by p95 0.47–0.79. In the static envelope the garment crosses 20% at a body surface p95 of about 0.34 (hip flexion 45°). Walk's dynamic 21.6% at body 0.47 matches the static envelope at a similar body deformation (hip 60°: 21.7% at 0.44).
- **Motion history.** At a matched pose (Spin, body 0.80): slow static 22.9% → dynamic then frozen and settled 24.6% → dynamic peak 25.7%. About 1.7 points come from the path (cloth carried along and held by near-stick friction) and about 1.1 from the transient. Mandiya reached slowly gives only 16.4% at a larger body deformation (0.83, a different pose and region), whereas the dynamic run reaches 24.3%. Mandiya is the most history-dependent clip.
- **Relaxation.** After freezing, the strain falls by 1.2–2.9 points over 3 s but does not return to the slow-static value.
- **Recovery.** After returning to the fitting pose, the slow-static runs recover to 9.0–9.2% (Squat 10.6%). The dynamic-then-hold runs keep 10.5–11.2% (Walk, Jump, Spin): **motion leaves residual strain** that 3 s of settling does not remove.
- **Collision-induced.** Penetration stays at or below 1.5% in every dynamic and quasi-static clip run (depth ≤ 7.9 mm, seam gap ≤ 5.9 mm). In the envelope, only the bind-legs pose (legs closed, below the fitting abduction) reaches 2.2%. Collision does not cause the stretch failure (section 14.6: without collision the stretch disappears but the cloth sinks into the body).
- **Solver-induced:** 2–7 points (section 14.6). **Material:** the stiffness has almost no effect (displacement-controlled).

## 7. Independent validation evidence

| Evidence category | Available in the project | What it would validate |
|---|---|---|
| Mathematical skinning tests | **Yes** (section 2, `test_character_rig`) | The implementation reproduces the SMPL equations. **Not** physical skin behaviour |
| Generic SMPL benchmarks or published SMPL fits | Not used | The generic model on its training subjects. Not the target avatar or the skin surface strain |
| Subject-specific 3D body scan (rest) | **No** | Avatar geometry: circumferences, rise, crotch shape |
| Posed scans (hip flexion 0 / 30 / 60 / 90°, squat, stride) | **No** | Surface deformation of the target body against the skinned avatar |
| Marker or strain-field measurement on skin (printed grid, DIC) | **No** | Skin principal stretches in the garment region |
| Circumferences at controlled poses (tape or scanner) | **No** | Pose-dependent girth changes at waist, hip, thigh and hem level |
| Literature skin-stretch values | Not used. A classic garment-design reference (Kirk & Ibrahim, 1966) could not be verified (title and values unconfirmed), so no values were taken from it | — |
| Visual comparison | Not used as validation | — |

**Classification: the avatar is geometrically and physically unvalidated for skin-deformation claims.**

**Acquisition plan.** This is a proposal; nothing has been procured or scheduled.

1. **Consent and privacy:**
   - written informed consent, covering scan retention, use and deletion;
   - de-identified storage (no faces; mesh cropped to the torso and thighs);
   - scans stay outside the public repository;
   - an ethics review if the organisation requires one.
2. **Subject:** a body matching the SMPL template proportions, or a subject-specific SMPL fit (`betas`) that is then used for the avatar.
3. **Rest scan:** ISO 20685-1:2018 3D-scanning protocol (verified current, confirmed 2024), with body dimensions against the ISO 7250-1 / ISO 8559-1 definitions. The ISO 8559-1 edition was not verified here.
4. **Posed scans:** the envelope poses of section 5, with joint angles recorded by goniometer or motion capture. Repeat each pose at least 3 times to quantify posture repeatability.
5. **Skin surface strain:** a washable marker grid (for example 2 cm) over the garment region. Photogrammetry or DIC at rest and in each pose gives principal stretches computed with the same `F = Ds D0⁻¹` definition, so the comparison with section 4 is direct.
6. **Comparison:** per region (pelvis, inner thigh, front thigh, seat, groin), the measured against the skinned principal stretch at matched joint angles. Acceptance criteria are set before the comparison, and the avatar is not tuned to the garment result.

## 8. Classification (avatar)

| Item | Classification |
|---|---|
| Avatar deformation software (SMPL equations, weights, FK, correctives, rigid invariance, symmetry) | **SOFTWARE_IMPLEMENTATION_VERIFIED** |
| Avatar geometry (body shape against a real subject) | **AVATAR_DEFORMATION_VALIDATION_PENDING**: no subject data |
| Avatar surface deformation (against measured skin) | **AVATAR_DEFORMATION_VALIDATION_PENDING**: unvalidated; the extreme groin-crease values (λ1 up to 9) are mesh folding |
