# Project State (2026-11-09)

The central technical state of CLO3D Atelier. Engineering rules are in [`AGENTS.md`](../../AGENTS.md); the documentation map is in [`docs/README.md`](../README.md).

## 1. Build and test status
| | Result | Evidence |
|---|---|---|
| Shared solver regression attribution (2026-11-22, latest) | The five motion failures of the previous full run (shorts, boxer shorts, briefs, saree Nivi, saree Kandyan) are CONFIRMED_REGRESSION_FROM_UNCOMMITTED_CHANGE. Clean HEAD 557dac1, built outside the repository, passes all five and reproduces every documented waiver value exactly. A four-switch attribution replica isolates three rounding-changing refactors that had been described as exact: self-collision cell rule and cached cell (`XPBDClothSolver.h`), reciprocal-form analytic bending, and linear distance compliance `1/(1/x)` (`XPBDConstraints.h`). The seam re-projection mask change is exact. All three were made bit-exact again, keeping their performance structure. New `test_optimised_paths_bitwise_match_reference` in test_xpbd_cloth fails on the old code. The 14 November baseline is not recoverable. No waiver was stale; no threshold, waiver, material or setting was changed. All five garments are bit-identical to HEAD. Boxer briefs: fit p95 9.29%, fingerprints unchanged, motion still fails 11/11 on stretch (0.211–0.246). **Full suite: 121 of 122 passed, 1 failed (test_boxer_briefs_motion_cloth, expected), 1 disabled; 9,225 s.** | `SHARED_SOLVER_REGRESSION_ATTRIBUTION.md`, `BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md` section 16 |
| Importer data-integrity closure + full regression (2026-11-22, later) | Replicate key adds lot, conditioning, method edition and preload (unknown never pooled with known: INSUFFICIENT_METADATA); optional instrument-uncertainty columns with first-order propagation, kept separate from sd/CI (unavailable when not supplied); physical importer rewritten (AREAL_MASS, COURSE/WALE_COUNT, friction force/normal load, no invented counterface; per-group specimen-mean aggregation; bending/shear have no schema and are not aggregated); binding row diagnostics; no default width/gauge/speed/target. New test test_fabric_measurement_aggregation (123 registered). **Full suite, 120 of 122 run in one pass plus the 3 importer tests separately: 113 + 3 passed, 6 failed, 1 disabled (test_backend_client_live_server).** Failures: test_boxer_briefs_motion_cloth (expected, 11 stretch rows unchanged) and five motion tests with marginal exceedances, test_shorts (Squat 0.203, Dance step 0.200+), test_boxer_shorts (Spin penetrating 2.34%), test_briefs (Dance turn 0.202), test_saree_nivi (Squat, Spin, Dance turn), test_saree_kandyan (Dance mandiya depth 16.2 mm); pre-existing in the working tree (uncommitted solver/collider/GarmentSimulation changes dated 2026-11-19/20, after the 2026-11-14 baseline in which they passed), not caused by this work; not fixed. | `CLOSE_FIT_KNIT_CHARACTERIZATION_AND_INTEGRATION.md` §4.2 |
| SMPL asset integrity + importer production readiness (2026-11-22) | SMPL crotch-midline weights audited: the 33 flagged vertices are self-mirrors within 3.1 mm of the plane (a mirror-map limitation); their weights are coherent, normalised and recorded 4-sparse at export (metadata nnz 27,560). This is an asset property, unverified against the canonical .pkl (not available; not downloaded, licence). It is a jagged L/R boundary that concentrates shear in single-leg poses; an in-memory symmetrisation spreads the shear rather than removing it, so it was not adopted. Asset SHA-256 fingerprint and per-vertex weight integrity are now tested; `tools/smpl_midline_audit.py` added. Importer: cyclic/tensile series keyed by material/specimen/test with row accounting; replicate aggregation (n, mean, sd, CV, t-CI for n≥3; no concatenation; incompatible groups kept apart); missing test method → UNSPECIFIED; SHA-256 (`core/Sha256.h`, FIPS vectors) of the parsed CSV bytes and of the raw files against their declared digests (mismatch = error; only a match can verify); elastic-binding cross-material copy fixed; non-production readiness report. No production material loader. | `SMPL_AVATAR_DEFORMATION_VALIDATION.md` §4.3, `CLOSE_FIT_KNIT_CHARACTERIZATION_AND_INTEGRATION.md` §4.1 |
| SMPL avatar deformation + close-fit knit characterization (2026-11-21, later) | Avatar deformation software verified, no defect (SMPL equations; top-4 weights lossless; root rigid to 0.49 µm; mirror-symmetric where the asset is). Asset finding: 33 crotch-midline vertices weighted to one hip (gusset region). New tangent-space surface strain (`avatar/SurfaceDeformation.h`): skin under the garment λ1−1 p95 0.47–0.79 at the gated frames. Static pose envelope (24 poses): 20% crossed at ~45° hip flexion; deep poses leave 10.4–12.6% after return. Four `FabricCsvImporter` defects fixed (cycle numbers, material routing, result state, verification gate). Standards verified (EN 14704-1/-3 superseded by EN ISO 20932-1/-3; woven-only ISO 3801 / ISO 7211-2 replaced by EN 12127 / EN 14971). New tests `test_smpl_surface_deformation`, `test_fabric_csv_import_integrity` (122 registered). Avatar validation and knit calibration pending; no measurements exist. | `SMPL_AVATAR_DEFORMATION_VALIDATION.md`, `CLOSE_FIT_KNIT_CHARACTERIZATION_AND_INTEGRATION.md`, `BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md` section 15 |
| Boxer briefs dynamic fit investigation (2026-11-21) | Motion strain localised per panel, region, edge and frame (new `diagnostic_boxer_briefs_motion_strain`). One defect fixed for boxer briefs: the legacy body friction reference (`bodyFrictionSubstepReference` now true; rollout rule met). Spin penetrating 3.6% → 1.5%, seam gap 15.9 → 3.3 mm; Accurate stretch p95 now 21.6–25.7%, so `test_boxer_briefs_motion_cloth` still fails all 11 clips, on stretch only. Cause of the remaining stretch: avatar skin deformation in flexed poses (body surface p95 21–41%) carried by near-stick contact; the clips' start stance alone reaches 20.0–20.7%; stiffness is not the lever; no metric defect. New regression assertion in `test_boxer_briefs_garment` (friction lag 1.9 vs 5.7 mm). Focused CTest 13/13 passed (2,081 s); fit p95 9.38%, fingerprints unchanged; full suite not run. Classification: PHYSICAL_GARMENT_CALIBRATION_PENDING. | `BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md` section 14 |
| Accessories desktop integration & stabilization (2026-11-14) | 119 tests registered (20 accessories). Full baseline run: 115 passed, 1 failed (`test_boxer_briefs_motion_cloth`, `0xc0000409`, strict stretch limits), 1 disabled (`test_backend_client_live_server`), 0 timeouts, 8,614 s. Accessories suite: **20/20 passed (174.43 s)**. Native desktop Accessories Studio tab added. Transparent parts deferred to avoid opaque rendering. Cap temple channel verified (0.00 mm default, 7.45 mm constrained). All 5 lower garment fingerprints unchanged. | `FULL_SYSTEM_BUG_FIX_REPORT.md`, `ACCESSORIES_VALIDATION.md` |
| Last confirmed full suite | **42/42 passed** (2026-11-05, saree milestone), `ctest --test-dir build -E test_backend_client_live_server --timeout 6000 -j 3`, rc = 0, 3390 s | `SAREE_FINAL_IMPLEMENTATION_REPORT.md` |
| Generalized-draping changes (2026-11-06) | 47 tests registered (5 new). Full run: configure rc = 0, build rc = 0, **CTest rc = 8: 45/46 passed; `test_layered_outfit` failed** (fixed 2026-11-07) | `REPOSITORY_CLEANUP_REPORT.md` §13 |
| Saree-collision / contact phase (2026-11-07) | 49 tests registered (2 new). Full run: configure rc = 0, build rc = 0, **CTest rc = 8: 47/48 passed; `test_saree_kandyan_motion_cloth` failed** on an unnamed depth exceedance (waiver struct fixed; **rerun passed, rc = 0, 2,850 s**, so 48/48 pass) | `PHASE_FINAL_VALIDATION.md` |
| School uniform phase (2026-11-07) | 5 new tests. **`test_school_uniform_motion_cloth` fails** on Accurate Jump, Spin, Dance mandiya (tie crossing over its 10% ceiling) and Moonwalk (waist gap 17.76 mm against 15 mm); the other 4 uniform tests pass. The bodice also rolls up to the neck in Dance mandiya, which no gated metric detects (`SCHOOL_UNIFORM_IMPLEMENTATION_REPORT.md`). No full suite run on the final source; the last build relinked only the uniform tests and the desktop. |
| School uniform motion reliability (2026-11-08) | 56 tests registered (3 new: `test_arm_cloth_intersection`, `test_arm_side_rule`, `test_school_uniform_rollup`). **Full run on the final source, `-E test_backend_client_live_server -j 3`: CTest rc = 8, 54/56 passed, 5,793 s.** Failed: `test_school_uniform_motion_cloth` (9 Accurate clips over the 15 mm depth limit, and Spin's tie crossing over its 10% ceiling) and `test_school_uniform_rollup` (Spin waist rise 131.6 mm over its 100 mm guard). All other tests passed | `SCHOOL_UNIFORM_IMPLEMENTATION_REPORT.md` |
| School uniform collision architecture (2026-11-08, second phase) | 57 tests registered (1 new: `test_body_collision_contacts`). **Full run on the final source, same flags: CTest rc = 8, 56/57 passed, 5,620 s.** Failed: `test_school_uniform_motion_cloth`, only Accurate Toe stand (1 tie particle of 42 crossing, 2.4%, not waived). `test_school_uniform_rollup` passes. All saree, blouse, tee, skirt, jeans, shorts, GPU and desktop tests pass | `SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md` |
| Boxer briefs (2026-11-12, latest) | Trouser-style construction with a diamond crotch gusset (8 panels, 23 seams) and, since 2026-11-12, a boxer-briefs-only centre waist extension (1.5 / 2.5 cm). The trouser block's centre path was 5.5% short of the body's crotch length. `test_boxer_briefs_garment` **passes**: fitted p95 9.29% (9.29–9.40% across processing orders, meshes and fit length), gate 10%, no waiver. New default fingerprint `40462b5dfd4e413a`; the previous construction is still checked (`c47af73500963583`). **Fit-approved.** `test_boxer_briefs_motion_cloth` **fails**: stretch p95 21.6–28.0% in every Accurate clip, and Spin's penetrating fraction is 3.6%. Motion-tested, not motion-validated. The motion failure investigation (2026-11-12) traced the stretch to the clips' common bent-knee first-frame stance (static p95 18.9-20.3%), not the crossfade or the fitting pose; narrower fitting poses fail the fit gate; Spin's penetration is the front-left panel in the left groin crease. Stopped; a material-model investigation is proposed. Earlier experiments (hexagon gusset, crotch curves, sizing, gusset width) are kept and documented. Focused CTest on this state: test_trouser_garments, test_boxer_briefs_garment, test_briefs_garment and desktop_smoke pass; briefs (e6f4518c261e93ce), jeans, shorts and boxer shorts fingerprints unchanged. The full suite has not been run on this state. | `BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md` |
| Integrated baseline (2026-11-11) | 97 tests. **Fresh `build-main-integrated`, HEAD `b3732fc` + `main.cpp` fix + footwear reliability round (ported, uncommitted): 96/96 passed, 11,423 s.** Loafer passes after the coverage correction; 36 newly exposed pump outside-depth failures named | `POST_MERGE_BASELINE_2026-11-11.md` (dated section) |
| Post-merge baseline (2026-11-11) | 92 tests (29 footwear). **Fresh build `build-main-post-merge`: HEAD `b3732fc` did not compile (two `main.cpp` conflict-resolution defects, fixed, uncommitted); with the fix, `-E test_backend_client_live_server -j 3`: 91/91 passed, 8,773 s.** Main carries footwear as of `a55659c`; the later footwear reliability round (integration workspace, 91/91 there) is not on main | `POST_MERGE_BASELINE_2026-11-11.md` |
| Briefs (2026-11-10) | 63 tests (3 new: `test_briefs_garment`, `test_motion_metrics`, `test_briefs_motion_cloth`). **`build-garment-expansion`, source = `5b73f1b`: 62/62 passed, 5,697 s.** Briefs: Accurate 10/11 strict (Spin fraction waived), Interactive 6/11 | `BRIEFS_IMPLEMENTATION_AND_VALIDATION.md` |
| Reliability follow-up (2026-11-10) | 60 tests. **Same clean build, `-E test_backend_client_live_server -j 3`: 59/59 passed, 6,513 s.** Added the reported fitted-state stretch metric. Root causes recorded, no fix: the boxer Mandiya stretch is motion-induced and shared with the denim shorts' trouser block; the uniform's Interactive Pose point gap is a one-frame armpit pinch at the end of the crossfade. Briefs not started | `GARMENT_LIBRARY_UNDERWEAR.md`, `SCHOOL_UNIFORM_RELIABILITY_FINAL.md`, `GARMENT_LIBRARY_VALIDATION.md` |
| Uniform reliability + garment library start (2026-11-10, later) | 60 tests (2 new: `test_boxer_shorts_motion_cloth`, `test_school_uniform_tie_clip_jump`). **Clean build `build-garment-expansion`, `-E test_backend_client_live_server -j 3`: 59/59 passed, 6,265 s.** School uniform Accurate: 11/11 strict, no tie waivers. Interactive Pose point: one-frame 18.4 mm sleeve seam gap (reported). Boxer shorts: 10/11 strict, Dance mandiya stretch waived | `SCHOOL_UNIFORM_RELIABILITY_FINAL.md`, `GARMENT_LIBRARY_VALIDATION.md` |
| School uniform final reliability (2026-11-10) | 57 tests. **Clean build `build-school-uniform-final`, full run `-E test_backend_client_live_server`: 57/57 passed, 15,106 s.** `test_school_uniform_motion_cloth` (22 runs, 0 failures), `test_school_uniform_rollup` and `desktop_smoke` pass. Tie: 8 of 11 Accurate clips strict; Jump, Spin, Dance mandiya within only under the waiver | `SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md`, `SCHOOL_UNIFORM_FINAL_TIE_RELIABILITY.md` |
| School uniform tie fixes + friction rollout (2026-11-09) | 57 tests. **Full run on the final source, same flags: CTest rc = 8, 56/57 passed, 5,996 s.** `test_school_uniform_motion_cloth` and `test_school_uniform_rollup` **pass**. The one failure, `test_school_uniform_rendering` (BAD_COMMAND), was a zero-filled executable left by an interrupted build; relinked from a fresh object and rerun alone, it passed. All other garments pass with the per-garment friction state | `SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md`, `GARMENT_BODY_FRICTION_ROLLOUT.md` |
| Live-server test | `test_backend_client_live_server` is registered `DISABLED` (needs a running backend) | `cpp/network/CMakeLists.txt` |

## 2. Capabilities
**Garments** (`GarmentKind`, `cpp/fitting/AvatarGarments.h`):
- fitted tee;
- set-in-sleeve tee;
- women's blouse;
- jeans;
- denim shorts;
- revised half-circle skirt;
- A-line skirt (reference);
- legacy pinned shell;
- saree blouse (classic, elbow, sleeveless, princess-seam);
- saree outfit (blouse + petticoat + continuous saree, optional dupatta or shawl).
- school uniform (white frock, gathered skirt, optional tie; not motion-ready, see §4).

All are sewn from real pattern pieces except the legacy shell, the saree and the accessories (unstitched textiles).

**Avatar:**
- SMPL neutral body from ZD_ECN.
- 24 joints with authored LBS weights.
- SMPL pose correctives (`posedirs_207_f16.bin`).
- Overlap-aware body collider.

**Motions:**
- 11 ZD_ECN clips: walk, jump, squat, spin, dance step, Dance mandiya, dance turn, moonwalk, pop hits, pose point, toe stand.
- Built-in procedural clips (Idle and others).
- BVH import.

**Cloth (CPU XPBD):**
- Stretch, bending and sewing constraints.
- Particle self-collision.
- Overlap-aware body collision with friction.
- Body attachments: classic and framed (exact local-frame offset).
- Kinematic cloth-to-cloth attachments; two-way point–triangle constraint (opt-in).
- Triangle layer collision: edges, vertices, continuous crossing test.
- Triangle self-collision (vertex–triangle and edge–edge; opt-in, off for the saree).
- Per-triangle materials.

**GPU XPBD:** compute shaders, parity-tested against the CPU solver. Used for the legacy shell only.

**Saree and draping:**
- Continuous 5 × 0.95 m fabric with UVs in metres.
- Nivi, Kandyan-inspired (project-defined approximation) and Custom drapes.
- Accordion pleats in motion; knife and box pleat geometry.
- Petticoat underlayer; tuck on the petticoat (Nivi) or the body (framed, Kandyan).
- Pallu pin on the body.
- Layered outfit (format v2) and legacy outfit (format v1).
- Dupatta and shawl from data-driven definitions.
- Background outfit build with progress and cancellation.

**Rendering:**
- Skin shader.
- Cloth shader with weave and sheen.
- Saree pattern engine (5 families, borders, pallu, zari).
- Per-layer materials.
- Pattern inspection and layer inspection.
- Render-only garment details.

## 3. Latest validation (Accurate, every frame)
Source: `GENERALIZED_DRAPING_VALIDATION.md`.
- **Saree, 16 primary cases (8 motions × 2 drapes):** **8 within every limit** with 12 constraint iterations (current source at 6 iterations: 4) (`PHASE_FINAL_VALIDATION.md`).
- **Exceedances now:** saree stretch p95 4, under-blouse 6 (original metric, unchanged), penetration depth 1 (Kandyan Spin 17.8 mm), tuck 0, blouse seam gap 0.
- **Waivers:** 8, each naming its metric in `cpp/fitting/tests/test_saree_motion_cloth.cpp`.
- **Under-blouse classification** (reported alongside, never subtracted): genuine crossings 0–1% of the saree, mostly at the skin-pinned pallu band; most counted particles lie outside the blouse surface where the blouse stands off the body (`UNDER_BLOUSE_CLASSIFICATION_ANALYSIS.md`).
- **Interactive quality (4 substeps):** within every limit in Idle only, for both drapes. Reported, not gated.
- **Dupatta:** within in Idle, Walk and Spin.
- **Shawl:** within in Idle and Walk; slides around the arms in Spin.
- **Other garments:** results in `ZDECN_MOTION_CLOTH_VALIDATION.md` and `MULTI_GARMENT_VALIDATION.md`; tests `test_*_motion_cloth`.

## 4. Known limitations (unresolved)
**Cloth physics**
- **Saree self-collision:** implemented but off by default. With 6 Gauss–Seidel iterations it raises stretch and under-blouse counts (`CONTINUOUS_CLOTH_SELF_COLLISION.md`).
- **Pleat stack:** about 14.3 cm thick after settling, thicker than legacy's 10.6 cm (`PLEAT_AND_PALLU_STABILITY.md`).
- **Speed spikes:** the 56–76 m/s peaks are petticoat and saree particles in body contact at the legs (body projection), not saree jitter (`SAREE_PHYSICS_REMAINING_FAILURES.md`).
- **Blouse stand-off:** 34% of blouse particles are more than 2 cm off the body (dart suppression is limited to 3 cm per side), which drives the under-blouse proximity count (`BLOUSE_COLLISION_GEOMETRY.md`).
- **Petticoat load:** the petticoat supports the tuck kinematically and does not carry the saree's weight (`PETTICOAT_AND_SAREE_TUCK.md`).
- **Under-blouse metric:** counts concentrate where the blouse bridges body concavities. The metric is unchanged (`SAREE_LAYER_COLLISION.md`).
- **Knife and box pleats:** motion behaviour not validated.
- **Contact-aware XPBD options** (in-iteration layer contacts, unilateral multipliers, friction, ordering) and **tethers** are implemented but off: measured not to improve the saree (`CONTACT_SOLVER_CONVERGENCE.md`).
- **One validated body:** synthetic proportions test pattern regeneration only.

- **School uniform, current** (`SCHOOL_UNIFORM_RELIABILITY_FINAL.md`, 2026-11-10, later):
  - Tie crossings are confirmed by the frock's winding number, and the tie/frock contact detect margin is 1.0. All 11 Accurate clips are strict, with no waivers.
  - Remaining: the standard tie rises over the face in Jump (13/231 frames). An optional tie clip removes it but has 1/42 crossings in Squat.
  - Hands still pass into the skirt; hand contacts are off.
  - Interactive Pose point: a one-frame 18.4 mm sleeve seam gap. Interactive Jump: 1 tie crossing.
- **Garment library** (`GARMENT_LIBRARY_IMPLEMENTATION_PLAN.md`): boxer shorts only. Other families are not started; single garments are not persisted.
- **Briefs (2026-11-10)** (`BRIEFS_IMPLEMENTATION_AND_VALIDATION.md`): implemented on a dedicated six-panel block with a crotch gusset; desktop-selectable. Accurate 10/11 strict (Spin penetration fraction waived), Interactive 6/11; not strictly motion-validated, not calibrated, not persisted. A negative-ease knit cannot be represented with the current presets: the briefs carry small positive hip ease.
- **School uniform, previous phase** (`SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md`, 2026-11-10): the motion test passes in a clean build.
  - Hands pass into the skirt: 2-162 frames per Accurate clip. The triangle response is built but off, at 3x cost with seams over 15 mm in 3 clips. The 76 frames with the hand sunk in the thigh are infeasible (`SCHOOL_UNIFORM_HAND_SKIRT_FINAL_ANALYSIS.md`).
  - The 2% tie limit is met on 8 of 11 Accurate clips. Jump (1 of 42) and Dance mandiya (2) are genuine one-frame crossings; Spin (1) is a parity artifact at the open hem. All three are within only under their waivers.
  - Interactive: no tie crossing and no knot x neck.
  - The tie flies up in front of the collar in Jump, without passing through the face.
- **Body friction reference:** the legacy reference drags contact cloth backwards on the first substep of each frame (`SCHOOL_UNIFORM_SPIN_ROOT_CAUSE.md`). The fix is enabled per garment only where its motion tests showed no regression: the school uniform and the grown-on tee. Set-in tee, both skirts, jeans, shorts, blouse and the saree outfit regressed and stay off (`GARMENT_BODY_FRICTION_ROLLOUT.md`).
- **SMPL self-intersection:** the arm sinks 18-52 mm into the torso in every clip; Dance mandiya's hand sinks 80 mm into the thigh (`SCHOOL_UNIFORM_UNIFIED_COLLISION_DESIGN.md`). The legacy overlap hull under-reports penetration there.
- **Clip discontinuities:** single-frame pose jumps of up to 108 mm (Dance step) and 64 mm (Pose point).

**Performance and desktop**
- **Step time:** the saree outfit settles on the main thread (incremental, 30 ms per frame). Accurate steps cost about 370–550 ms per frame for the saree outfits and about 270 ms for legacy.
- **GPU path:** no GPU deforming-body collision; the GPU solver is used for the legacy shell only.

**Python backend**
- `langgraph` is unpinned (`>=0.2.0`) and there is no lockfile.

## 5. Recommended next work
1. Contact-aware solve (more iterations or a dedicated contact pass, plus layer friction), so saree self-collision can be enabled. This would also address the pleat stack thickness.
2. Under-blouse: blouse fit into body concavities, or a triangle-side metric as a documented, separate metric.
3. Two-way petticoat load path that is stable at large offsets.
4. Isolate the single-particle speed spikes (tuck boundary vs body projection).
5. Validate knife and box pleats under motion; pin the shawl more robustly.
6. Move the settle off the main thread.
7. School uniform: hand contacts at an acceptable cost and without seam gaps (hash reuse, contact caching); the remaining tie crossings in Jump and Dance mandiya, and a crossing test robust to the open hem (Spin).
8. Re-validate each garment on the corrected friction reference (review its waivers and settings), then enable it; evaluate the exterior hull for the blouse and saree.

## 6. Verification state
- **Full CTest run (2026-11-09, final source `b71701f`):** rc = 8, 56/57 passed, 5,996 s; the one failure (corrupt executable) passed when rebuilt and rerun alone.
- **Full CTest run (2026-11-08, second phase, final source):** rc = 8, 56/57 passed, 5,620 s. The one failure is listed in §1.
- **Full CTest run (2026-11-08, same flags, first-phase source):** rc = 8, 54/56 passed, 5,793 s. The two school uniform failures are listed in §1.
- **Full CTest run (2026-11-06, `-E test_backend_client_live_server --timeout 6000 -j 3`):** rc = 8, 45/46 passed, 3,579 s. Only `test_layered_outfit` failed (§4). Both saree motion tests passed with the 2026-11-06 waivers.
- **After the repository cleanup:** configure and build rc = 0 (no recompilation) and the desktop smoke test passed.
- **Not yet written:** `PHASE_FINAL_IMPLEMENTATION_REPORT.md`, the generalized-draping phase report.
