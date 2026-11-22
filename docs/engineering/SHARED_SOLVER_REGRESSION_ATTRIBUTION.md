# Shared solver regression attribution (2026-11-22)

## 1. Summary

The full regression run of 2026-11-22 had five garment motion failures beyond the known boxer briefs stretch failure: shorts, boxer shorts, briefs, saree Nivi and saree Kandyan. All five are caused by three performance refactors in the uncommitted shared-solver changes. Their comments said they preserved results exactly ("identical arithmetic", "preserves exact pair eligibility"), but they changed floating-point rounding:

| Change | File, function | Rounding difference |
|---|---|---|
| Flat-hash self-collision | `XPBDClothSolver.h`, `resolveSelfCollisions` | Cell index computed as `p * (1/cell)` instead of `p / cell`. The visiting particle's cell is cached before the pass, instead of taken from its current (possibly already corrected) position. Squared-distance rejection is used instead of the distance. |
| Reciprocal-form analytic bending | `XPBDConstraints.h`, `solveBendingAnalytic` | Multiplication by `1/e²`, `1/|n|` and `(1/|n|)²` instead of division. The correction clamp uses the squared length. |
| Linear distance compliance | `XPBDConstraints.h`, `solveDistance` | Uses `1/(1/compliance)` instead of `compliance`. These differ for about 18% of float values (880 of 5,000 sampled). |

The garment motion tests are deterministic, but their pass/fail outcome is sensitive to rounding. Several gated rows sit within 0.01 of the 20% stretch limit, and individual penetration counts sit within a few particles of 2%. Each of the three changes, applied alone, moves every metric of every clip by up to about ±0.01 stretch and a few particles. Which rows fail differs from change to change.

**Correction.** The three paths were made exactly equivalent to their references again, and their performance structure was kept (flat open-addressing grid, adjacency hash table, warm-start support). The fourth candidate change (the post-collision seam re-projection mask in `GarmentSimulation.h`) was shown to be exactly result-preserving, so it was kept. A new regression test pins all three paths bit-for-bit to reference implementations.

**Result.** Shorts, boxer shorts and briefs now produce output bit-identical to the committed `HEAD` (557dac1) build, and all three pass. Saree Nivi and saree Kandyan are also bit-identical to HEAD and pass. The full suite now has one failure: the known boxer briefs stretch failure (section 5). No threshold, waiver, material, garment or solver setting was changed.

## 2. Reproduction (working tree before the correction)

Each test was run directly (`test_new_garment_motion_cloth.exe <garment>`, `test_saree_motion_cloth.exe <style>`) from `build-main-post-merge`, six in parallel. The failures and values match the earlier full-suite report exactly.

| Test | Failing rows (Accurate) | Value / limit |
|---|---|---|
| shorts | Squat, Dance step | stretch p95 0.203, 0.200+ / 0.20 |
| boxer shorts | Spin | penetrating 23/983 = 2.34% / 2% |
| briefs | Dance turn | stretch p95 0.202 / 0.20 |
| saree Nivi | Squat, Spin, Dance turn | tuck stretch p95 0.35, 0.58, 0.39 / 0.30 |
| saree Kandyan | Dance mandiya | depth 16.19 mm / 15 mm; blouse seam gap 16.06 mm / 15 mm |
| boxer briefs | all 11 | stretch p95 0.216–0.257 / 0.20 (known) |

**Determinism.** A second, separate build of the same working-tree source (`D:\clo3d-attrib`, no attribution switches) gives byte-identical metric lines for every row in both modes (timing fields excluded). The clean `HEAD` build reproduces every documented historical waiver value exactly:
- shorts: Spin 28/1121, Dance mandiya 26.0%;
- boxer shorts: Dance mandiya 22.8%;
- briefs: Spin 14/638, depth 4.2 mm;
- Nivi: under-blouse counts 73 / 155 / 112 / 134, Dance mandiya 21.5%;
- Kandyan: Jump 24.2% / 138, Spin depth 17.82 mm (22/5824), Dance mandiya 27.9% / 123, Dance turn 24.0%.

## 3. Baselines

| State | Source | Build | Result |
|---|---|---|---|
| A. Working tree (before correction) | `D:\clo3d` | `build-main-post-merge` | 5 failures plus boxer briefs (section 2) |
| B. Clean HEAD 557dac1 | `git archive 557dac1` into `D:\clo3d-baseline-557dac1\src` (outside the repository) | `D:\clo3d-baseline-557dac1\build` | shorts, boxer shorts, briefs, Nivi, Kandyan **pass**; boxer briefs fails |
| C. "14 November baseline" | Not a commit. HEAD is from 2026-11-12, and the 14 November run was of a working tree that no longer exists. No binary from that day survives (`build-main-post-merge` was relinked). | — | **Not recoverable.** Only its documented results (PROJECT_STATE) are available. |

Same compiler (`D:/mingw64` g++), RelWithDebInfo (`-O2 -g -DNDEBUG`), MinGW Makefiles, the same fetched dependency sources (`FETCHCONTENT_SOURCE_DIR_*` pointing at `build-main-post-merge/_deps`, fully disconnected), and the same tracked `data/` (SMPL asset unchanged).

**Differences between A and B for these tests.** The harness and test-file changes (`MotionClothHarness.h`, `test_new_garment_motion_cloth.cpp`) only add diagnostic options with defaults that leave behaviour unchanged. The boxer briefs builder changes affect only boxer briefs. That leaves the shared solver, constraint, collider and garment-simulation code.

## 4. Attribution experiment

A copy of the working tree (`D:\clo3d-attrib\src`, outside the repository) got four compile-time switches, each restoring the HEAD form of one change. Results for shorts, boxer shorts and briefs (all metrics, both modes):

| Variant | Equal to working tree? | Equal to HEAD? | Accurate failures |
|---|---|---|---|
| no switch | **bit-identical** | no | shorts Squat, Dance step; boxer shorts Spin; briefs Dance turn |
| all four | no | **bit-identical** | none |
| self-collision only | no | no | shorts Dance step |
| distance compliance only | no | no | shorts Squat; boxer shorts Spin |
| analytic bending only | no | no | boxer shorts Spin; briefs Dance turn |
| seam re-projection mask only | **bit-identical** | no | as the working tree (the change is exact) |

The sarees were run on the "all four" variant: Nivi and Kandyan are **bit-identical to HEAD** (settle line and every row).

**Interpretation.** No single change is "the" cause of a given row. Each one re-rolls the rounding of the whole trajectory, and rows that sit near a limit pass or fail accordingly. The systematic-looking increase in Nivi's tuck stretch (Walk 0.13 → 0.29, Spin 0.19 → 0.58) is also fully explained by these three changes: the "all four" build reproduces HEAD exactly. It shows how sensitive the tuck p95 (a small constraint population) is to the trajectory.

The other shared changes were reviewed and are exact or inactive for these garments:
- collider lazy part-tree refit, BVH traversal reordering and normal buffer reuse (exact);
- warm-starting (`warmStartFactor = 0` by default), adaptive iterations (`dualResidualTol = 0` by default), and the nonlinear and orthotropic paths (no tensile curves outside boxer briefs) (inactive);
- per-triangle orthotropic material blending (non-orthotropic materials keep the same compliance) (exact);
- adjacency-table cache (garment code only inserts, so the size check invalidates it) (exact).

## 5. Correction and regression test

- `XPBDClothSolver::resolveSelfCollisions`: cell rule `floor(p / cellSize)`; the visiting particle's cell is taken from its current position; distance test `glm::length(delta) >= minDist || < 1e-9`. Removed the now-unused `scPartCells_`. The flat grid, linked lists and adjacency table remain.
- `XPBDConstraintSolver::solveBendingAnalytic`: division forms and the length-based correction clamp, as in the separate `bendingGradient()` / `dihedralAngle()` path. The shared-vector reuse remains.
- `XPBDConstraintSolver::solveDistance`, linear branch: `compliance = c.compliance`.
- Comments corrected: the exactness claims are now true, and each comment records why exactness matters.

New `test_optimised_paths_bitwise_match_reference` in `test_xpbd_cloth`:
- self-collision on 20 folded, jittered 12×12 grids (with pinned particles, and particles within an ulp of cell boundaries) against an in-test copy of the original grid implementation, 3 passes each;
- analytic bending against the reference expressions over 2,000 random hinges (4 iterations each, some pinned);
- linear distance updates against the textbook XPBD update for 5,000 compliances, 880 of which do not round-trip through `1/(1/x)`.

All three comparisons are `memcmp` of positions and lambdas. The test **fails on the pre-correction code** (self-collision check; with self-collision reverted, the bending check fails next) and passes after the correction.

**After the correction** (`build-main-post-merge`):
- shorts, boxer shorts and briefs: every metric line bit-identical to HEAD; all three pass.
- Nivi and Kandyan: every SAREE line (settle and all rows, both modes; timing excluded) bit-identical to HEAD; both pass. So the kept seam re-projection mask change is exact for the sarees as well.
- No "within all limits now: remove it" notice anywhere in the suite.

**Full regression** (`ctest -j 3 --timeout 6000`, 9,225 s wall): 123 registered, 122 run, **121 passed, 1 failed** (`test_boxer_briefs_motion_cloth`, the known stretch failure; it exits 0xc0000409, which is how a failed `CLO3D_CHECK` abort shows up under CTest), 1 disabled (`test_backend_client_live_server`), no timeouts. `test_xpbd_cloth` (with the new test) passes in 76 s; `test_boxer_briefs_garment` passes.

## 6. Waivers

Waivers apply per row, only in Accurate mode, only to the named metric, and after the run's worst-frame aggregation. A waived value does not influence any other gate. With the correction, every waived row exceeds its limit with exactly its documented value. The "within all limits now: remove it" notices of the earlier report (shorts Spin, briefs Spin, Kandyan Spin) were artefacts of the rounding change, so **no waiver was stale and none was changed**. No waiver refers to a frame or a garment fingerprint. No duplicates were found.

## 7. Boxer briefs

The boxer briefs numbers in `BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md` sections 14–15 were measured on the working tree with the three rounding changes. After the correction (fingerprints `40462b5dfd4e413a` / `c47af73500963583` unchanged):
- **static fit:** p95 9.29% (was 9.38%), limit 10%, passes;
- **friction-reference assertion:** passes (moving slip mean corrected 2.04 mm against legacy 5.08 mm);
- **motion:** still fails all 11 clips on stretch (Accurate p95 0.211–0.246), and Spin also exceeds the penetration fraction (23/1090 = 2.11%; before the correction 16/1090).

The classification is unchanged: the stretch failure is not a numerical defect (section 14). These values show the same rounding sensitivity as the other garments.

## 8. Remaining risks

- **Fragile gates.** Gated rows within about 0.01 of 20% stretch, or a few particles of 2% penetration, flip under any rounding-level change: compiler, flags, FMA contraction, instruction set, or a legitimate future optimisation. Exactness is now pinned for the three refactored paths only. Any other change to the solver's floating-point order can reopen these failures without a physics defect. A robustness criterion is needed: for example, gate on metrics measured over an ensemble of tiny perturbations, or require a margin. That is a test-policy decision and was not made here.
- The GPU solver and shaders were examined afterwards ([`GPU_CPU_SOLVER_VERIFICATION.md`](GPU_CPU_SOLVER_VERIFICATION.md) section 3). The motion tests do not use them, and they are not numerically equivalent to the CPU solver at production iteration counts.
- Exact equality holds for this compiler and these flags. A different toolchain would need its own baseline.
