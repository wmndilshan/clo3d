# GPU/CPU solver verification, acceptance-gate robustness, boxer briefs residual failure (2026-11-22)

Follows [`SHARED_SOLVER_REGRESSION_ATTRIBUTION.md`](SHARED_SOLVER_REGRESSION_ATTRIBUTION.md). Nothing in this phase changes the CPU solver, a material, a garment, a waiver or an acceptance limit. The new code is a comparison test, two strengthened tests and reporting-only diagnostics.

## 1. Summary

- **CPU reference equivalence.** The three repaired paths are intact. The reference test is now stricter:
  - it compares every pass and iteration, not only the end state;
  - it adds degenerate inputs;
  - it records the toolchain.

  Bit-identity holds for `-O0`, `-O2` and `-O3`. It **does not hold with FMA contraction** (`-mfma`).
- **GPU backend.** It is a relaxed-Jacobi XPBD solver with fixed-point atomics. It implements:
  - distance constraints;
  - finite-difference bending;
  - a single-sphere body.

  It has no self-collision, no friction, no seams and no mesh-body collision. It runs only the desktop app's legacy demo shell, and with no body collision there. No garment and no motion acceptance test uses it.

  Per-kernel arithmetic agrees with independent double-precision oracles within derived bounds. At production iteration counts it is **not** numerically equivalent to the CPU. In contact it does not converge to the CPU at all.
- **Gate robustness.** The garment motion gates are deterministic and reproducible. They are not robust to rounding:
  - five builds that differ only in floating-point rounding flip the raw outcome of 6 of 33 Accurate rows;
  - FMA contraction alone flips 2 rows.

  New `GATE` / `GATE_ROW` lines report each metric's margin, plus a data-derived NEAR_LIMIT flag. Outcomes are unchanged. A policy proposal is in section 4.5; it needs approval and was not applied.
- **Boxer briefs.** The stretch failure is robust: all 11 clips, in every one of 9 builds. It is pose-driven:
  - it tracks the body-surface strain beneath the cloth;
  - it disappears without body contact;
  - matched static poses give the same value.

  Part of it (0.02–0.04) is iteration truncation. The Spin penetration figures (1.5% in section 14, 2.11% now) are two members of a rounding ensemble that spans 1.10–2.11%. **No regression.** More than half the Spin penetration is the forearms and hands sweeping into the cloth at the hips.
- **Sarees.** The second fixed-code run of Nivi and Kandyan is byte-identical to the first; both pass.

## 2. CPU reference equivalence

**Review of `test_optimised_paths_bitwise_match_reference`** (`cpp/physics/tests/test_xpbd_cloth.cpp`):

| Question | Finding |
|---|---|
| Are the references independent? | Yes. They are separate code in the test, not calls into the optimised functions:<br>- self-collision: the original `unordered_map` grid;<br>- bending: the division-form expressions;<br>- distance: the textbook XPBD update.<br>One shared input: the self-collision reference uses the solver's own `structurallyAdjacent` set. That set is the original data structure; the optimised path uses its own adjacency table, so the two remain independent. |
| Are they faithful to the code before the refactors? | Established indirectly: the build with all four attribution switches restoring the `HEAD` forms reproduces `HEAD` bit-for-bit on five garments (previous phase). |
| Are all three paths covered? | Yes. |
| Are intermediate results compared? | Now yes, after every self-collision pass, every bending iteration and every distance iteration. Positions and multipliers are compared with `memcmp`. Before this phase only the end state was compared. |
| Edge cases | Pinned particles, particles within one ulp of a cell boundary, dense contact, and compliances where `1/(1/x) != x`. Added in this phase:<br>- coincident particles (distance 0) and particles 1e-10 m apart;<br>- a collinear wing (zero normal);<br>- near-flat (acos ≈ 1) and near-closed (acos ≈ −1) hinges. |
| Is it deterministic? | Fixed seed (`mt19937(20261122)`). |
| Is the toolchain recorded? | Now yes: `BUILD compiler="12.2.0" optimize=1 fma_isa=0 fast_math=0 flt_eval_method=0 sse_math=1`. |

**Toolchain dependence**, from out-of-repo builds of the same source (`D:\clo3d-flags`):

| Build | Reference test | Shorts, boxer shorts, briefs, boxer briefs: metric lines against `-O2` |
|---|---|---|
| RelWithDebInfo `-O2` (production) | pass | (reference) |
| `-O3` | pass | bit-identical |
| Debug `-O0` | pass | bit-identical (7–10× slower) |
| `-O2 -mfma` (GCC contracts `a*b+c` into FMA by default) | **fails** (bending check) | different trajectories:<br>- shorts fails Dance turn (0.198 → 0.205);<br>- boxer shorts fails Jump (0.193 → 0.201);<br>- boxer briefs Spin 14/1090 |

With FMA, the optimised and reference expressions are contracted differently in their different inlining contexts. Bit-identity is therefore a property of the same compiler, the same flags and an ISA without FMA. It is not cross-compiler equivalence, not CPU/GPU parity, and not physical accuracy.

## 3. GPU backend

### 3.1 Environment

- GPU: Intel HD Graphics 530.
- OpenGL 4.3.0, driver build 31.0.101.2111.
- GLSL 4.30.
- Compute shaders available. Max work group size 1024×1024×64, 1024 invocations. 16 SSBO bindings.
- All 7 shaders compile and link.
- Every registered GPU test ran on the GPU (suite: 0 skipped). They use `SKIP_RETURN_CODE` 125, so a missing GPU would show as skipped, not passed.

### 3.2 Inventory

| Item | Implementation |
|---|---|
| Entry points | `GPUXPBDClothSolver::init / step / readback` (`cpp/physics/GPUXPBDClothSolver.h`). The caller creates the context (GLFW hidden window, core profile 4.3). |
| Shaders | `cpp/shaders/cloth/`:<br>- `xpbd_predict`<br>- `xpbd_distance` (linear, nonlinear tensile curves, orthotropic blend)<br>- `xpbd_bending`<br>- `xpbd_body_collision`<br>- `xpbd_apply_corrections`<br>- `xpbd_integrate`<br>- `xpbd_normals`<br>All use 256-wide work groups. |
| Buffers | 15 SSBOs:<br>- 0–3: positions, previous positions, velocities, inverse mass;<br>- 4: distance constraints (48-byte struct);<br>- 5–6: correction accumulator (int32 ×3) and count;<br>- 7: bending constraints;<br>- 8: collision counter;<br>- 9–11: triangles and normals;<br>- 12–13: multipliers;<br>- 14: valence. |
| Solve | Per substep: predict, then per iteration:<br>- distance and bending accumulate corrections atomically (fixed point, 1e7 quanta per m, round to nearest);<br>- sphere projection;<br>- apply corrections.<br>Then integrate. Barriers between dispatches; `GL_ALL_BARRIER_BITS` before readback. |
| Weighting | Mode 2 (default): per-constraint relaxation r = 1 / max valence of its free vertices, applied to both the multiplier and the correction. Modes 0 and 1 are kept for diagnostics. |
| Determinism | Integer atomics are order-independent, so runs are bitwise repeatable (measured). |
| Fallbacks | `init` returns false, with a message, if there is no compute context or if a shader fails to compile or link. The desktop app then uses the CPU. |
| Where it runs | Desktop `SimulationSession`, `GarmentKind::LegacyShell` only. No `setBodyCollisionSphere` call is made there. Sewn garments, motion tests and acceptance gates are CPU only. |

### 3.3 Feature matrix

| Feature | CPU | GPU | Equivalent | Verified |
|---|---|---|---|---|
| Distance constraints (linear) | Gauss-Seidel, `c.compliance` | Relaxed Jacobi, `c.compliance` | Same update per constraint; different iteration order | Kernel within derived bound (K1) |
| Nonlinear / orthotropic distance | Yes | Yes (8-knot curves) | Same intent | Not tested here (no garment uses both) |
| Bending | Analytic gradient in production; FD available | FD gradient, h = 1e-4 m, float32 | Same constraint and update; different gradient | K2: within 1.5e-4 relative for θ ≥ 0.01 rad |
| Self-collision | Spatial hash, minimum separation | **Not implemented** | No | C6 |
| Body collision | `DeformableBodyCollider` (skinned mesh, BVH) via `substepHook` | **Single sphere**, inside each Jacobi pass | No (different body and ordering) | C7, C8 |
| Friction | `DeformableBodyCollider` (friction reference) | **Not implemented** | No | — |
| Seams | `solveSewing` | **Not implemented** | No | — |
| Attachments, tethers | Yes | **Not implemented** | No | — |
| Compliance | `alphaTilde = compliance / h²` | Same | Yes | K1 |
| Substeps | Yes | Yes | Yes | |
| Iterations | Per substep; adaptive mode optional | Per substep | Same count; different convergence per iteration | C3–C8 |
| Velocity reconstruction | `(x − x_prev) / h` | Same | Yes | K1 velocity error = position error / h |
| Warm start | Optional, off | Optional, off | | |

### 3.4 Controlled comparison (`test_gpu_cpu_feature_parity`, new, registered)

Setup:
- identical topology (verified: same edge order, rest lengths, rest angles, compliances, inverse masses);
- identical initial positions and timestep, substeps, iterations and sphere;
- zero initial velocities (the GPU has no velocity upload).

The full output is in the test log.

| Case | Result |
|---|---|
| K1: distance kernel, 192 constraints, 1 iteration, against a double-precision Jacobi oracle | Max error 9.8e-8 m (mode 0) and 1.03e-7 m (mode 2), against \|dx\| up to 7.1e-3 m. Error/bound: 0.93 and 0.91.<br>The bound is derived, not tuned: 0.5 quantum per contribution, plus GLSL operation precision (16 ULP of the contribution), plus one float32 rounding.<br>Velocity error 4.7e-5 m/s = position error / h.<br>For context, CPU Gauss-Seidel versus GPU Jacobi differs by up to 2.8e-3 m after one iteration: that is iteration order, not an error. |
| K2: bending kernel, one hinge, tip free, θ = 0.001–3 rad, against a double-precision analytic oracle | GPU magnitude error ≤ 1.5e-4 relative for θ ≥ 0.01 rad; direction error ≤ 4e-4 rad.<br>At θ = 0.001: −2.5%, as the CPU analytic path (−2.3%) and the CPU FD path (−2.1%). The constraint value itself (float32 `acos` near 1) limits all three, not the GPU. |
| C3: hanging ribbon 2×16 | GPU − CPU position RMS at 6 / 20 / 60 / 200 iterations: 6.5e-2 / 3.1e-2 / 3.4e-2 / 5.4e-3 m. CPU self-spread is 2.8e-2. Converges, not monotonically (the swing phase changes with iteration count).<br>**At 6 iterations, GPU stretch p95 is 7.1%; the CPU's is 0.65%.** |
| C4: patch 10×10 | RMS 9.3e-2 / 4.8e-2 / 6.6e-3 / 6.8e-3 m against a CPU spread of 7.9e-3. Converges (non-monotone between 60 and 200).<br>**At 6 iterations, GPU stretch p95 is 11.2%; the CPU's is 0.08%.** |
| C6: self-collision fold | CPU: 3 pairs closer than 2r, minimum separation 7.5 mm. GPU: not implemented (no enforcement; its result is only coincidentally separated). |
| C7: quasi-plane (5 m sphere) | No penetration on either side. The GPU − CPU difference **grows** with iterations (1.9 → 4.6 mm) and stays above the CPU spread.<br>GPU particles stay inside the clearance band (contact count 100 against 30). Cause: the projection happens before the Jacobi corrections are applied. |
| C8: rising sphere into a pinned patch | Constant 8.5 mm RMS difference from 20 to 200 iterations. Stretch p95: CPU 14.7%, GPU 12.8%.<br>**Contact ordering differs, so this is not CPU parity.** |
| Repeatability | GPU and CPU are each bitwise repeatable, including in contact. |
| Run time | The GPU is slower than the CPU on these small scenes (dispatch overhead). |

Classification:
- **Kernel arithmetic:** verified (distance, bending, velocity update).
- **System parity:** converges toward the CPU at high iteration counts without contact. Not at production iteration counts. Not in contact.
- **Missing features** (no numerical comparison possible): self-collision, friction, seams, mesh-body collision.
- **Physical accuracy:** not established by any of this.

## 4. Acceptance-gate robustness

### 4.1 Metric audit (`MotionClothHarness.h`, `SareeMotionHarness.h`, `GarmentSimulation::strain`)

| Metric | Definition |
|---|---|
| Stretch p95 | Over **all** distance constraints (every mesh edge, triangle diagonals included; sewing excluded). e = max(0, (\|x1 − x2\| − L0) / L0), with L0 the flat-pattern rest length (degenerate L0 clamped to 1e-9). Order statistic floor(0.95·(n−1)) via `nth_element` (deterministic). Every frame, worst frame. |
| Penetration fraction | Particles with signed distance < 0 against the collider the cloth uses (overlap-culled hull, **zero thickness**; the cloth's own 8 mm clearance is not counted), divided by the free, finite particles. Worst frame. |
| Depth | Max −signed distance, worst frame. |
| Seam gap | `GarmentSimulation::maxSeamGap()`, worst frame. |

All frames are included, the crossfade from the fitting pose too. Comparisons use raw floats (`<=`), with no rounding before the threshold. Waivers apply after aggregation, by setting the named metric's limit to 1e9 for that row only. Each metric's definition matches its documented meaning.

**Defect in the reporting only:** `%.3f` printing hid the margins (0.2004 printed as "0.200" and failed). The worst-frame times were recorded but never printed. Both are fixed by the `GATE` lines.

### 4.2 Reproducibility

The same binary and inputs always give the same output:
- boxer briefs Spin, 3 runs plus the suite: byte-identical;
- Nivi and Kandyan, 2 runs each: byte-identical;
- shorts, boxer shorts and briefs, 2 runs: identical;
- the GPU solver: bitwise repeatable.

**NONDETERMINISTIC: none found.**

### 4.3 Rounding-sensitivity ensemble

Five builds of identical physics that differ only in the rounding of three solver paths (all, none, SELFCOL, DIST, BEND; previous phase):

| Metric | Per-row range: median | p90 | max (shorts, boxer shorts, briefs; 66 rows) |
|---|---|---|---|
| Stretch p95 | 0.008 | **0.015** | 0.040 |
| Penetration fraction | 0.0018 | **0.0054** | 0.0107 |
| Depth (mm) | 1.1 | **3.25** | 5.3 |
| Seam gap (mm) | 0.51 | **1.21** | 4.29 |

**6 of 33 Accurate rows flip their raw outcome across the ensemble:**

| Row | Stretch values | Penetrating counts |
|---|---|---|
| shorts Squat | 0.189–0.203 | |
| shorts Spin (waived) | | 16–28 |
| shorts Dance step | 0.192–0.204 | |
| boxer shorts Spin | | 17–23 |
| briefs Spin (waived) | | 11–14 |
| briefs Dance turn | 0.196–0.203 | |

**Correction (phase 7, [`ACCEPTANCE_METRIC_INTEGRITY_AND_VALIDATION_READINESS.md`](ACCEPTANCE_METRIC_INTEGRITY_AND_VALIDATION_READINESS.md) section D.3).** This count is the **raw** outcome, without waivers and from the 3-decimal printed values. Counted from the variants' own gated `FAIL` lines, **4 of 33** gated rows flip: shorts Squat and Dance step, boxer shorts Spin, briefs Dance turn. The two Spin rows of shorts and briefs flip only in their waived penetration fraction.

These rows are **NUMERICALLY_SENSITIVE**. Boxer briefs across the 5 ensemble members plus FMA:
- stretch p95 ≥ 0.211 in every clip of every build;
- Spin penetration 12–23 of 1090 (1.10–2.11%);
- fit p95 8.77–9.58%.

FMA contraction (section 2) is a sixth perturbation, with the same magnitude.

**Interpretation.** A documented waiver value is a property of one rounding trajectory, not a physical constant. The shorts Spin waiver, 28/1121, is `HEAD`'s trajectory; the other four members give 16–18.

### 4.4 Threshold-distance diagnostics (implemented, reporting only)

`cpp/fitting/tests/GateMargins.h` is used by `test_new_garment_motion_cloth` and `test_saree_motion_cloth`. For every gated metric of every row it prints:

```
GATE <tag> clip="<clip>" metric=<name> value=<v> limit=<l> abs_margin=<l-v> rel_margin=<(l-v)/l> status=PASS|FAIL|WAIVED band=<b> near_limit=0|1|unknown time_s=<worst frame> region=<panel/segment>
GATE_ROW <tag> clip="<clip>" gated=0|1 outcome=PASS|FAIL class=PASS|FAIL|PASS_NEAR_LIMIT|FAIL_NEAR_LIMIT
```

- `outcome` is the test's own decision, waivers included.
- `class` adds NEAR_LIMIT without changing PASS or FAIL.
- The band is the p90 of section 4.3. Saree-specific metrics (under-blouse, tuck, pallu) have no measured band and are printed as `unknown`.
- Regions: the pattern panel with the highest panel p95 at the worst-stretch frame, and the body segment holding most penetrating particles at the worst-count frame.
- The METRIC lines are unchanged.

### 4.5 Policy proposal (needs approval; NOT applied)

1. **Keep** the limits and the PASS/FAIL rule exactly as they are.
2. **Report** NEAR_LIMIT per row (done).
3. **Add a rounding-robustness check as a separate, non-gating report.** Run the gated garments on an ensemble of rounding-equivalent builds (for example the production build plus `-mfma`, or the attribution switches). Classify a row NUMERICALLY_SENSITIVE when its outcome differs across members.
4. **Review waivers** against the ensemble: record the range, not one trajectory's value.
5. **Treat any future solver arithmetic change** (including legitimate optimisations) as re-rolling these rows. Pin new paths with bit-identity tests, as the three repaired paths are, or re-baseline explicitly.

A guard band, a margin requirement or an ensemble-majority gate would change acceptance. Each needs an explicit decision and was not introduced.

## 5. Boxer briefs residual failure

Construction, as reverified:
- fingerprint `40462b5dfd4e413a` (`test_boxer_briefs_garment`), trouser waist line `c47af73500963583`;
- Limits{} (stretch 0.20, fraction 0.02, depth 15 mm, gap 15 mm);
- fit gate 0.10;
- 8 substeps (Accurate), 6 iterations;
- body friction reference on;
- analytic bending, self-collision on.

### 5.1 All 11 clips (Accurate, current build)

| Clip | p95 | Max | Worst t (phase) | Gusset | Band | Thigh | Crotch band | Penetrating | Depth (mm) | Gap (mm) |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 0.219 | 0.59 | 2.48 | 0.313 | 0.166 | 0.249 | 0.203 | 2 | 0.73 | 2.76 |
| Jump | 0.246 | 0.66 | 0.90 | 0.357 | 0.224 | 0.299 | 0.210 | 1 | 0.45 | 4.70 |
| Squat | 0.245 | 0.60 | 1.28 | 0.370 | 0.198 | 0.300 | 0.212 | 8 | 4.50 | 4.04 |
| Spin | 0.241 | 0.62 | 0.82 | 0.442 | 0.198 | 0.303 | 0.198 | 23 (2.11%) | 7.94 | 10.00 |
| Dance step | 0.233 | 0.61 | 3.60 | 0.230 | 0.173 | 0.274 | 0.206 | 0 | 0 | 1.49 |
| Dance mandiya | 0.231 | 0.76 | 3.60 | 0.273 | 0.171 | 0.237 | 0.218 | 5 | 7.02 | 0.85 |
| Dance turn | 0.240 | 0.53 | 3.10 | 0.277 | 0.172 | 0.253 | 0.226 | 0 | 0 | 0.85 |
| Moonwalk | 0.228 | 0.55 | 2.50 | 0.331 | 0.165 | 0.287 | 0.203 | 7 | 7.22 | 3.31 |
| Pop hits | 0.223 | 0.55 | 0.70 | 0.348 | 0.171 | 0.267 | 0.190 | 0 | 0 | 2.13 |
| Pose point | 0.211 | 0.66 | 0.90 | 0.444 | 0.166 | 0.253 | 0.197 | 1 | 1.59 | 0.85 |
| Toe stand | 0.223 | 0.67 | 1.03 | 0.378 | 0.179 | 0.284 | 0.206 | 1 | 0.14 | 1.27 |

- p95 at the end of the crossfade (t = 0.5 s) is 0.190–0.201 in every clip. With the clips' exact first frame held static, p95 is 0.195.
- **Hotspot location.** Of the 2,102 edges above 20% at the gated frames: inner thigh 33%, seat and back hip 20%, front thigh 19%, crotch 9%. By panel: back legs 46%, front legs 32%.
- p99 per panel is in `panels.csv` (diagnostic `diagnostic_boxer_briefs_motion_strain`, out-of-repo evidence).

### 5.2 Spin penetration: 1.5% against 2.11%

| Build | Spin penetrating |
|---|---|
| Section 14 (2026-11-21, working tree with the three rounding changes) | 16/1090 = 1.47% |
| That build reproduced (`none` variant) | **16/1090** |
| Current (repaired, = `HEAD` arithmetic) | 23/1090 = 2.11% (4 identical runs) |
| SELFCOL / DIST / BEND variants | 17 / 12 / 17 |
| `-mfma` | 14 |
| `-O0`, `-O3` | 23 (bit-identical) |

Configuration identical in all runs: same fingerprint and fit, 8 substeps, 6 iterations, friction reference on, the same collider, sampling and aggregation.

**Explained: a rounding re-roll, not a regression.** 2.11% is the largest member of an ensemble spanning 1.10–2.11%. The row is NUMERICALLY_SENSITIVE for penetration and FAILS under the current rule.

At the worst frame (t = 2.48 s) the 23 particles are inside:
- the pelvis surface: 11;
- the forearm and wrist segments (SMPL 18–21): 12.

The arms sweep through the garment region during the turn. Without the arm segments it would be 11/1090 (1.0%); this is attribution only, not a metric change. The penetration is dynamic: 1 particle in the slow static Spin pose, 9 when held after the dynamic run.

### 5.3 Body surface against cloth

| Evidence | Result |
|---|---|
| No body collision (`noCollision=1`) | Cloth p95 0.02–0.10 in every clip (the cloth falls through). The stretch requires body contact. |
| Static envelope (24 poses, slow crossfade, hold, return) | Cloth p95 follows the body-surface edge strain under the garment:<br>- hip flexion 45°: 0.208 against 0.188;<br>- 60°: 0.232 against 0.228;<br>- 90°: 0.308 against 0.316;<br>- squat: 0.359 against 0.364.<br>20% is crossed between 30° and 45° of hip flexion. |
| Spatial coincidence | Hotspot edges sit 6.3–8.2 mm from the body (p5–p75) against an 8 mm collision thickness: in contact. Body tangent-space λ1−1 p95 under the garment at the gated frames: pelvis 0.71, hips 0.29–0.32. Area ratio p05 0.40–0.61, p95 1.43–1.67. |
| Temporal coincidence | Correlation of cloth p95 with body-surface edge strain over the clip: 0.92–0.98 in 8 clips. At the cloth peak, cloth strain is 72–93% of the body-surface strain beneath it.<br>**Dance step, Dance mandiya and Dance turn: −0.11 to 0.33** (but 0.67–0.84 with hip flexion). Body-surface strain does not explain their peaks frame by frame; this remains open. |
| Solver convergence (`iterations=24`, diagnostic only) | p95 falls by 0.02–0.04 (0.180–0.229; 7 of 11 below 0.20). Spin penetration rises to 42/1090, and gaps reach 9 mm. Iteration truncation at the production 6 iterations adds strain. Raising iterations trades stretch for penetration; it is not a justified fix and was not applied. |
| Motion history | Matched clip poses (complete joint transforms at the worst time) give p95 equal to the dynamic run or higher:<br>- Squat 0.250 static / 0.245 hold / 0.245 dynamic;<br>- Spin 0.241 / 0.241 / 0.241;<br>- Jump 0.252 / 0.246 / 0.246.<br>After returning to the fitting pose: 0.093–0.110 (fit 0.093). The static envelope's 90° hip flexion leaves 0.142. |

The body-surface measure is the 2D membrane deformation of the skinned SMPL mesh. It is **not a measured human skin strain**, and not a tissue model.

### 5.4 Classification

- **Stretch:** pose-driven garment strain. Near-stick contact carries the avatar surface deformation, which is 0.46–0.65 λ1−1 under the garment. On top of that, 0.02–0.04 comes from iteration truncation. Robust under every rounding perturbation tried. Not a solver defect, not a collision artifact, not motion history (for Squat, Spin, Jump). Stays PHYSICAL_GARMENT_CALIBRATION_PENDING, because the knit's real tensile response and the body-to-fabric friction are unmeasured. The dance-clip drivers are ROOT_CAUSE_UNRESOLVED.
- **Spin penetration:** NUMERICALLY_SENSITIVE. Dominated by the arm and hand sweep. Fails at 2.11% under the current rule.
- **Remaining physical validation:**
  - knit tensile and recovery curves and fabric-to-skin friction (no measurements exist);
  - a validated soft-tissue or skin-surface reference for the SMPL deformation;
  - garment trials on people.

## 6. Saree reconfirmation

The second fixed-code run (same binary, SHA-256 prefix `04b861033f9ccdfd`, same source and settings) was compared with the first (full suite of 2026-11-22). Every SAREE line, settle line included, is **byte-identical**, timing excluded.

| Style | First run | Second run |
|---|---|---|
| Nivi | pass, 1,970 s | pass, 2,008 s |
| Kandyan | pass, 2,628 s | pass, 2,703 s |

No "remove it" notices. The final full suite is a third run (section 7).

## 7. Full regression

Run on 2026-11-22 from `build-main-post-merge` (GCC 12.2, RelWithDebInfo `-O2`, Intel HD Graphics 530):

```
cmake --build . -j 4                          # exit 0, 2,380 s
ctest --timeout 6000 -j 3 --output-on-failure # exit 8, 9,904 s wall
```

| Count | Value |
|---|---|
| Registered | 124 (123 plus `test_gpu_cpu_feature_parity`) |
| Run | 123 |
| Passed | 122 |
| Failed | 1: `test_boxer_briefs_motion_cloth` (exit 0xc0000409, the failed `CLO3D_CHECK` abort): stretch in all 11 Accurate clips, plus Spin penetration 23/1090 |
| Disabled | 1: `test_backend_client_live_server` (needs a live server; not run, not counted as a pass) |
| Skipped (return code 125) | 0. Every GPU test ran on the hardware context: `test_gpu_cpu_parity` 38 s, `test_gpu_shader_failures` 6 s, `test_gpu_cpu_feature_parity` 80 s |
| Timeouts | 0 |

Longest tests: saree Kandyan 2,850 s, school uniform 2,412 s, saree Nivi 2,121 s, saree over sandal 1,685 s. `test_xpbd_cloth` (with the strengthened reference-equivalence test) took 80 s.

**Reproducibility against the phase 5 run.** The METRIC and SAREE lines of every test were compared with the previous full run, with timing fields excluded. The motion tests of shorts, boxer shorts, briefs, boxer briefs, jeans, blouse, both sarees and school uniform are bit-identical. The remaining differences are wall-clock fields only, such as `fit_ms`, `step_ms`, `measure_ms` and the async-build poll counters (`polls`, `phases`, `ended_at_s`). `identical_to_sync=1` still holds. The new GATE lines do not change any outcome. No `NOTE ... remove it from the known list` line appears, and every waived row exceeds its limit with its documented value.

**GATE classification of the 82 gated (Accurate) rows** (blouse, boxer briefs, boxer shorts, briefs, jeans and shorts 11 each; sarees 8 each):

| Class | Rows |
|---|---|
| PASS | 58 |
| PASS_NEAR_LIMIT | 13: shorts Squat, Dance step, Dance turn (stretch margin +0.0016); boxer shorts Jump, Spin; briefs Jump, Dance turn, Moonwalk; jeans Jump, Moonwalk; Nivi Spin, Dance mandiya (depth margin +0.036 mm); Kandyan Spin |
| FAIL | 9 (boxer briefs) |
| FAIL_NEAR_LIMIT | 2 (boxer briefs Spin penetration −0.0011; Pose point stretch −0.0115) |

NEAR_LIMIT means that at least one metric lies within the rounding-sensitivity band of section 4. It is a robustness flag; it does not change any outcome. The saree under-blouse, tuck and pallu metrics have no measured band and were not assessed.

## 8. Remaining risks

- The acceptance outcome of 6 of 33 rows depends on rounding. Without the section 4.5 policy, any legitimate floating-point change can flip them.
- The GPU solver is not a validated alternative for garments. Its use outside the legacy demo shell would need self-collision, friction, seams, mesh-body collision and convergence at production iteration counts.
- Exactness holds for GCC 12.2, x86-64 SSE math without FMA. ARM, AVX2/FMA builds or another compiler need their own baseline.
- Boxer briefs physical calibration is pending measured data.
