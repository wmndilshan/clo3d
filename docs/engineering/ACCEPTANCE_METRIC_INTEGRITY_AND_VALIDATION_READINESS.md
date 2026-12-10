# Acceptance metric integrity, numerical robustness and physical validation readiness (phase 7, 2026-11-23)

Follows [`GPU_CPU_SOLVER_VERIFICATION.md`](GPU_CPU_SOLVER_VERIFICATION.md) (phase 6).

Companion documents:
- [`GPU_BACKEND_ARCHITECTURE_DECISION.md`](GPU_BACKEND_ARCHITECTURE_DECISION.md) (the GPU decision);
- [`PHYSICAL_VALIDATION_ROADMAP.md`](PHYSICAL_VALIDATION_ROADMAP.md) (the validation plan).

**No threshold, waiver, material, garment construction, SMPL weight, solver path or build flag was changed.** The only code change is a reporting-only penetration trace in the test harness. It prints only when the environment variable `CLO3D_PENETRATION_TRACE` is set.

Out-of-repo evidence: the session scratchpad `p7\` (traces, compiler-variant logs, benchmark, diagnostics), and the build trees `D:\clo3d-flags\build-{fmaoff,clang,clangfma,diag}`.

## A. Repository state

| Item | Value |
|---|---|
| Branch and HEAD | `main`, `ecc0115` (Merge PR #3), verified with `git rev-parse` |
| Initial worktree | 6 modified files (`git status --short`, images excluded):<br>- 4 user files: `accessory_motion_known_limitations.inc`, `DeformableBodyCollider.h` (formatting only against HEAD), `xpbd_bending.comp`, `xpbd_distance.comp`;<br>- 2 documentation edits from phase 6: `GPU_CPU_SOLVER_VERIFICATION.md` section 7 and a `PROJECT_STATE.md` row;<br>plus 274 untracked files and 0 stashes |
| Preserved | All six, unchanged. The `PROJECT_STATE.md` CR byte is intact (count 1). The index was not touched. Nothing was staged, committed, stashed, reset or restored |
| Changed in this phase | `cpp/fitting/tests/MotionClothHarness.h` (trace; section B.3) |
| New in this phase | This report, `GPU_BACKEND_ARCHITECTURE_DECISION.md`, `PHYSICAL_VALIDATION_ROADMAP.md` |
| Updated | `docs/README.md` (index), `PROJECT_STATE.md` (phase 7 row) |
| Build configurations | Production: GCC 12.2.0 (`D:/mingw64`), RelWithDebInfo `-O2 -g -DNDEBUG`, no floating-point flags set by the project (`CMakeCache.txt`).<br>Variants (out of repo):<br>- `-O3`, Debug `-O0`, `-mfma` (phase 6);<br>- `-mfma -ffp-contract=off`, Clang 15.0.7 `-O2`, Clang 15.0.7 `-O2 -mfma` (this phase) |

## B. Spin penetration metric discrepancy

### B.1 Formula (from source)

`cpp/fitting/tests/MotionClothHarness.h`, `run()`, per frame f (lines 199–245):

```
eligible(f)  = { i : invMass[i] > 0  and  P_i(f) finite }               // pinned and non-finite excluded
inside(f)    = { i in eligible(f) : collider.closest(P_i).found  and  signedDistance < 0 }
fraction(f)  = |inside(f)| / |eligible(f)|
gated value  = worstFraction = max over every frame f (crossfade included) of fraction(f)
printed      = penetrating_worst = max_f |inside(f)|  /  |eligible(last frame)|
```

The units are **particles** (solver vertices), not triangles, contacts or unique locations. The collider is the overlap-culled body hull that the cloth itself uses, with **zero thickness**: the cloth's 8 mm collision offset is not part of the test. A particle whose closest-point query fails (`found == false`) stays in the denominator and is not counted as inside. Pooling is per frame; frames are never pooled. Comparison: `worstFraction <= 0.02` as raw floats (`MotionClothResult::within`).

The **saree** harness uses a different population (`SareeMotionHarness.h:171–180`). Its numerator is the free saree particles that are inside. Its denominator is **all** saree particles, pinned ones included, and the fraction is (worst count) / (total). The difference is documented here (section C) and was not changed.

### B.2 Historical result recovered from raw logs

Every archived log containing the boxer briefs Spin row, newest last:

| Log (scratchpad) | Date | Build | Spin penetrating, depth |
|---|---|---|---|
| `bb/baseline_ctest.log` | 11-21 09:33 | Before the adopted construction (different garment) | 39/1090, 7.90 mm |
| `bb/motion_after.log` (section 14 source) | 11-21 05:37 | Working tree with the three rounding refactors | **16/1090**, 7.86 mm |
| `p2/`, `p3/regress2.log`, `p4/full_suite.log`, `p5/wt_run1` | 11-21 to 11-22 | Same | 16/1090, 7.86 mm |
| `p5/fix_run1`, `p5` and `p6` full suites, `p6/runA` ×3, `-O0`, `-O3` | 11-22 | Repaired solver (= HEAD arithmetic) | **23/1090**, 7.94 mm |
| `p6/runB` SELFCOL / DIST / BEND, `-mfma` | 11-22 | Single-path variants | 17, 12, 17, 14 (all /1090) |

**1.47% = 16/1090, not 23/1565.** The denominator is 1090 in every log, and the fitted garment reports 0/1090 in every fit line. The premise that the numerator stayed at 23 while the denominator changed is not supported by any record.

### B.3 Controlled comparison with sample IDs

A trace (`CLO3D_PENETRATION_TRACE=1`, reporting only) was added to the harness and built into:
- the current tree (`build-main-post-merge`);
- the pre-correction `none` variant (`D:\clo3d-attrib\build-none`: the same source except the three rounding forms).

Inputs are identical: fingerprint `40462b5dfd4e413a`, Spin clip, 8 substeps, 6 iterations, friction reference on, the same collider and the same metric code. Command:

```
CLO3D_PENETRATION_TRACE=1 test_new_garment_motion_cloth.exe boxer_briefs clips=Spin modes=8
```

| | Current (run 1 / 2 / 3) | Pre-correction (`none`) |
|---|---|---|
| Particles total / pinned / eligible | 1143 / 53 / 1090 | 1143 / 53 / 1090 |
| Eligible count over all 231 frames (min = max) | 1090 | 1090 |
| Failed closest-point queries (max per frame) | 0 | 0 |
| Non-finite particles | 0 | 0 |
| Worst frame | 148 (t = 2.4833 s) | 148 (t = 2.4833 s) |
| Inside at the worst frame | **23** | **16** |
| Fraction | 0.021101 | 0.014679 |
| Max depth over the run | 7.94 mm | 7.86 mm |
| Trace lines, three runs | byte-identical (MD5 `a61b059f…`) | — |

**Penetrating IDs at frame 148.**
- 15 particles are common to both builds.
- 8 are only in the current build: 52, 55, 58, 205, 404, 407, 410, 718, at depths 0.62–1.85 mm.
- 1 is only in the old build: 140, at 0.01 mm.
- The common particles have different depths in the two runs (for example particle 0: 2.79 mm against 3.68 mm). The cloth state itself differs.

**Unique locations.** The penetrating particles form groups that coincide within 0.02 mm, for example {0, 402, 931}, {52, 410} and {203, 651, 959}. These are seam duplicates: separate solver particles on adjoining panels, held together by sewing constraints. They lie on the left and right side seams at hip height (x ≈ ±0.19 m, y 0.73–0.87 m), where the forearms and hands sweep during the turn.
- Current: 23 particles at **11** locations.
- Old: 16 particles at **8** locations.

### B.4 Attribution

| Candidate | Finding |
|---|---|
| 1. Different numerator | **Yes**: 16 → 23 at the same frame |
| 2. Different denominator | **No**: 1090 in every frame of both builds and in every archived log |
| 3. Changed collision candidates | **No**: same eligible set (the same 53 pinned particles), same collider, same culling |
| 4. Changed invalid-sample filtering | **No**: 0 failed queries and 0 non-finite particles in both |
| 5. Changed frame aggregation | **No**: same code, same worst frame |
| 6. Floating-point boundary comparison at signed distance 0 | **No**: the 8 extra particles are 0.62–1.85 mm inside. Only one particle per build is within 0.05 mm of the boundary (57/405 at 0.04 mm, present in both; 140 at 0.01 mm, old only) |
| 7. Actual collision behaviour | **Yes, as the mechanism.** The cloth trajectory differs: different positions and depths at the same frame. Three rounding-level code changes re-rolled the whole trajectory (section D), and the contact state at the side seams differs by 3 locations (7 particles) |
| 8. Historical evidence unavailable | No: the historical numerator, denominator and build were recovered and reproduced |

**Conclusion.** The change from 1.47% to 2.11% is a change of numerator (16 → 23) with a constant, verified denominator (1090). The cause is a different simulated trajectory, produced by rounding-level arithmetic differences in three solver paths. It is not a change in sample eligibility, filtering or aggregation. Phase 6's "rounding sensitivity" label was correct in substance, but it was not supported there by the numerator, the denominator or the IDs; it now is.

**Final status.**
- Metric integrity: **VERIFIED**. The implementation matches its definition, has no eligibility drift, and no metric defect was found.
- Spin penetration: **FAIL** (23/1090 = 2.11% > 2%) and **NUMERICALLY_SENSITIVE**.
- The 2% threshold and the particle-based definition are unchanged. Counting unique locations instead would change the metric for every garment and would lower this row. It is not proposed as a fix, and would need a separate, approved metric decision applied to all garments.

## C. Acceptance metric integrity

### C.1 Definitions (from source)

| Metric | Quantity, unit | Population | Element aggregation | Frame aggregation | Comparison | Invalid samples | Source |
|---|---|---|---|---|---|---|---|
| Stretch p95 | Engineering strain max(0, (\|x1−x2\| − L0)/L0); L0 = flat-pattern rest length, clamped to ≥ 1e-9 | **All distance constraints**: every mesh edge, triangle diagonals included, unweighted; sewing constraints excluded; pinned particles included | Order statistic at index floor(0.95·(n−1)) (lower nearest rank, no interpolation), via `nth_element` | Max over every frame | `<= 0.20`, raw float | Degenerate edges are not created (`restLength < 1e-9` skipped). No NaN guard: NaN would break the ordering, but any non-finite particle fails the separate finiteness check (`CLO3D_CHECK(r.finite)`) | `GarmentSimulation::strain()` (`GarmentSimulation.h:414`) |
| Stretch max | max(0, e) over the same population | Same | Max | Max over frames | Reported only | Same | Same |
| Stretch p99 | **Not implemented in any gate.** The diagnostic reports a per-panel p99 (`panels.csv`) | — | — | — | — | — | `diagnostic_boxer_briefs_motion_strain` |
| Fit-relative stretch p95 | As stretch p95, L0 = length at the start of the run | Same | Same order statistic | Max | Reported only | Same | `fitStateStretchP95` |
| Penetration fraction | Particles inside / eligible particles | Section B.1 | Count | Max of the per-frame ratio | `<= 0.02` | Section B.1 | `MotionClothHarness.h` |
| Penetration depth | max(−signedDistance), metres | Eligible particles | Max | Max over frames | `<= 0.015` | — | Same |
| Seam gap | max \|x_p1 − x_p2\| over all sewing constraints, metres | All sewing pairs | Max | Max over frames | `<= 0.015` | — | `GarmentSimulation::maxSeamGap()` |
| Saree stretch p95 | As stretch p95 | Saree distance constraints only | Same order statistic | Max | `<= 0.20` | Same | `SareeMotionHarness.h:114` |
| Saree penetration fraction | Free saree particles inside / **all** saree particles | Saree | Count | Worst count / total | `<= 0.02` | — | `SareeMotionHarness.h:171–180` |
| Tuck stretch p95, under-blouse fraction, pallu distance | See the harness header comment | Saree subsets | p95 / count / distance | Max | 0.30 / 0.02 / 0.15 m | — | `SareeMotionHarness.h` |

All metrics use every frame, the 0.5 s crossfade from the fitting pose included. The same `strain()` implementation and the same order statistic are used for every garment.

### C.2 Percentile

- **Algorithm:** lower nearest rank at k = floor(0.95·(n−1)), no interpolation. For n = 3,000 edges, k = 2,849: the value with 150 values above it.
- **Ties:** irrelevant; `nth_element` returns the k-th order statistic regardless of how ties are ordered.
- **Determinism:** deterministic for a given input vector. The order of the distance constraints is fixed by construction.
- **Weighting:** unweighted. Short and long edges, and triangle diagonals, count equally.
- **Assessment:** no defect. The semantics are not changed.

### C.3 Waivers

| Check | Result |
|---|---|
| Identity | Keyed by garment branch, exact clip name, and Accurate mode only (`substeps == 8`) (`test_new_garment_motion_cloth.cpp:331`). Sarees are keyed by style and clip |
| Scope | Only the named metric's limit is lifted, for that row only. Waived rows are still printed with their measured values (`known_limitation=1`; GATE `status=WAIVED`) |
| Stale check | A `NOTE ... remove it from the known list` is printed when a waived row passes every limit. None was printed in the phase 6 full suite |
| Values | The documented values reproduce exactly: shorts Spin 28/1121, Dance mandiya 26.0%; boxer shorts Dance mandiya 22.8%; briefs Spin 14/638; jeans 5 stretch rows; Nivi and Kandyan as documented |
| Duplicates | None. Boxer briefs has no waivers |
| Changes | None |

### C.4 Defects

No metric computation defect was found. Three observations are recorded:
- **Seam duplicates.** Because the penetration fraction counts particles, a seam location counts 2–3 times (section B.3). This is consistent in numerator and denominator and is the documented definition. It is not a defect, but it is a design property that a future metric decision should address explicitly, for all garments at once.
- **The two harnesses use different penetration denominators** (section C.1). Neither is wrong for its own documented definition; they are not interchangeable.
- **Printed denominator.** `penetrating_worst` prints the denominator of the last frame. It equals the per-frame denominator whenever that is constant, which the trace verified for boxer briefs Spin.

## D. Numerical robustness

### D.1 The four concepts

| Concept | Definition used here | Finding |
|---|---|---|
| Determinism | Same binary, inputs and hardware give identical output | **VERIFIED**. Spin 3× byte-identical (plus the phase 6 runs); sarees 3× byte-identical; GPU repeatable |
| Cross-build reproducibility | Different supported builds give equivalent output | Bitwise across GCC 12.2 `-O0` / `-O2` / `-O3`, GCC `-mfma -ffp-contract=off`, and Clang 15 `-O2`. **Not** with FMA contraction (section E) |
| Numerical sensitivity | Rounding-level changes alter metrics enough to flip outcomes | **Present**: section D.3 |
| Physical uncertainty | Material, geometry, motion and model uncertainty | **Not quantified.** No physical measurements exist (roadmap). It is not mixed into anything in this section |

### D.2 How the rounding ensemble was built (reconstructed)

Script: `p6/ensemble.py`. Data: `p5/var_*` (phase 5 attribution logs). Variants: compile-time switches in `D:\clo3d-attrib\src` select, for each of the three refactored paths, the HEAD expression form or the working-tree form:
- `all`: every HEAD form;
- `none`: every working-tree form;
- `SELFCOL`, `DIST`, `BEND`: one HEAD form each.

| Property | Value |
|---|---|
| Compiler and flags | Identical: GCC 12.2, RelWithDebInfo `-O2`. No FMA. No flag changed |
| What changed | Arithmetic expression forms in three functions:<br>- reciprocal-multiply against divide;<br>- cached against recomputed cell index;<br>- squared against plain length test;<br>- `1/(1/c)` against `c`.<br>Each form is a valid implementation of the same equation |
| Inputs | Identical: same garments, clips, fit and settings. No input perturbation and no random seed |
| Hardware | The same machine |
| Repetition | Each member was run once. Determinism was checked separately (a second build of `none` was byte-identical) |
| Physical perturbation | None |
| Source revision | The same tree apart from the switched expressions. The switch defaults reproduce `HEAD` (`all`) and the uncorrected working tree (`none`) bit for bit |

So the ensemble probes **arithmetic-ordering sensitivity**. It is not an input-sensitivity study and not compiler-flag noise.

### D.3 Corrected count of rows that flip

Phase 6 reported "6 of 33 Accurate rows flip". That count came from `ensemble.py`, which:
- (a) evaluated the **raw** outcome without waivers;
- (b) used the 3-decimal printed values.

Recounted from each variant's own `FAIL` lines (the actual gated decision, waivers included):

| Variant | Gated Accurate failures (shorts, boxer shorts, briefs) |
|---|---|
| all (= HEAD = current) | none |
| none | shorts Squat, shorts Dance step, boxer shorts Spin, briefs Dance turn |
| SELFCOL | shorts Dance step |
| DIST | shorts Squat, boxer shorts Spin |
| BEND | boxer shorts Spin, briefs Dance turn |

- **4 of 33 gated rows flip across the arithmetic ensemble.**
- shorts Spin and briefs Spin flip only on the waived penetration fraction, so their gated outcome does not change. They are still rounding-sensitive in the waived metric: shorts 16–28 particles, briefs 11–14.
- Adding the compiler variants: GCC `-mfma` flips shorts Dance turn and boxer shorts Jump; Clang `-mfma` flips boxer shorts Spin (24/983).
- Over all 11 builds (the 5 arithmetic variants, where `all` is the production `-O2` build, plus GCC `-O0`, `-O3`, `-mfma`, `-mfma -ffp-contract=off`, Clang `-O2` and Clang `-mfma`), **6 distinct rows** flip their gated outcome: shorts Squat, Dance step, Dance turn; boxer shorts Spin, Jump; briefs Dance turn.
- Boxer briefs fails every clip on stretch in every build, so its gated outcome never flips.

Per-row metric spread across the five arithmetic variants (66 rows, phase 6, unchanged):

| Metric | p90 of range | Max of range |
|---|---|---|
| Stretch p95 | 0.015 | 0.040 |
| Penetration fraction | 0.0054 | 0.0107 |
| Depth | 3.25 mm | 5.3 mm |
| Seam gap | 1.21 mm | 4.29 mm |

### D.4 Near-limit rows (current, reporting only)

From the phase 6 full suite GATE lines, 82 gated rows:

| Class | Rows |
|---|---|
| PASS | 58 |
| PASS_NEAR_LIMIT | 13 |
| FAIL | 9 |
| FAIL_NEAR_LIMIT | 2 |

All failures are boxer briefs. The closest passes:
- shorts Dance turn stretch: margin +0.0016;
- Nivi Dance mandiya depth: +0.036 mm.

The diagnostic class never overrides the outcome (`GateMargins.h`). The full suite of this phase reproduces these lines; see section I.

### D.5 Policy alternatives

| Option | Scientific justification | False-pass risk | False-fail risk | Reproducibility | Compatibility | Complexity | Impact |
|---|---|---|---|---|---|---|---|
| 1. Strict threshold (current) | Clear and simple. Ignores that the value is one trajectory | Rows within the band can pass by chance | Rows can fail by chance | Exact for one toolchain | Full | None | None |
| 2. Diagnostic near-limit classification (implemented) | Makes sensitivity visible without changing decisions | As option 1 | As option 1 | Exact | Full | Done | Reporting only |
| 3. Numerical guard band (fail if within band b of the limit) | Only if b is derived from a defined perturbation model. The ensemble p90 is one candidate, but it was measured on 3 garments with one family of perturbations | Lower | **Higher**: 13 currently passing rows would fail | Exact | Breaks: rows fail without any physics change | Low | Changes acceptance; needs approval |
| 4. Repeated-run stability | Meaningless here: the runs are deterministic, so repeats are identical | — | — | — | — | — | Detects nondeterminism only (keep as a check) |
| 5. Cross-build qualification (gate on every build of a supported set) | Tests robustness to the arithmetic orderings actually shipped | Lower | Higher (worst of N) | Exact per build | Rows near the limit would fail | Moderate: N builds per CI run | Changes acceptance; needs approval |
| 6. Separate physical uncertainty reporting | Needed for any physical claim | — | — | — | Independent of options 1–5 | Requires measurements | Report only |

**Recommendation:**
1. Keep option 1 as the acceptance rule.
2. Keep option 2 (implemented).
3. Add option 5 as a **non-gating** qualification report over the supported build set (section E). A row is classified NUMERICALLY_SENSITIVE when its outcome differs across the set.
4. Keep option 4 as a nondeterminism detector.
5. Report physical uncertainty separately (option 6) once data exists.

Do not introduce a guard band (option 3) without a perturbation model agreed in advance, because the band would decide 13 currently passing rows. Converting option 5 into a gate is a separate decision. **Nothing in this list was implemented** beyond what already existed.

## E. Floating-point build contract

### E.1 FMA analysis

| Build (all from identical source) | Reference test | Motion metric lines against production `-O2` (77 rows: shorts, boxer shorts, briefs ×22; boxer briefs ×11) | Gated outcome |
|---|---|---|---|
| GCC 12.2 `-O2` (production) | pass | reference | boxer briefs fails |
| GCC `-O0`, `-O3` (phase 6) | pass | bit-identical | same |
| GCC `-O2 -mfma` (default `-ffp-contract=fast`) | **fails** (bending) | all differ | + shorts Dance turn, boxer shorts Jump |
| **GCC `-O2 -mfma -ffp-contract=off`** | **pass** | **77/77 bit-identical** | same |
| **Clang 15.0.7 `-O2`** | **pass** | **77/77 bit-identical** | same |
| Clang 15.0.7 `-O2 -mfma` (default `-ffp-contract=on`) | pass | 0/77 identical | + boxer shorts Spin (24/983); boxer briefs Spin 16/1090 |

Mechanism:
- The FMA instruction set alone changes nothing; GCC with contraction off is bit-identical. **Contraction is the whole effect.**
- GCC's `fast` mode contracts across statements after inlining. The production `solveBendingAnalytic` contains 31 fused instructions, and the in-test reference copy is contracted differently in its inlined context (`objdump`, `build-fma`). The two then differ in the last bits.
- Clang's `on` mode contracts only within one source expression, so the textually identical reference and optimised expressions fuse identically and the reference test passes. The trajectories still differ from the non-FMA builds, and acceptance changes.
- The project sets no floating-point flags. Exactness today relies on the default x86-64 target having no FMA. A `-march=native` build on this Skylake CPU, or any other FMA target, would silently enable contraction.

### E.2 Proposed support contract (needs approval; not applied)

| Item | Proposal | Reason |
|---|---|---|
| Compilers | GCC 12.2 (reference); Clang 15 qualified as bit-identical. Other versions need qualification | Measured |
| Optimisation | `-O0`, `-O2`, `-O3` | Bit-identical |
| FMA contraction | **`-ffp-contract=off` set explicitly** in the project CMake for the solver and the tests | It makes `-march=` choices harmless (measured with GCC `-mfma`). It is the only contraction setting under which the reference test and the motion baselines are toolchain-independent among those tested |
| Fast math | Prohibited (`-ffast-math`, `-Ofast`, `-fassociative-math`, `-ffinite-math-only`) | Reassociation would break the reference equivalence, and the finiteness checks rely on NaN propagation |
| Precision | float32 storage and SSE arithmetic (`FLT_EVAL_METHOD 0`), recorded by the reference test's `BUILD` line | x87 excess precision would differ |
| Exact equivalence | Required: same toolchain, optimised against reference paths (`test_optimised_paths_bitwise_match_reference`) | Kept |
| Cross-configuration | For builds outside the contract (for example with contraction on): compare the metric lines against the production baseline and report the per-row differences as a NUMERICALLY_SENSITIVE classification. No pass tolerance is proposed: a tolerance would have to come from a perturbation model, not from the current differences | |

Verification levels, kept separate:
1. same-toolchain bitwise reference equivalence (verified);
2. cross-configuration numerical equivalence (bitwise within the contract; not outside it);
3. identical acceptance outcomes (within the contract only);
4. physical correctness (not established by any of the above).

Changing the CMake flags needs approval and was not done.

## F. BoxerBriefs

### F.1 Eleven clips (Accurate)

Source: `diagnostic_boxer_briefs_motion_strain` (`p6/diagC/baseline`). Same solver source as the current build; its gated values equal the test's (for example Spin 0.241017 and 23/1090). The full suite of this phase reproduces the test rows (section I).

| Clip | Stretch p95 @ t | Max (clip) | Gusset / band / thigh / crotch band (p95 at worst frame) | Max panel p99 | Body λ1−1 p95 | Body λ2−1 p05 | Body area ratio p05 / p95 | Penetrating @ t | Depth mm @ t | Seam gap mm @ t |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 0.219 @ 2.48 | 0.77 | 0.313 / 0.166 / 0.249 / 0.203 | 0.382 | 0.458 | −0.443 | 0.594 / 1.430 | 2 @ 2.83 | 0.73 @ 2.83 | 2.76 @ 0.98 |
| Jump | 0.246 @ 0.90 | 0.67 | 0.357 / 0.224 / 0.299 / 0.210 | 0.418 | 0.584 | −0.658 | 0.400 / 1.571 | 1 @ 1.53 | 0.45 @ 1.65 | 4.70 @ 2.25 |
| Squat | 0.245 @ 1.28 | 0.83 | 0.370 / 0.198 / 0.300 / 0.212 | 0.455 | 0.617 | −0.625 | 0.438 / 1.585 | 8 @ 2.77 | 4.50 @ 2.88 | 4.04 @ 2.83 |
| Spin | 0.241 @ 0.82 | 0.97 | 0.442 / 0.198 / 0.303 / 0.198 | 0.479 | 0.649 | −0.557 | 0.507 / 1.565 | 23 @ 2.48 | 7.94 @ 0.97 | 10.00 @ 1.97 |
| Dance step | 0.233 @ 3.60 | 0.95 | 0.230 / 0.173 / 0.274 / 0.206 | 0.407 | 0.515 | −0.569 | 0.497 / 1.516 | 0 | 0 | 1.49 @ 2.77 |
| Dance mandiya | 0.231 @ 3.60 | 2.63 | 0.273 / 0.171 / 0.237 / 0.218 | 0.400 | 0.649 | −0.567 | 0.451 / 1.670 | 5 @ 0.68 | 7.02 @ 0.67 | 0.85 @ 0.02 |
| Dance turn | 0.240 @ 3.10 | 0.75 | 0.277 / 0.172 / 0.253 / 0.226 | 0.423 | 0.544 | −0.548 | 0.519 / 1.528 | 0 | 0 | 0.85 @ 0.02 |
| Moonwalk | 0.228 @ 2.50 | 1.00 | 0.331 / 0.165 / 0.287 / 0.203 | 0.368 | 0.539 | −0.483 | 0.564 / 1.476 | 7 @ 1.90 | 7.22 @ 3.08 | 3.31 @ 0.77 |
| Pop hits | 0.223 @ 0.70 | 0.63 | 0.348 / 0.171 / 0.267 / 0.190 | 0.373 | 0.524 | −0.426 | 0.611 / 1.484 | 0 | 0 | 2.13 @ 1.33 |
| Pose point | 0.211 @ 0.90 | 0.66 | 0.444 / 0.166 / 0.253 / 0.197 | 0.449 | 0.523 | −0.453 | 0.598 / 1.450 | 1 @ 2.78 | 1.59 @ 3.08 | 0.85 @ 0.02 |
| Toe stand | 0.223 @ 1.03 | 0.67 | 0.378 / 0.179 / 0.284 / 0.206 | 0.426 | 0.568 | −0.446 | 0.581 / 1.498 | 1 @ 2.53 | 0.14 @ 2.53 | 1.27 @ 3.50 |

- "Max (clip)" is the largest single-edge stretch over the whole clip. The phase 6 table listed the value at the worst-p95 frame.
- The body columns are the 2D membrane deformation of the skinned SMPL surface under the garment: principal stretches λ1 and λ2 of `F = Ds D0⁻¹` per triangle. They are not measured skin strain.
- A minor stretch of λ2 − 1 = −0.66 (34% of the rest length) and area ratios down to 0.40 indicate collapsing triangles at the groin and hip creases. Real skin does not compress like this, so this part of the avatar deformation is not physically plausible.

### F.2 Collision shell

| Role | Implementation |
|---|---|
| Body collision | After the constraint solve, particles are projected to signed distance ≥ `thickness` = 8 mm (`GarmentSimulation.h:633`, `ClothSimSettings::thickness`, commented as "collision offset from the body surface") |
| Positioning | The garment is fitted against the same offset, so its rest shape wraps a body inflated by 8 mm |
| Contact generation | Contact and friction act at the offset surface |
| Penetration metric | Uses signed distance < **0**: the skin, not the shell (section B.1) |
| Physical meaning | 8 mm is not the fabric thickness. Cotton jersey is about 0.5–1 mm; the importer has no measured value. It is a numerical clearance |

Geometric consequence: on a limb of circumference C, the cloth runs on a circle of circumference C + 2π·t. For t = 8 mm this is about +50 mm: roughly 9% hoop elongation on a 0.55 m thigh and 5% on a 1.0 m hip. That holds whatever the fabric. At the gated frames the hotspot edges sit 6.3–8.2 mm from the body (p5–p75), i.e. **on the shell** (phase 6).

The sensitivity of motion stretch to the offset (diagnostic only; production stays at 8 mm) is in F.6.

### F.3 Separation of deformation sources

| Source | Evidence (intervention or comparison) | Finding |
|---|---|---|
| 1. Avatar surface deformation | Removing body contact gives p95 0.02–0.10 (intervention). Static envelope: cloth follows body strain (45° 0.208 / 0.188; 90° 0.308 / 0.316). Temporal correlation 0.92–0.98 in 8 clips | **Dominant and causal.** The intervention shows the stretch needs body contact; the envelope shows dose-response |
| 2. Garment construction and ease | Fit p95 0.093 at rest. The crossfade end is already 0.190–0.201. The 8 mm shell adds hoop strain (F.2) | Contributes a pre-tension baseline. The construction is unchanged (adopted) |
| 3. Solver response | 24 iterations: p95 −0.02 to −0.04 (7 of 11 below 0.20); Spin penetration 42/1090 | **Contributes 0.02–0.04** (iteration truncation). Not a fix: it trades stretch for penetration |
| 4. Collision contact response | Near-stick friction carries the cloth with the skin (phase 6 motion-history test). Removing contact removes the stretch | Transmits source 1 |
| 5. Animation discontinuities | Matched static poses equal the dynamic values (Squat 0.250 / 0.245 / 0.245; Spin 0.241 ×3; Jump 0.252 / 0.246 / 0.246) | **Not a cause** for these clips |
| 6. Friction and motion history | Hold after the dynamic run keeps residual 0.093–0.110 after the return; slow static recovers better (`SMPL_AVATAR_DEFORMATION_VALIDATION.md` section 6) | Minor; leaves residual strain |
| 7. Constitutive limits | Stretch is displacement-controlled: stiffness has almost no effect (section 14 of the boxer briefs document). No hysteresis or rate dependence in the model | The material cannot reduce a geometry-imposed strain. Real knit behaviour is unmeasured |

Unresolved: for Dance step, Dance mandiya and Dance turn, the frame-by-frame correlation with body strain is −0.11 to 0.33 (0.67–0.84 with hip flexion). Their peaks are not explained by the body-surface p95 alone: ROOT_CAUSE_UNRESOLVED.

### F.4 Static against dynamic

The phase 6 runs (`p6/diagD`) used **complete clip joint transforms**:
- `static=T`: the clip's full skeleton pose at clip time T, reached by a crossfade from the fitting pose, held 3 s;
- `hold=T`: the clip played to T, then the full pose frozen.

Neither uses a commanded hip angle. The return is a 1 s crossfade to the fitting pose.

| Clip (T) | Static | Hold | Dynamic | After return |
|---|---|---|---|---|
| Squat (1.2833 s) | 0.250 | 0.245 | 0.245 | 0.093–0.110 (range over the six runs) |
| Spin (0.8167 s) | 0.241 | 0.241 | 0.241 | as above |
| Jump (0.9 s) | 0.252 | 0.246 | 0.246 | as above |

Residual penetration: Spin static 1 particle, hold 9, dynamic 23. **The Spin penetration is dynamic**: the forearms and hands sweep across the side seams.

### F.5 Spin penetration

Section B. 23/1090 = 2.11% at frame 148: 11 seam locations at the side seams at hip height, in the region swept by the forearms and wrists (SMPL segments 18–21 hold 12 of the 23 particles; phase 6). **FAIL, NUMERICALLY_SENSITIVE** (12–23 /1090 across the 11 builds).

### F.6 Collision-offset sensitivity (diagnostic only)

**Purpose:** interpretation of section F.2 only. **The production offset stays 8 mm; nothing was adopted.**

**Setup:**
- An out-of-repo copy of the diagnostic (`D:\clo3d-flags\src`) has one added key, `motionThickness=`. It sets `ClothSimSettings::thickness` for the motion run only; the garment is still fitted at 8 mm.
- It was built with the production compiler and flags (`build-diag`, GCC 12.2 `-O2`).
- Its 8 mm baseline reproduces production **exactly** (Spin 0.241017, 23/1090; every clip equal to `p6/diagC/baseline`).
- The penetration metric is the zero-thickness skin test in every case. The offset cannot hide penetration by definition.

| Clip | Stretch p95: 8 mm / 4 mm / 2 mm | Penetrating: 8 / 4 / 2 | Depth mm: 8 / 4 / 2 | Seam gap mm: 8 / 4 / 2 |
|---|---|---|---|---|
| Walk | 0.219 / 0.157 / 0.138 | 2 / 2 / 2 | 0.73 / 1.71 / 1.21 | 2.76 / 0.67 / 0.32 |
| Jump | 0.246 / 0.183 / 0.166 | 1 / 2 / 2 | 0.45 / 1.93 / 1.39 | 4.70 / 0.72 / 0.64 |
| Squat | 0.245 / 0.193 / 0.162 | 8 / 2 / 2 | 4.50 / 1.75 / 1.52 | 4.04 / 2.71 / 0.44 |
| Spin | 0.241 / 0.190 / 0.163 | 23 / 14 / 20 | 7.94 / 3.47 / 1.94 | 10.00 / 2.71 / 1.28 |
| Dance step | 0.233 / **0.2001** / 0.178 | 0 / 3 / 2 | 0 / 3.68 / 1.49 | 1.49 / 1.03 / 0.80 |
| Dance mandiya | 0.231 / 0.186 / 0.186 | 5 / 3 / 2 | 7.02 / 2.96 / 1.03 | 0.85 / 0.18 / 0.39 |
| Dance turn | 0.240 / 0.186 / 0.173 | 0 / 3 / 2 | 0 / 1.71 / 1.21 | 0.85 / 0.67 / 0.31 |
| Moonwalk | 0.228 / 0.170 / 0.150 | 7 / 6 / 5 | 7.22 / 3.57 / 1.98 | 3.31 / 2.71 / 0.71 |
| Pop hits | 0.223 / 0.164 / 0.141 | 0 / 4 / 4 | 0 / 1.75 / 1.74 | 2.13 / 2.71 / 0.59 |
| Pose point | 0.211 / 0.156 / 0.130 | 1 / 6 / 7 | 1.59 / 2.77 / 1.98 | 0.85 / 2.71 / 1.03 |
| Toe stand | 0.223 / 0.157 / 0.138 | 1 / 3 / 2 | 0.14 / 1.75 / 1.39 | 1.27 / 2.71 / 0.25 |
| Within all limits | 0 / 10 / 11 of 11 | | | |

**Finding.** The collision offset is a first-order contributor to the motion stretch. Halving it lowers p95 by 0.04–0.06, the size expected from the hoop-strain estimate (F.2). Under the same unchanged limits, 10 of 11 clips pass at 4 mm (Dance step is at 0.2001) and all 11 at 2 mm. Spin penetration also falls below 2% at both offsets (14 and 20 of 1090).

**Why this is not a fix and was not applied:**
- The 8 mm value is a numerical clearance. Its job is to keep the cloth triangles, not only the particles, off the body between particles, and to absorb contact error at the given resolution and step.
- The particle-based penetration metric cannot see triangle or edge penetration between particles. A smaller offset may create exactly that, and it is not measured here.
- The real fabric thickness and contact behaviour are unmeasured.
- Choosing an offset because it makes the gate pass would be the tuning this phase excludes.

**What it changes in the analysis:**
- The stretch failure is not a property of the garment or the fabric alone. It depends strongly on an unvalidated numerical modelling parameter.
- Justifying the offset belongs on the validation path:
  - a numerical study of triangle-level clearance against offset and resolution;
  - a measured fabric thickness (ISO 5084);
  - comparison with physical garment trials (roadmap stage 5).
- Any change to it applies to every garment and needs approval.

### F.7 Root-cause classification

- **Stretch:** pose-imposed garment strain. The garment rides the 8 mm collision offset over an avatar surface that deforms by λ1 − 1 of 0.46–0.65 under it.
  - The offset itself is a first-order factor: 4 mm gives p95 0.156–0.200, and 2 mm gives 0.130–0.186 (F.6).
  - Iteration truncation adds 0.02–0.04.
  - Robust under every arithmetic and compiler variant.
  - Not a metric defect, not motion history, not animation discontinuity (for Squat, Spin and Jump).
  - Whether a real garment on a real body exceeds 20% is **unknown**: the avatar deformation (with collapsing creases), the knit response and the friction are unvalidated.
  - Classification: **FAIL**; PHYSICAL_GARMENT_CALIBRATION_PENDING; dance-clip drivers ROOT_CAUSE_UNRESOLVED.
- **Spin penetration:** FAIL, NUMERICALLY_SENSITIVE, dynamic arm sweep.
- **Limitations:**
  - no physical data;
  - the avatar is a skinned membrane, not tissue;
  - the 8 mm offset is numerical, not measured, and the outcome depends strongly on it (F.6);
  - the material model has no hysteresis or rate dependence.

## G. Physical validation plan

See [`PHYSICAL_VALIDATION_ROADMAP.md`](PHYSICAL_VALIDATION_ROADMAP.md). Summary:
- **Avatar:**
  - consent and governance;
  - rest scan to ISO 20685-1 with a subject-specific SMPL fit (geometry, kept separate);
  - posed static scans with a material-point marker grid, full segment transforms and 3 repeats, giving principal stretches with the simulation's own measure (deformation).
- **Motion:** the subject's own mocap, with retargeting residuals.
- **Textile:** the existing knit protocol, unchanged. Separate identities for the body knit, gusset, waistband and binding; course, wale and bias; cyclic tests, recovery, set, bending, shear, friction, density and thickness; full per-specimen provenance with SHA-256.
- **Independent validation:**
  - calibration, development and validation sets separated by specimen and by subject session;
  - a staged chain from body to garment trial;
  - regional comparison metrics with repeatability and an uncertainty budget;
  - acceptance criteria set before the comparison.

## H. GPU architecture decision

### H.1 Capabilities and limitations

Phase 6 (section 3): distance (linear, nonlinear, orthotropic), FD bending and a single sphere. No self-collision, friction, seams, attachments or mesh body. One opt-in desktop path (`LegacyShell`, off by default). Kernel arithmetic is verified; system parity is not.

### H.2 Performance (benchmark, run this phase on an idle machine)

`benchmark_gpu_cpu_perf`, Intel HD 530, a flat grid with two pins, 20 steps, CPU defaults (4 substeps × 6 iterations, **self-collision on**):

| Particles | CPU step (ms) | GPU step + readback (ms) | GPU step (ms, synchronised by the collision-count read) |
|---|---|---|---|
| 784 | 146.6 | 10.1 | 5.3 |
| 2,500 | 461.9 | 12.7 | 2.2 |
| 10,000 | 1,834.7 | 29.2 | 4.8 |
| 24,964 | 4,583.2 | 56.9 | 10.7 |

The benchmark's "End Speedup" column (28–427×) **is not a like-for-like comparison**:
- the CPU runs self-collision, which the GPU lacks;
- the CPU time is far above the production garment step (about 60 ms per frame for the 1,143-particle boxer briefs at 8 substeps with body collision);
- the GPU path converges much more slowly per iteration (section 3.4 of the phase 6 report).

No garment-equivalent speed-up has been measured.

### H.3 Recommendation

Option A (keep as an experimental legacy-shell backend, off by default, labelled as not equivalent). Decide between B (deprecate) and C (full GPU garment solver) only against a product requirement and an agreed GPU acceptance basis. Details: [`GPU_BACKEND_ARCHITECTURE_DECISION.md`](GPU_BACKEND_ARCHITECTURE_DECISION.md). Nothing was removed or rewritten.

## I. Independent status

| Item | Status | Basis |
|---|---|---|
| Spin penetration metric integrity | **VERIFIED** | Formula from source; denominator constant (1090) per frame and across all logs; IDs traced; no eligibility or filtering change |
| Acceptance metric integrity | **VERIFIED** (no defect; three documented design properties) | Section C |
| Numerical repeatability | **VERIFIED** | Byte-identical repeats |
| Acceptance-gate robustness | **NUMERICALLY_SENSITIVE** | 4/33 gated rows flip across the arithmetic ensemble; 6 rows across 11 builds; 13 rows near a limit |
| FMA robustness | **FAIL** under contraction; **VERIFIED** with `-mfma -ffp-contract=off` | Section E |
| Cross-build reproducibility | **VERIFIED** (bitwise) for GCC 12.2 `-O0`/`-O2`/`-O3`, `-mfma -ffp-contract=off`, Clang 15 `-O2`; **FAIL** with contraction on | Section E |
| CPU reference equivalence | **VERIFIED** (GCC and Clang without contraction; Clang with `-mfma` also passes; GCC `-mfma` fails) | Reference test |
| CPU optimized-path correctness | **VERIFIED** against the references | Reference test |
| GPU backend capability | **NOT_IMPLEMENTED** for self-collision, friction, seams and mesh body; the kernels present are verified | Phase 6 |
| CPU/GPU numerical parity | **FAIL** (whole system); kernels **VERIFIED** | Phase 6 |
| BoxerBriefs stretch | **FAIL** (robust, all 11 clips, all builds) | Section F |
| BoxerBriefs Spin penetration | **FAIL**, **NUMERICALLY_SENSITIVE** | Section B |
| Avatar deformation validity | **NOT_TESTED** against measurement; collapsing crease triangles indicate a known limitation | Section F.1, roadmap |
| Physical knit calibration | **PENDING** (no measurements) | Roadmap |
| Physical garment calibration | **PENDING** | Roadmap |
| GPU architecture decision | **PENDING** (recommendation made; approval needed) | ADR |
| Full repository regression | **PASS** (122 passed, 1 expected failure, 1 disabled; every physics metric line bit-identical to phase 6) | Section I.1 |

### I.1 Full repository regression (2026-11-23)

Clean full build of the working tree: rc 0, 1,186 s, 124 tests registered. CTest run: 9,679 s.

| Result | Count | Tests |
|---|---|---|
| Passed | 122 | — |
| Failed | 1 | `test_boxer_briefs_motion_cloth`, the known BoxerBriefs stretch and Spin failure (sections B and F), unchanged from phase 6 |
| Not run (disabled) | 1 | `test_backend_client_live_server`, disabled by design (needs a live server) |
| Skipped / timed out | 0 | — |

Comparison with the phase 6 full run, over every `METRIC`, `SAREE`, `FAIL` and `NOTE` line in 68 test logs (1,897 lines), with timing fields removed:
- **Every physics metric line is bit-identical.**
- The only differences are in `test_layered_outfit`: async-build telemetry (UI poll count and wall-clock phase end times). These are scheduling-dependent and already varied between phases 5 and 6. `identical_to_sync=1` holds in both runs.
- `GATE_ROW` classes are unchanged: 80 PASS, 21 PASS_NEAR_LIMIT, 16 FAIL_NEAR_LIMIT, 47 FAIL.
- No `NOTE` (stale waiver) lines.
- No `PENTRACE` output: the penetration trace added to `MotionClothHarness.h` is off unless `CLO3D_PENETRATION_TRACE` is set, and it does not change any computed value.
