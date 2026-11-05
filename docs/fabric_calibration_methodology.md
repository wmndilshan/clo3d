# XPBD Fabric Parameter Calibration Methodology

> **STATUS: METHODOLOGY_DEFINED — NOT_EXECUTED** (Sections 1-6 below only)
> Sections 1 through 6 of this document specify an **aspirational** mathematical
> formulation, optimization algorithm (global grid/LHS search + Nelder-Mead/Brent's
> method), and validation pipeline (Cusick drape out-of-sample test). **None of
> this has been implemented.** No physical calibration has been executed under
> this specific methodology because physical laboratory test measurements
> matching its assumptions have not been acquired.
>
> **This document previously did not describe what is actually implemented and
> running in the codebase today** (`cpp/physics/FabricCalibrationOptimizer.h`),
> which is a different, simpler pipeline. Section 0 below documents that real,
> current implementation. Do not read Sections 1-6 as a description of current
> behavior — they are a design document for a methodology that was never built.

---

## 0. ACTUAL CURRENT IMPLEMENTATION (P1 Phase 5, 2026-09-20)

This section documents `cpp/physics/FabricCalibrationOptimizer.h::FabricCalibrationOptimizer::calibrate()`
exactly as implemented — traced directly from source, not from intent.

### 0.1 Optimization Algorithm

**Deterministic coordinate descent**, not Nelder-Mead and not log-space search
(contrary to Section 4 below, which describes the *aspirational*, unimplemented
method). Each outer pass optimizes one parameter at a time over a fixed
4-candidate grid: `{param×(1−f), param, param×(1+f), param×(1+2f)}`, keeping
whichever candidate minimizes training loss, then moving to the next
parameter. This is a real, legitimate, deterministic local optimizer — it is
not scientifically invalid, but it is a local pattern search around the
initial value, not a global search.

- **Candidate generation**: exactly 4 points per parameter per pass, as above.
- **Step size**: `f = 0.15/(1+iter)` for stretch parameters, `f = 0.20/(1+iter)`
  for bending parameters — shrinks each outer iteration.
- **Parameter bounds**: `OptimizerParameterBounds` — stretch ∈ [10, 10000] N/m,
  bending ∈ [1e-7, 1e-2] N·m, shear ∈ [5, 5000] N/m (shear bounds exist but
  are never searched — see §0.3).
- **Stopping condition**: `|prevLoss − currentLoss| < 1e-4`, or `maxIterations`
  (caller-supplied; typical callers use 5-15).
- **Objective**: weighted mean squared relative error on training targets only
  (`computeLoss`, trainingOnly=true).
- **Determinism**: fully deterministic — no randomness anywhere in the file.
  Two independent `calibrate()` calls on identical input produce identical
  output (verified by `test_joint_jacobian_deterministic_and_isolated`).

### 0.2 Initialization Behavior

**Every parameter is initialized directly from the specimen record's own
reported value** (`initializeParameters()`): `stretch_warp_N_m` from the
record's warp tensile modulus, `bending_warp_Nm` from the record's warp
flexural rigidity, and likewise for weft. `shear_stiffness_N_m` is initialized
to a fixed struct default (250.0 N/m) since no shear measurement is ever
read from the record (see §0.3). This means the optimizer's search begins
already very close to the value it is being evaluated against for the
parameters it actually touches (warp stretch, warp bending) — a real
methodological limitation: the search is closer to "confirm the forward
simulator reproduces its own input near that input" than a blind search.

### 0.3 What Is Actually Optimized, Fixed, or Unidentifiable

| Parameter | Behavior |
|---|---|
| `stretch_warp_N_m` | Optimized every run (`FITTED`) |
| `bending_warp_Nm` | Optimized every run (`FITTED`) |
| `stretch_weft_N_m` | Initialized from the record's own weft measurement, but **only optimized if a weft target is flagged `is_training`** — which never happens in the current target-construction code (weft is always `is_training=false`). In practice always `FIXED`, not `FITTED`. |
| `bending_weft_Nm` | Same as above — always `FIXED` in practice. |
| `shear_stiffness_N_m` | **Never optimized, never initialized from a measurement** (`FabricSpecimenRecord::shear` exists as a struct field but is never populated by the JSON parser, and none of the 4 files in `data/fabrics/` contain a shear measurement). No `CalibrationTarget` of type `BIAS_EXTENSION_SHEAR`/`ASTM_D5035_BIAS_SHEAR` is ever constructed by `calibrate()`, so `evaluateTarget()`'s shear-handling branch is dead code from `calibrate()`'s perspective. Always reported `UNIDENTIFIABLE` — see §0.6. |

As of 2026-09-20, `CalibrationRunReport::parameter_status` reports this
explicitly (`ParameterCalibrationStatus`: FITTED / FIXED / UNIDENTIFIABLE /
NOT_AVAILABLE) instead of presenting all five parameters symmetrically.

### 0.4 Validation Protocol — Precise Terminology

Three distinct things must not be conflated (a prior version of this pipeline
did, under one name, `held_out_validation_passed`):

- **`fit`**: the coordinate-descent result on training targets (warp stretch,
  warp bending). Real, but starts near the answer by construction (§0.2).
- **`untouched_parameter_stability`** (`CalibrationRunReport::untouched_parameter_stability_passed`):
  checks whether fitting the training parameters caused loss against the
  *untouched* (weft) parameters to worsen by more than 10%. Since the weft
  parameters are initialized from their own true measurement and never
  touched, this is closer to a regression-safety check than a generalization
  test — see `test_negative_control_untouched_parameter_stability` for proof
  the check has real detection power for that narrower purpose.
- **`independent_specimen_holdout`**: **not implemented, and not currently
  possible with the available data.** Only 2 of the 4 files in
  `data/fabrics/` are non-synthetic (`CSIRO_FAST_WOOL_SUITING_W01`,
  `TRI_KES_COTTON_TWILL_79`) — too few specimens for a statistically
  meaningful specimen-level split. More fundamentally, even with more
  specimens, cross-specimen holdout is not the right experimental design
  for calibrating per-specimen material constants: each fabric has its own
  true warp/weft/bending values, and there is no shared cross-fabric
  function whose generalization a holdout would test. `calibration_report.json`
  now reports `independent_specimen_holdout_available: false` with this
  reason explicitly, rather than silently omitting the concept.
- **`physical_validation`**: kept strictly separate from both of the above.
  Gated by `physical_validation_achieved`, which requires verified
  provenance, protocol comparability, a non-synthetic specimen, and
  untouched-parameter stability — currently `false` for every specimen in
  the repository, for documented reasons (see `physical_validation_status_reason`).

### 0.5 Sensitivity Methodology

Two, kept separate and neither claimed as more than it is:

1. **OAT (one-at-a-time) sensitivity** (`parameter_sensitivities`, unchanged
   since before this phase): local, log-normalized finite difference
   `dLoss/d(ln p)` at ±5%, one parameter perturbed at a time with all others
   held at their fitted value. Cannot detect correlation between parameters.
2. **Joint local Jacobian** (`joint_sensitivity`, added P1 Phase 5): a
   per-target (not just aggregate-loss) finite-difference Jacobian across
   all 5 parameters, plus pairwise cosine-similarity between parameter
   columns as a near-collinearity indicator. **Also local, also evaluated at
   a single point** — explicitly documented in `JointSensitivityJacobian::methodologyNote`
   as NOT a global identifiability proof. It can reveal that two parameters
   move every observable in near-identical proportion at the fitted point
   (confounded there); it cannot prove they are identifiable or unidentifiable
   everywhere.

### 0.6 Known Identifiability Limitations

- `shear_stiffness_N_m` is structurally unidentifiable from this pipeline —
  not merely "hard to fit," but literally never connected to any constructed
  observable. Fixing this requires either (a) a genuine picture-frame/bias-extension
  shear benchmark with independent transverse-edge constraints (not the
  current `runBiasExtension()`, which is a rotated uniaxial pull — see its
  own documentation in `FabricCalibrationBenchmarks.h`), or (b) a true
  material-frame shear constraint distinct from the current diagonal-distance
  formulation (see `XPBDClothSolver::OrthotropicMaterialInput::shear_stiffness_N_m`'s
  documentation).
- Weft stretch/bending are measured but never fit against an independent
  process — they are copied from the record and left untouched.
- No independent-specimen validation currently exists or is achievable with
  the 2 real specimens on hand (§0.4).

---

## 1. Problem Formulation

In Extended Position Based Dynamics (XPBD, Macklin et al. 2016, 2021), elastic material behavior is governed by **generalized compliance** $\alpha$, which represents the inverse of physical stiffness ($\alpha = 1/k$). The constraint equation at each substep $h$ is:

$$\Delta \lambda = \frac{-C(\mathbf{x}) - \tilde{\alpha} \lambda}{\sum_i w_i |\nabla C_i|^2 + \tilde{\alpha}}$$

where $\tilde{\alpha} = \frac{\alpha}{h^2}$ is the time-step-scaled compliance, and $w_i = 1/m_i$ are the inverse particle masses.

### 1.1 The Non-Equivalence of XPBD Compliance and Continuum Moduli
XPBD compliance $\alpha$ is **not** Young's modulus $E$ or bending rigidity $EI$. Specifically:
1. **Mesh Resolution Dependency:** A discrete triangular mesh approximates continuous strain energy via discrete edge springs and dihedral hinges. As mesh density increases, total edge stiffness scales non-linearly with edge length and area tessellation.
2. **Time-Step & Substepping Coupling:** While XPBD is formally time-step independent in the limit of infinite iterations, practical fixed-iteration solvers ($S=4, I=6$) retain residual iteration-count dependencies.
3. **Geometric Coupling:** Bending deformation induces in-plane membrane stretching, and membrane tensions stiffen out-of-plane bending (geometric stiffening).

Consequently, **analytical closed-form conversion from $(E, \nu, EI)$ to $(\alpha_{\text{dist}}, \alpha_{\text{bend}})$ does not exist for arbitrary discrete triangle meshes**. Material parameters must be determined through **inverse simulation optimization** against experimental boundary value problems.

---

## 2. Inverse Optimization Framework

Let $\boldsymbol{\theta} \in \mathbb{R}^p$ denote the vector of simulator material parameters:

$$\boldsymbol{\theta} = \begin{bmatrix} \log_{10}(\alpha_{\text{stretch}}) \\ \log_{10}(\alpha_{\text{bend}}) \end{bmatrix}$$

Because compliance spans multiple orders of magnitude ($10^{-12}\,\text{m/N}$ to $10^{-1}\,\text{m/N}$), optimization is conducted strictly in **log-space** to maintain numerical conditioning.

### 2.1 Multi-Objective Loss Function

The calibration objective minimizes normalized mean-squared deviation across decoupled physical regimes:

$$\mathcal{J}(\boldsymbol{\theta}) = w_s \mathcal{J}_{\text{stretch}}(\alpha_{\text{stretch}}) + w_b \mathcal{J}_{\text{bend}}(\alpha_{\text{bend}} \mid \alpha_{\text{stretch}})$$

#### Stretch Objective (Uniaxial Extension)
$$\mathcal{J}_{\text{stretch}}(\alpha_s) = \frac{1}{K} \sum_{k=1}^{K} \left( \frac{\Delta L_{\text{sim}}(F_k; \alpha_s) - \Delta L_{\text{exp}}(F_k)}{\Delta L_{\text{exp}}(F_k)} \right)^2$$
where $\Delta L_{\text{exp}}(F_k)$ is measured specimen elongation under tensile force $F_k$, and $\Delta L_{\text{sim}}$ is the settled elongation of an identically dimensioned simulated mesh ($200 \times 50\,\text{mm}$, $L_0 = 100\,\text{mm}$).

#### Bending Objective (Cantilever Deflection Profile)
$$\mathcal{J}_{\text{bend}}(\alpha_b) = \frac{1}{M} \sum_{m=1}^{M} \left( \frac{y_{\text{sim}}(x_m; \alpha_b) - y_{\text{exp}}(x_m)}{\max_j |y_{\text{exp}}(x_j)|} \right)^2 + w_{\text{tip}} \left( \frac{y_{\text{sim}}^{\text{tip}} - y_{\text{exp}}^{\text{tip}}}{y_{\text{exp}}^{\text{tip}}} \right)^2$$
where $y_{\text{exp}}(x)$ is the digitized 2D centerline profile of a hanging cantilever strip under gravity, and $y_{\text{sim}}(x)$ is the settled equilibrium profile from `XPBDClothSolver`.

---

## 3. Decoupled Two-Stage Calibration Strategy

To eliminate parameter entanglement and guarantee parameter identifiability, calibration must proceed sequentially:

```
+-------------------------------------------------------------+
| STAGE 1: Tensile Stretch Calibration                        |
| - Virtual Specimen: 100 x 50 mm flat strip                  |
| - Boundary Conditions: Top edge pulled, no gravity (g = 0)  |
| - Bending constraints have ZERO strain work (flat surface)  |
| - Solve: alpha_stretch* = argmin J_stretch(alpha_stretch)   |
+-------------------------------------------------------------+
                              |
                              v
+-------------------------------------------------------------+
| STAGE 2: Cantilever Bending Calibration                     |
| - Virtual Specimen: 200 x 25 mm strip, clamped at base      |
| - Set alpha_stretch = alpha_stretch* (fixed)                |
| - Real gravitational load (g = -9.81 m/s^2) using real GSM  |
| - Solve: alpha_bend* = argmin J_bend(alpha_bend)            |
+-------------------------------------------------------------+
                              |
                              v
+-------------------------------------------------------------+
| STAGE 3: Out-of-Sample 3D Validation                        |
| - Virtual Specimen: 300 mm circular cloth on 100 mm pedestal|
| - Evaluate Cusick Drape Coefficient error                   |
| - Pass criterion: Drape coefficient error < 10%             |
+-------------------------------------------------------------+
```

### Why Decoupling is Mathematically Essential
In a 1D tensile strip lying in a plane with no lateral or out-of-plane forces, all dihedral angles remain exactly $0.0\,\text{rad}$. Bending constraints produce identically zero constraint violation ($C_{\text{bend}} = 0$) and zero Lagrange multiplier ($\lambda_{\text{bend}} = 0$). Therefore:

$$\frac{\partial \mathcal{J}_{\text{stretch}}}{\partial \alpha_{\text{bend}}} \equiv 0$$

Stage 1 uniquely identifies $\alpha_{\text{stretch}}$ without contamination from bending parameters. Once $\alpha_{\text{stretch}}$ is fixed, Stage 2 optimizes $\alpha_{\text{bend}}$ on the cantilever bending test.

---

## 4. Optimization Algorithm

Because XPBD solves a sequence of non-linear projection iterations with unilateral contacts and clamping thresholds, the objective function $\mathcal{J}(\boldsymbol{\theta})$ contains high-frequency non-smooth gradients. Derivative-free optimization is therefore preferred over naive gradient descent:

1. **Global Exploration (Grid / Latin Hypercube Sampling):**
   * Coarse log-scale sweep: $\log_{10} \alpha \in [-12, -1]$ in steps of $1.0$.
   * Identifies the local convex basin.
2. **Local Refinement (Nelder-Mead Simplex / Brent's Method):**
   * 1D bounded minimization (Brent's method) along log-scale compliance for Stage 1.
   * 1D bounded minimization for Stage 2.
   * Convergence tolerance: $|\Delta \log_{10} \alpha| < 10^{-3}$ (0.1% parameter variation).

---

## 5. Out-of-Sample Generalization & Verification

Fitting alone does not guarantee physical validity; the fitted parameters must generalize to complex 3D deformation modes not used during calibration.

### 5.1 The Cusick Drape Test (BS 5058 / ISO 9073-9)
* **Geometry:** A circular fabric specimen of diameter $D_1 = 300\,\text{mm}$ supported concentrically by a rigid horizontal disc of diameter $D_2 = 180\,\text{mm}$.
* **Deformation:** The unsupported annulus falls freely under gravity, creating multi-wavelength radial folds (flutes) that simultaneously engage warp stretch, weft stretch, shear, and anisotropic bending.
* **Metric — Drape Coefficient ($DC$):**
  $$DC = \frac{A_{\text{projected}} - \pi R_2^2}{\pi R_1^2 - \pi R_2^2} \times 100\%$$
* **Acceptance Criteria:**
  * $|\text{DC}_{\text{sim}} - \text{DC}_{\text{exp}}| \le 5.0\%$
  * Number of drape nodes (wave count) matches experimental observation $\pm 1$ fold.

---

## 6. Execution Roadmap & Next Steps

When physical test specimens are tested per `docs/fabric_measurement_protocol.md`, execute the calibration pipeline as follows:

1. **Populate Dataset:** Place experimental CSVs into `data/fabrics/<fabric_id>/`.
2. **Implement Calibration CLI:** Implement `tools/calibrate_fabric.py` (or C++ equivalent) loading the CSVs, instantiating `XPBDClothSolver`, and executing the two-stage Nelder-Mead search.
3. **Update Manifest:** Write fitted parameters into `data/fabrics/<fabric_id>_calibrated.json`.
4. **Run Benchmark Suite:** Re-run `test_physical_calibration_benchmark.exe` with the calibrated parameters and verify status progression from `NOT_VALIDATED` to `PHYSICALLY_CALIBRATED`.
