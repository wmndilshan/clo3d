# Close-Fit Knit and Elastic-Binding Materials: Research and Calibration Readiness

Status updated on 2026-11-14, on HEAD `557dac1` plus uncommitted working tree (initial research recorded 2026-11-12). Reconciled with boxer briefs development timeline in `BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md` section 13.

| Label | Status of this work |
|---|---|
| Researched | **yes**: the existing material model, the calibration pipeline and the evidence from the briefs and boxer briefs (section 1) |
| Designed | **yes**: measurement protocol, architecture proposal, coupon harness, policy framework, revalidation plan (sections 2–7) |
| Implemented | **no**: no material, solver, garment or test code was changed |
| Measured | **no**: no specimen was available. No value in this document is a measurement of a close-fit knit or an elastic binding |
| Calibrated | **no** |

The boxer briefs remain **fit-approved, motion-tested, not motion-validated** (`BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md` sections 11 and 13). No limit, waiver, pattern, preset, solver setting or crossfade was changed.

**Main conclusions:**

1. **The current garment material is one isotropic, linear number per triangle: 1,500 N/m.** It is an estimate, not a measurement, and at the garment's mesh, mass and substep it is close to inextensible per projection. Changing it over 20× moves the briefs' motion stretch by a few points in no consistent direction (section 1.3).
2. **The solver already contains most of what a measured knit needs, but the garment path does not use it.** That includes orthotropic warp/weft stiffness, nonlinear tensile curves with compression slack, and a measurement-ingestion schema with an anti-fabrication gate. The garment path (`GarmentSimulation`) calls only the isotropic initialiser, so no garment can yet carry a curve or a direction (section 1.1).
3. **What is missing entirely:** unloading and hysteresis, permanent set, rate dependence, curves on diagonal edges, per-panel grain, and an elastic-binding representation (section 1.2). No knit data exists in the repository; the two "real" records are wovens taken from the literature and marked `UNVERIFIED` (section 1.4).
4. **The motion stretch is largely imposed by geometry, not chosen by the material.** The waistband is held kinematically, and the body surface between the waist and thigh lengthens under about 29° of hip flexion. The fabric must either slide or stretch by roughly that amount, whatever its stiffness. A measured material may redistribute the strain, but it cannot be assumed to remove it. **The decisive question is therefore one of acceptance policy:** whether 20–28% working strain is acceptable for a measured cotton/elastane jersey. Only measurements of that fabric's recovery can answer it (section 6).
5. **The path forward is ordered:** measure (section 2), ingest through the existing schema (extended for cycles), validate a coupon model against the measurements (section 5), decide the policy from the measurements (section 6), and only then re-run the unchanged boxer briefs (section 7).

## 1. Existing model audit

### 1.1 What the code does

**Presets.** `cpp/fitting/FabricPresets.h`: ten presets, each one density, one `stretchStiffness` (N/m), one `bendingStiffness` (N·m) and one friction value. The header states that every preset is an "estimated simulation preset (not calibrated)" and that "with 6 Gauss-Seidel iterations the solver's effective stretch stiffness saturates well below these values".

| Preset | Density | Stretch | Bending | Friction |
|---|---|---|---|---|
| `CottonJersey` (briefs, boxer briefs, tees, skirts) | 0.16 kg/m² | 1500 N/m | 4e-6 N·m | 0.3 |

**Garment initialisation.**

- `GarmentSimulation` calls `XPBDClothSolver::initFromPhysicalProperties(flatMesh, density, stretchStiffness, bendingStiffness)`.
- That delegates to `initFromOrthotropicPhysicalProperties` with **equal warp, weft and shear stiffness and empty tensile curves**.
- `applyTriangleMaterials` (`ClothSimSettings::materials`) can then re-derive masses and compliances per triangle, but only from an isotropic `{density, stretchStiffness, bendingStiffness}`.

**Stretch constraint.**

- One XPBD distance constraint per unique mesh edge, rest length = flat-pattern length, compliance α = L² / (K · A_trib). A_trib is the summed area of the one or two adjacent triangles.
- Each edge is classified by its pattern direction (UV = pattern x, y; `SewnGarmentBuilder`) as warp (within 22.5° of pattern x), weft (within 22.5° of pattern y) or "shear" (diagonal).
- K is blended from warp / weft / shear stiffness by direction (`blendOrthotropicStretchStiffness`). With the isotropic presets all three are equal.
- Linear edges resist compression symmetrically. Edges with a tensile curve are slack in compression.

**Nonlinear curves** (`cpp/physics/FabricTensileCurve.h`, used in `XPBDConstraintSolver::solveDistance`):

- piecewise-linear line tension T(ε) in N/m with a (0, 0) origin, sanitised to be monotone;
- linear extrapolation beyond the last knot;
- applied as a secant compliance α(ε) = L² / (T(ε)/ε · A_trib);
- **only on warp- or weft-classified edges.** Diagonal edges keep the linear blended stiffness;
- one warp and one weft curve per solver, i.e. per simulation, not per panel or per material.

**Bending.** Dihedral-angle constraints per interior edge, compliance from the flexural rigidity, directional blend B_warp sin² + B_weft cos². Isotropic in every preset.

**Solver.** XPBD, Gauss-Seidel, 6 iterations per substep, 4 substeps (Interactive) or 8 (Accurate) per 1/60 s frame. The only damping is `airDamping`, 1% of velocity per frame. There is no material damping.

**Stretch metrics** (BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 5, `MotionClothHarness.h`):

- **Gated:** `stretch_p95_worst`, the 95th percentile over all distance constraints (structural and diagonal) of max(0, (L − L_flat)/L_flat), worst frame.
- **Reported:** `stretch_fit_p95_worst`, the same with the fitted-state length as reference.
- Both are **kinematic strain**, not tension. No force, stress or pressure is reported for any garment.

**Bands and attachment.**

- `bindBandAtStart` moves each "Waistband Top" vertex to the closest body point plus the cloth offset (8 mm) and sets its inverse mass to 0: it is carried by the body triangle.
- The boxer briefs' waistband is a jersey rectangle about 8% longer than the body ring where it is bound (BOXER_BRIEFS section 10.1). The hem bands are jersey rectangles sewn to the legs and not bound.
- Neither has its own material.

**Calibration pipeline** (separate from the garments; `cpp/physics/FabricMeasurementData.h`, `FabricCalibrationBenchmarks.h`, `FabricCalibrationOptimizer.h`, `FabricCalibrationReadiness.h`, `docs/fabric_calibration_methodology.md`):

- a JSON specimen schema (`data/schemas/primary_fabric_measurement_schema.json`): composition, areal density, thickness, conditioning, directional tensile raw curves, bending, shear, provenance;
- `canClaimPhysicalValidation()` requires `REAL_PHYSICAL_MEASUREMENT`, a verified provenance, a named laboratory, a calibration certificate and `auditStatus == "VERIFIED"`;
- simulated benchmarks: strip tensile (a single target strain), cantilever bending (ASTM D1388) and a bias pull (documented as a rotated uniaxial pull, not a shear test);
- an inverse optimiser with a train / untouched-parameter split. The methodology states that no closed-form conversion from moduli to XPBD compliance exists for these meshes and iteration counts.

### 1.2 Capability matrix

| Behaviour | Supported? | Where / why not |
|---|---|---|
| Nonlinear stress–strain (loading) | **In the solver, not in garments** | `FabricTensileCurve`, warp/weft edges only; `GarmentSimulation` never sets a curve |
| Course / wale directions | **In the solver, not in garments** | Orthotropic init exists; one global grain axis (pattern x); no per-panel grain; presets isotropic |
| Diagonal / shear response | **Not physically** | Diagonal edges are linear; shear stiffness is unidentifiable (methodology section 0.6) |
| Compression | Partial | Slack with a curve; linear edges resist compression like tension. Buckling is left to bending |
| Hysteresis, unloading | **No** | One curve per direction; no loading-history state per edge |
| Permanent set | **No** | Rest lengths are fixed for a run |
| Rate dependence (viscoelasticity) | **No** | No strain-rate term; only global air damping |
| Large-strain stiffening | **Only through a curve** | The linear preset has none; a curve extrapolates linearly past its last knot |
| Separate elastic binding material | **Partial, linear only** | `ClothSimSettings::materials` allows an isotropic stiffness per triangle. No curve, no pre-tension, no grip |
| Pre-tension | **Only as geometry** | A band shorter than the body would be pre-stretched by the fit. The current waistband is longer than the body and kinematically pinned, so it carries no grip |
| Force, stress or pressure output | **Coupons only** | The strip benchmark reports reaction force from the multipliers; garments report strain only |

### 1.3 Evidence on what the material controls

- **Per-projection near-rigidity.** BRIEFS section 4 estimates that at the Accurate substep (1/480 s) each projection removes 99.45% of an edge's violation at 1500 N/m, and 98.9% at 750 N/m. From the XPBD update, the remaining fraction scales with 1/K. On that estimate, an edge only becomes noticeably compliant per projection at around one-tenth of the preset (about 95% removed at 150 N/m, 64% at 15 N/m). Those are derived figures, not measurements.
- **Measured stiffness sweep** (briefs, Dance turn, stretch p95, Accurate / Interactive): 150 N/m 14.5 / 21.1%; 750 N/m 18.7 / 23.1%; 1500 N/m 18.2 / 23.1%; 3000 N/m 16.9 / 20.2%. Over a 20× range the result is not monotonic.
- **Boxer briefs** (BOXER section 11.1):
  - holding the clips' first-frame stance statically gives 18.9–20.3% p95 with either crossfade length;
  - the waistband top is pinned (inverse mass 0), and the body ring is fixed by the pose.
  - So the strain is imposed by the boundary conditions: the bound band, collision and the sewing constraints.
- **Interpretation.** A softer, measured knit changes how the imposed strain is shared between edges. It may lower the 95th percentile by spreading it, or raise it. The one soft point in the sweep (150 N/m) was lower, but one point does not establish a trend. It cannot be assumed to remove the geometric demand. A coupon-validated material is therefore necessary to make the simulated strain *meaningful*, not a predicted fix for the gate.

### 1.4 Data on hand

| Record | Construction | Origin | Audit |
|---|---|---|---|
| `TRI_KES_COTTON_TWILL_79` | woven twill | literature summary (Kawabata / Breen) | `UNVERIFIED`; raw curves reconstructed |
| `CSIRO_FAST_WOOL_SUITING_W01` | woven | literature summary (De Boos & Tester) | `UNVERIFIED`; raw curves reconstructed |
| `SYNTHETIC_FIXTURE_C1`, `SYNTHETIC_ORTHOTROPIC_FIXTURE_O1` | synthetic | illustrative fixtures | not measurements |

**No knit, no elastane blend and no rib or elastic binding has any data.** Nothing here can calibrate a close-fit knit.

## 2. Physical fabric measurement protocol (proposed, not performed)

**Laboratory package:** this protocol is turned into a submission sheet, a data guide and CSV templates in `docs/engineering/templates/CLOSE_FIT_FABRIC_SPECIMEN_SUBMISSION.md`, `docs/engineering/templates/CLOSE_FIT_LAB_DATA_GUIDE.md` and `data/templates/close_fit_material/`. They are templates only, with no measurements.

**Specimen:** a cotton/elastane single jersey of the class used for boxer briefs. Record the supplier, article, lot, composition by mass (for example cotton 95% / elastane 5%; the actual value from the supplier and, if possible, a fibre analysis), gauge, and the face and back. Course direction = across the fabric (pattern x, girth); wale direction = along it (pattern y, vertical).

The standards named below are the intended references. The laboratory confirms the current edition and **follows the standard's own values wherever they differ from the proposals here.** The proposals are a starting design, not requirements of those standards.

| # | Measurement | Proposed method | Specimens | Output |
|---|---|---|---|---|
| 0 | Conditioning | ISO 139 standard atmosphere (20 °C, 65% RH), at least 24 h relaxed, flat, without tension | all | Record temperature, humidity and duration of the test room |
| 1 | Areal density | ISO 3801 or ASTM D3776 | ≥ 5 | g/m², mean, SD |
| 1 | Thickness | ISO 5084 at a stated pressure | ≥ 5 | mm, pressure, mean, SD |
| 1 | Stitch density | courses and wales per cm | ≥ 5 | per cm |
| 2–3 | Course and wale tensile | Strip test for elastic fabrics, EN 14704-1 (or ASTM D4964 for a loop specimen). Proposed: 50 mm wide, 100 mm gauge, cut exactly on course or wale; extension-controlled | ≥ 5 per direction | Raw force–extension at ≥ 10 Hz |
| 4 | Large strain | Same set-up, extension to 60% or the fabric's limit, recording where curling, necking or clamp slip begins | ≥ 5 per direction | Raw curve to 60% |
| 5 | Combined direction | Biaxial (EN 14704-2 multiaxial, or a KES-FB1-type strip with transverse restraint) if available. Otherwise a 45° strip, labelled as a strip, **not** as shear | ≥ 3 | Raw curves; test type stated |
| 6–9 | Cycles | Load to a target extension and unload to zero force, **5 cycles**, at targets 20%, 30% and 40%. Then hold 60 s at zero force and remeasure the gauge length | ≥ 5 per direction per target | Loading and unloading curves for every cycle; residual extension immediately and after 60 s, 30 min and 24 h |
| 10 | Rate | The cycle at 30% repeated at three rates: proposed 50, 500 and 2000 mm/min. The highest is closer to walking-pace strain rates (order of 1 s⁻¹) | ≥ 3 per rate | Curves per rate |
| — | Friction against skin simulant | Optional: sled test against a skin-simulant surface | ≥ 3 | Static and kinetic μ |

**Record with every specimen:**

- specimen ID, direction, width, gauge length, clamp type;
- pre-load, extension rate, data rate, instrument and load-cell range;
- load-cell calibration certificate, operator, date;
- conditioning;
- any clamp slip or edge curling;
- whether the specimen failed.

**Derived per direction** (stored separately from the raw data, as the schema already requires):

- T(ε) in N/m for loading, and for unloading per cycle;
- the tangent modulus in the first 2%;
- the secant at 10, 20, 30 and 40%;
- the hysteresis loop area per cycle;
- residual set after each cycle and recovery over time;
- the spread between specimens (mean, SD, 95% interval).

**Uncertainty:**

- the force calibration class;
- gauge-length error;
- specimen width error, worst for knits that curl;
- the specimen-to-specimen spread, which usually dominates;
- report T(ε) with a band, not a line.

**Rules:**

- A curve from a supplier data sheet or the literature may be recorded, but as `PUBLISHED_LITERATURE_SUMMARY`, never as a measurement.
- Raw instrument files are kept.
- **Until a record with `REAL_PHYSICAL_MEASUREMENT` and a verified audit exists, nothing here is measured.**

## 3. Elastic waistband and leg binding (research and data requirements)

**Current baseline, kept unchanged as the reference:**

- the waistband is a jersey rectangle of the panel waist girth, about 8% longer than the body ring where it is bound, with its top edge pinned kinematically;
- the hem bands are jersey rectangles of the leg hem girth (leg girth × 1.04 + allowance), sewn and not bound.

Their stretch counts in the garment metrics, and that must not change.

**What a real binding is:** an elastane rib, or a knitted or woven narrow elastic, cut **shorter** than the body (typically a fraction of the body girth) and stretched when worn. It grips through hoop tension against the body's curvature. The radial pressure is approximately T / r (Laplace) for line tension T and local radius r. It is not held up by being fixed to the skin.

**Data required** (a measurement plan; nothing here is assumed):

| Quantity | Method | Use |
|---|---|---|
| Rib or elastic tensile, loading and unloading, 5 cycles to the working extension and beyond | EN 14704-3 (narrow fabrics) or the ASTM D4964 loop, ring specimen of the actual band | Binding material curve |
| Rest (relaxed) circumference of the finished band, sewn as in the garment | Measured flat, conditioned, no load | Band rest length: the pre-tension follows from it |
| Working extension | Rest circumference against the body circumference at the band line, for the target body | Expected worn strain, which is not a parameter to invent |
| Tension at working extension and its drop after cycling | From the cycle test | Grip and retention |
| Recovery and residual set at 1 min, 30 min and 24 h | From the cycle test | Acceptance |
| Seam and edge behaviour | Stretch of the sewn band-to-body seam: coverstitch or overlock extension at break, or seam slippage | Whether the seam limits the band |
| Optional: contact pressure | Pressure sensor under the band on a mannequin or the body | Independent check of T / r |

**Representation consequences:**

- **Pre-tension is not a parameter.** It is the measured band material evaluated at (body circumference / measured rest circumference − 1). Inventing a pre-tension value would be fabrication.
- **Kinematic pinning hides grip.** With an inverse mass of 0, band tension has no effect on whether the band stays up. A grip model needs the band top to be dynamic, held by tension, contact and friction. That is a garment-scoped change to the fit, with a stability risk: the garment could slide down. It is a separate step with its own coupon (section 5.3).

## 4. Material data representation proposal (design only)

Goal: the smallest opt-in extension that can carry measured knit and binding data, with **every existing preset, garment and fingerprint bit-identical when the extension is not used.** The global XPBD equations, iteration counts, substeps, damping and solver order are unchanged.

**Step A. Material record** (data only):

- `KnitMaterial { name, density, provenance id, courseCurve (load), waleCurve (load), courseUnload, waleUnload (optional), diagonalCurve (optional, from the combined test), bending course / wale, friction }`;
- references a `FabricSpecimenRecord` by ID, so provenance travels with it;
- a material without a verified record carries `provenance = estimated` and cannot be reported as calibrated (reuse `canClaimPhysicalValidation`).

**Step B. Per-material curves in the garment path:**

- extend `ClothSimSettings::PhysicalMaterial` with an optional `const KnitMaterial*`;
- `applyTriangleMaterials` builds orthotropic constraint parameters per edge;
- replace the solver's single warp/weft curve pair with an index per distance constraint into a curve table. Empty table = current behaviour;
- this is a data-layout change, not an equation change: `solveDistance` already evaluates a secant compliance from a curve.

**Step C. Per-panel grain:** add an optional grain angle per panel (`SewnGarment`), used only when a knit material is set. Edge direction is measured relative to it instead of the global pattern x.

**Step D. Loading / unloading (only if the measured hysteresis is significant):**

- per-edge state: the maximum strain reached in the current cycle;
- choose the loading curve while the strain increases and the unloading curve (scaled between the origin and that maximum) while it decreases;
- opt-in and off by default. This is the first change that adds per-constraint state, and it needs its own stability coupon.

**Step E. Binding material:**

- the band panels take a separate `KnitMaterial` from the rib or elastic record, with the rest length from the measured relaxed circumference;
- a garment-scoped option replaces kinematic pinning by a dynamic hold (contact plus friction).

Steps A–C first. D and E only after the coupons show they are needed and stable.

**Not proposed:**

- permanent set during a simulation, which changes rest lengths. It is measured and reported; it would be represented only if it is significant over one wear cycle;
- rate dependence: measured first, modelled only if the rate study shows a large effect;
- a decoupled shear constraint: the methodology already identifies it as missing, and it is out of scope here.

**Known numerical risks to test, not assume away:**

- secant compliance with an accumulated multiplier is not an exact integration of a nonlinear potential;
- with 6 iterations the effective stiffness may not track a steep curve segment;
- the curves currently skip diagonal edges.

The coupon harness (section 5) must quantify each of these.

## 5. Coupon validation design (design only)

Isolated tests, before any garment uses a new material. **Garment-level p95 is not evidence of calibration.**

### 5.1 Strip coupons

Mesh a 50 × 100 mm strip (the measured specimen geometry) at the garment's edge length and at ½ and ¼ of it. Clamp both ends; the moving clamp follows the measured displacement–time history.

| Test | Compare | Acceptance (proposed, to be fixed before the comparison) |
|---|---|---|
| Course and wale loading to 60% | Simulated reaction force (from the multipliers and from the clamp) against the measured mean and band | Within the measured specimen spread over 0–40%; error at 20, 30, 40% reported |
| Directional separation | Course vs wale vs 45° strips with the same material | Each matches its own measurement; the diagonal error reported explicitly, because diagonal edges are linear today |
| Load / unload, 5 cycles (if step D) | Loop shape, loop area, return path | Loop area within the measured spread; no energy gain over cycles |
| Large strain | Behaviour past the last knot | No instability; extrapolation documented, not hidden |
| Timestep | Substeps 4 / 8 / 16 at fixed iterations | Force change between settings reported. The garment settings must lie in the converged range, or the error is stated |
| Iterations | 6 / 12 / 24 at fixed substeps | Same. This shows whether 6 iterations can represent the curve |
| Mesh refinement | Three resolutions | Converging force; the error at the garment resolution stated |
| Stability | 10 s hold at 40%, plus a sudden release | Finite, no growth, settles |
| Rate (if modelled) | Three clamp rates | Against the measured rate study |

The existing `runStripTensile` applies a single target strain. The coupon harness extends it with a displacement history and per-step force logging, as a new diagnostic, without changing the existing benchmark's results.

### 5.2 Compliance-versus-garment check

The same material on a fixed analytic geometry: a tube pulled over a cylinder of body girth, and a band over a rigid ring. This checks that the strain the garment metric reports equals the coupon strain at the same force.

### 5.3 Binding coupons (if step E)

- A ring of the measured band rest circumference stretched over a rigid cylinder of the body's waist circumference: simulated hoop tension against measured T(ε) at that extension, and contact pressure against T / r.
- The same ring on a slowly translating cylinder with friction: whether it holds or slides at a measured friction, against the measured or bench result.

### 5.4 Reporting

- Each coupon reports the material record ID and audit status, the settings, the errors, and pass or fail against criteria fixed in advance.
- A coupon that passes with an unverified record shows that the model is *capable*. It does not show that the material is *calibrated*.

## 6. Acceptance policy review (recommendation framework; no limit changed)

**The existing limits stay:** 10% fit, 20% motion.

**Why the 20% motion limit is a policy question for close-fit knits:**

- It was set for woven and loose garments, where strain beyond 20% suggests cloth that cannot be in a real garment.
- A cotton/elastane jersey is designed to work at large extension and recover.
- The boxer briefs' stance alone imposes about 19–20% (section 1.3).
- The briefs already carry a provisional, documented 15% *fit* limit for intended tension (BRIEFS section 5). No motion policy exists for knits.

**Recommendation.** After measured data exist, prepare a separate engineering proposal that states each criterion in terms of the measured fabric:

| Criterion | Proposed definition (values from the measurements, not chosen here) |
|---|---|
| Intended knit strain (fit) | The strain at which the fitted garment sits in the measured low-tension region (for example below the end of the toe region). Gated as now, per region |
| Maximum working strain (motion) | The smallest of: the strain at which the measured residual set after 5 cycles exceeds a recovery criterion; the strain at a measured line-tension ceiling; and a safety margin below the elongation where the curve stiffens sharply |
| Recovery | Measured residual set and time to recover at that working strain, within a stated criterion |
| Binding acceptance | Band strain against the band's own measured working range, gated separately; the band is still included in the garment-wide metric, reported |
| Penetration, seams | Unchanged (2% fraction, 15 mm gaps and depth); material policy does not affect them |

**Conditions for any higher limit:**

- it applies only to garments whose material is a verified measured knit;
- it is derived from that fabric's measured recovery, not from the garment test result;
- it is reviewed and approved separately;
- it is never applied to woven or estimated-material garments.

A higher limit must not be justified because the current test fails.

## 7. Revalidation plan (after measured data and an approved policy)

The boxer briefs construction (fingerprint `40462b5dfd4e413a`) stays fixed throughout. Only the material changes.

1. **Fit:** `test_boxer_briefs_garment` with the measured knit, both processing orders, mirrored meshes, doubled fit. The existing 10% gate, plus the existing coverage, stand-off and seam checks.
2. **Static stance:** `staticTargets=1`, the ZD_ECN first frame and A-pose, 0.5 s and 3 s crossfades, against the baseline 18.9–20.3%.
3. **All 11 clips,** Accurate (gated) and Interactive (reported), under the limits in force at that time.
4. **Spin penetration** with `frameLog=1`: the left groin crease cluster (baseline 39 / 1090 at 1.62 s), by panel and segment.
5. **Seam gaps,** stand-off, hem level, waistband attachment.
6. **Regression:** jeans `04db991ff4072682`, shorts `22c24e1fcb6feab2`, boxer shorts `bcd8dbe822ed2361`, briefs `e6f4518c261e93ce`, the material and calibration unit tests, every motion test, and the full suite.
7. **Comparison:** the estimated-`CottonJersey` results in BOXER_BRIEFS section 11.6 stay recorded as the baseline.

## 8. Risks and limitations

- **No specimen, no measurement.** The protocol is unexecuted. Every statement about knit behaviour is a requirement or a hypothesis.
- **The material may not move the gate.** Section 1.3: the strain is largely geometry-imposed. A validated knit may leave the boxer briefs above 20%, and the outcome then rests on the policy step.
- **Solver representability.** At 6 iterations the solver may not represent a steep measured curve. If the coupons show this, the options are an effective (inverse-fitted) parameter, which the existing optimiser supports and which must then be labelled effective, not physical, or a garment-scoped iteration setting. The second is a solver-setting decision outside this mission.
- **Diagonal edges** are linear and shear is unidentifiable. Bias behaviour of a knit, which is significant, is not represented.
- **One body, one size.** A measured material does not demonstrate grading.
- **Kinematic band.** Until a dynamic hold exists, band tension cannot be evaluated for grip.
- **The standards cited** are to be confirmed against their current editions by the laboratory.

## 9. Files changed and tests performed

**Files changed in this mission:**

- `docs/engineering/CLOSE_FIT_MATERIAL_RESEARCH.md` (new, this file);
- `docs/README.md` (index line).

No source, test, preset or build file was changed.

**Tests performed:** the existing material and calibration unit tests were run to confirm that the audited infrastructure works as described (build `build-main-post-merge`, Release, `ctest -R`):

| Test | Result | Exit | Time |
|---|---|---|---|
| `test_fabric_calibration_benchmarks` | Passed | 0 | 50 s |
| `test_fabric_measurement_ingestion` | Passed | 0 | 4 s |
| `test_fabric_calibration_readiness` | Passed | 0 | 62 s |
| `test_orthotropic_xpbd_and_calibration` | Passed | 0 | 695 s |
| `test_wave5_nonlinear_physics` | Passed | 0 | 155 s |

5 / 5 passed. These tests confirm the solver-level orthotropic and nonlinear-curve machinery and the provenance gates. They do not test any garment use of it, which does not exist.

No garment test was run: nothing a garment uses was changed. The boxer briefs results cited are those of `BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md` sections 11.6 and 13 (2026-11-12 and 2026-11-14 audit).

## 10. Re-Audit and Provenance Confirmation (2026-11-14)

During the comprehensive historical reconciliation and validation audit on 2026-11-14:
1. Re-verified that the laboratory package (`CLOSE_FIT_FABRIC_SPECIMEN_SUBMISSION.md`, `CLOSE_FIT_LAB_DATA_GUIDE.md`, and the 6 CSV templates in `data/templates/close_fit_material/`) represents data-collection infrastructure **only**.
2. Confirmed that **zero** physical specimens have been measured and **zero** datasets have been ingested.
3. Confirmed that no close-fit knit has been calibrated, and that `CottonJersey` remains an estimated linear isotropic preset ($1500\text{ N/m}$).
4. Confirmed that the 10% fit gate and 20% motion stretch limit remain strictly active with zero waivers.
5. Re-verified that terminology (course, wale, bias/diagonal, loading, unloading, hysteresis, residual set, recovery, elastic binding, provenance, verification) is applied with complete technical consistency across all documents.
