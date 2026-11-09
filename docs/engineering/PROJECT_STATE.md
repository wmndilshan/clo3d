# Project State (2026-11-08)

The central technical state of CLO3D Atelier. Engineering rules are in [`AGENTS.md`](../../AGENTS.md); the documentation map is in [`docs/README.md`](../README.md).

## 1. Build and test status
| | Result | Evidence |
|---|---|---|
| Last confirmed full suite | **42/42 passed** (2026-11-05, saree milestone), `ctest --test-dir build -E test_backend_client_live_server --timeout 6000 -j 3`, rc = 0, 3390 s | `SAREE_FINAL_IMPLEMENTATION_REPORT.md` |
| Generalized-draping changes (2026-11-06) | 47 tests registered (5 new). Full run: configure rc = 0, build rc = 0, **CTest rc = 8: 45/46 passed; `test_layered_outfit` failed** (fixed 2026-11-07) | `REPOSITORY_CLEANUP_REPORT.md` §13 |
| Saree-collision / contact phase (2026-11-07) | 49 tests registered (2 new). Full run: configure rc = 0, build rc = 0, **CTest rc = 8: 47/48 passed; `test_saree_kandyan_motion_cloth` failed** on an unnamed depth exceedance (waiver struct fixed; **rerun passed, rc = 0, 2,850 s**, so 48/48 pass) | `PHASE_FINAL_VALIDATION.md` |
| School uniform phase (2026-11-07) | 5 new tests. **`test_school_uniform_motion_cloth` fails** on Accurate Jump, Spin, Dance mandiya (tie crossing over its 10% ceiling) and Moonwalk (waist gap 17.76 mm against 15 mm); the other 4 uniform tests pass. The bodice also rolls up to the neck in Dance mandiya, which no gated metric detects (`SCHOOL_UNIFORM_IMPLEMENTATION_REPORT.md`). No full suite run on the final source; the last build relinked only the uniform tests and the desktop. |
| School uniform motion reliability (2026-11-08) | 56 tests registered (3 new: `test_arm_cloth_intersection`, `test_arm_side_rule`, `test_school_uniform_rollup`). **Full run on the final source, `-E test_backend_client_live_server -j 3`: CTest rc = 8, 54/56 passed, 5,793 s.** Failed: `test_school_uniform_motion_cloth` (9 Accurate clips over the 15 mm depth limit, and Spin's tie crossing over its 10% ceiling) and `test_school_uniform_rollup` (Spin waist rise 131.6 mm over its 100 mm guard). All other tests passed | `SCHOOL_UNIFORM_IMPLEMENTATION_REPORT.md` |
| School uniform collision architecture (2026-11-08, second phase) | 57 tests registered (1 new: `test_body_collision_contacts`). **Full run on the final source, same flags: CTest rc = 8, 56/57 passed, 5,620 s.** Failed: `test_school_uniform_motion_cloth`, only Accurate Toe stand (1 tie particle of 42 crossing, 2.4%, not waived). `test_school_uniform_rollup` passes. All saree, blouse, tee, skirt, jeans, shorts, GPU and desktop tests pass | `SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md` |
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

- **School uniform** (second phase, `SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md`): exterior-hull collision with side-keeping projection. Cloth inside the body is at most 8.8 mm; there is no roll-up (Mandiya 34.4 mm); Spin's winding (a friction-reference defect) is fixed (43.0 mm). Remaining: Toe stand fails the 2% tie crossing (1 of 42) and no clip meets that limit; hands pass into the skirt (triangle response built but off: slow, and it opens seams); the kinematic tie knot crosses the neck surface; the tie flies over the face in Jump (in front, not through); the Accurate step is about 1.4x slower.
- **Body friction reference (all other garments):** on the first substep of every frame, friction measures the body's motion against the end-of-frame pose and drags contact cloth backwards (`SCHOOL_UNIFORM_SPIN_ROOT_CAUSE.md`). Fixed opt-in (`ClothSimSettings::bodyFrictionSubstepReference`) for the school uniform only.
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
7. School uniform: the cause of the tie crossings under the exterior collision (Toe stand); hand contacts that survive the hand-in-thigh pinch at an acceptable cost; a knot that does not cross the neck.
8. Enable the substep friction reference for the other garments, one by one, with their regression runs; evaluate the exterior hull for the blouse and saree.

## 6. Verification state
- **Full CTest run (2026-11-08, second phase, final source):** rc = 8, 56/57 passed, 5,620 s. The one failure is listed in §1.
- **Full CTest run (2026-11-08, same flags, first-phase source):** rc = 8, 54/56 passed, 5,793 s. The two school uniform failures are listed in §1.
- **Full CTest run (2026-11-06, `-E test_backend_client_live_server --timeout 6000 -j 3`):** rc = 8, 45/46 passed, 3,579 s. Only `test_layered_outfit` failed (§4). Both saree motion tests passed with the 2026-11-06 waivers.
- **After the repository cleanup:** configure and build rc = 0 (no recompilation) and the desktop smoke test passed.
- **Not yet written:** `PHASE_FINAL_IMPLEMENTATION_REPORT.md`, the generalized-draping phase report.
