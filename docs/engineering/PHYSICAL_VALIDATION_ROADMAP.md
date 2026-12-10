# Physical validation roadmap: SMPL avatar deformation and BoxerBriefs (2026-11-23)

**Status:** a proposal. Nothing has been procured, scheduled or measured. **No physical measurement exists in the project today.** This document does not change any value, threshold or material.

It builds on, and does not replace:
- [`CLOSE_FIT_KNIT_CHARACTERIZATION_AND_INTEGRATION.md`](CLOSE_FIT_KNIT_CHARACTERIZATION_AND_INTEGRATION.md): verified test methods (section 2), the specimen programme (section 3), the data integration specification (section 5) and the calibration order (section 6). That protocol is preserved unchanged.
- [`SMPL_AVATAR_DEFORMATION_VALIDATION.md`](SMPL_AVATAR_DEFORMATION_VALIDATION.md): the deformation pipeline, the software verification, the surface measure and the acquisition plan in section 7.

## 1. Why validation is needed before any tuning

- **BoxerBriefs fails stretch in all 11 clips** (p95 0.211–0.246 against 0.20). The stretch is displacement-controlled: it follows the avatar surface it is pushed against. Removing collision removes it (p95 0.02–0.10), and a matched static pose gives the same value.
- **The avatar surface under the garment deforms by large amounts** at the worst frames: λ1 − 1 p95 0.46–0.65, minor stretch λ2 − 1 down to −0.66, and triangle area ratios 0.40–1.67 (section F of the phase 7 report).
- **The 8 mm collision offset is a first-order factor.** In a diagnostic-only run, motion at a 4 mm offset gives p95 0.156–0.200, and at 2 mm 0.130–0.186 (phase 7 report, section F.6). The offset is a numerical clearance, not a measured thickness, and it was not changed. Justifying it needs:
  - a triangle-level clearance study against offset and mesh resolution;
  - a measured fabric thickness (ISO 5084);
  - the garment trials of stage 5.
- **None of these avatar values is measured skin strain.** They come from linear blend skinning with pose correctives. The extreme groin values are mesh folding.

The question "is 20% the right limit for this garment on a real body" therefore cannot be answered from simulation alone. Any change to the avatar, the fabric or the garment made without measurements would be tuning against an unvalidated reference.

## 2. Verification levels (kept separate in every report)

| Level | Question | State |
|---|---|---|
| Software verification | Does the code compute what it claims? | Largely done: reference equivalence, metric audit, kernel oracles |
| Numerical verification | Is the solution converged and robust to rounding? | Partial. Iteration truncation contributes 0.02–0.04 to stretch. Acceptance is rounding-sensitive near the limits |
| Avatar geometric validation | Is the body shape that of a real subject? | Not started |
| Avatar deformation validation | Does the skinned surface deform as real skin does? | Not started |
| Material calibration | Do simulated coupons reproduce measured fabric behaviour? | Not started (protocol ready) |
| Garment validation | Does the simulated garment match a physical garment on the same body in the same motion? | Not started |

## 3. Avatar validation

### 3.1 Governance (before any data)

- Written informed consent covering:
  - what is captured (scans, marker video, motion);
  - retention period, deletion on request, and who has access.
- Ethics review where the organisation requires one.
- De-identification:
  - no faces;
  - meshes cropped to the torso and thighs for garment work;
  - subject IDs pseudonymised.
- Storage outside the public repository, with access logged. The repository holds only derived, de-identified data with checksums.

### 3.2 Geometry (anthropometric) validation: separate from deformation

| Item | Requirement |
|---|---|
| Rest scan | ISO 20685-1:2018 3D scanning protocol (verified current; see `SMPL_AVATAR_DEFORMATION_VALIDATION.md` section 7). Standardised stance, minimal tight clothing, 3 repeats |
| Body dimensions | ISO 8559-1 / ISO 7250-1 definitions: waist, hip, thigh, crotch length, rise. Tape measurements as a cross-check. The ISO 8559-1 edition must be verified by the lab |
| Subject-specific SMPL fit | Fit shape coefficients (`betas`) to the rest scan. Report the per-vertex fit residual (mean, p95, max) by region. The fitting method and its version are recorded |
| Acceptance | Criteria for the fit residual set and approved **before** fitting (for example a p95 residual target per region). No values are proposed here |

A 3D scanner validates **surface shape**. It does not by itself measure skin strain: surface points are not material points.

### 3.3 Surface deformation validation

| Item | Requirement |
|---|---|
| Poses | The close-fit envelope poses (hip flexion 0 / 15 / 30 / 45 / 60 / 90°, abduction, squat, stride), each held statically |
| Joint angles | Measured by optical motion capture, or goniometer as a minimum. **Full segment transforms** (pelvis frame and femur frame), not only a commanded hip angle. Local joint angles and pelvis-frame angles differ |
| Material points | A washable marker grid (for example 2 cm) over the pelvis, seat, groin, inner thigh and front thigh, so that points are tracked as material points |
| Capture | Multi-camera photogrammetry or DIC per pose, 3 repeats per pose, with marker re-identification across poses |
| Deformation measure | Principal stretches from the same triangle deformation gradient used in simulation (`F = Ds D0⁻¹`, `SMPL_AVATAR_DEFORMATION_VALIDATION.md` section 3), on the marker triangulation. This makes measured and simulated values directly comparable |
| Registration | The measured marker positions are registered to the subject-specific avatar in the rest pose; the simulated values are sampled at the same material points |
| Uncertainty | Marker reconstruction error (static repeat), pose repeatability (repeat spread), registration residual. All reported per region |
| Limitations to state | A 2D membrane measure says nothing about through-thickness tissue strain, skin sliding over fascia, or tissue constitutive behaviour |

### 3.4 Motion validation

- The ZD_ECN clips are motion inputs, not measurements of the validation subject.
- For garment trials, capture the subject's own motion (motion capture at ≥ 100 Hz), retarget it to the subject-specific avatar, and record the retargeting residual.
- Dynamic surface deformation (as opposed to static poses) needs high-speed marker tracking. Treat it as a later stage.

## 4. Fabric validation

The specimen programme and methods of `CLOSE_FIT_KNIT_CHARACTERIZATION_AND_INTEGRATION.md` sections 2 and 3 apply unchanged. Requirements restated for the validation plan:

| Requirement | Detail |
|---|---|
| Separate material identities | Main body knit; gusset self-fabric (characterised as its own specimen set even when it is the same article: different lot or orientation is possible); waistband elastic or webbing (narrow-fabric method); hem binding. Body-knit parameters are never reused for the elastic |
| Directions | Course, wale and 45° bias. Bias-extension is reported as such, not converted to a shear modulus without a deformation-mode analysis |
| Tests | Tensile loading and unloading to the motion strain range (20–60%); cyclic response at several peak extensions; recovery and permanent set; bending (course and wale, curl recorded); shear (picture frame or KES-type); fabric–skin-surrogate friction (project-defined sled method, counterface and load recorded); areal density; thickness (pressure and foot area recorded) |
| Per specimen | Material identity, supplier and lot, conditioning record, test method and edition, specimen direction and dimensions, instrument identity and calibration evidence, raw instrument file with SHA-256, operator, test date |
| Data handling | Raw files immutable, CSVs are exports; the importer's provenance rules apply. Supplier datasheets are recorded as datasheets, never as specimen measurements |
| Model gaps to declare | Hysteresis, rate dependence and Coulomb friction are not representable in the current constitutive model (section 5.4 of the knit document). Measured hysteresis cannot be used until the model can represent it |

## 5. Independent validation design

### 5.1 Dataset separation

| Dataset | Used for | Must not be used for |
|---|---|---|
| Calibration set | Fitting material parameters (coupon inverse analysis), fitting the avatar shape | Reporting validation accuracy |
| Development set | Model and garment development, solver settings, debugging | Final acceptance |
| Validation set | One-time comparison after the model is frozen | Any tuning. If it is used for tuning, that is disclosed and a new validation set is required |

Separation is by **specimen** for the fabric (different specimens, ideally a different lot), and by **subject and session** for the body (a different capture session, at minimum different repeats).

### 5.2 Chain of comparison

```
Measured body geometry (rest scan)            -> subject-specific avatar           [geometry residual]
Measured posed surfaces + markers             -> skinned surface at same transforms [principal-stretch error per region]
Measured body motion (mocap)                  -> retargeted animation               [retargeting residual]
Measured textile properties (coupons)         -> calibrated material                [coupon curve error]
Garment pattern (as manufactured, measured)   -> simulated garment                  [pattern dimension check]
Physical garment trial on the same subject    -> simulation of the same trial       [regional garment comparison]
```

Each stage is validated on its own before the next stage is compared (the calibration order of the knit document, section 6). Uncertain stages are not tuned together against one garment-level number.

### 5.3 Garment trial measurements

- **Garment geometry:** printed grid on the garment (course/wale aligned), photogrammetry in the same static poses as section 3.3, 3 repeats. Garment principal stretch is computed with the same triangle measure as the simulation.
- **Contact:** an interface pressure sensor mat (optional) for regional pressure; garment-to-skin gap from scans.
- **Regions:** waistband, front panel, seat, gusset, inner thigh, side seam, leg band. These are the same regions the simulation reports.
- **Dynamic:** marker-tracked garment in selected clips, as a later stage.

### 5.4 Metrics, repeatability, uncertainty

| Metric | Definition |
|---|---|
| Regional principal-stretch error | Simulated minus measured λ1 and λ2 per region, at matched material points and matched transforms |
| Regional stretch distribution | p50 / p95 per region, simulated against measured, with the measurement repeat spread |
| Garment–skin gap error | Per region |
| Contact pressure (if measured) | Per region |
| Repeatability | Spread over 3 repeats per pose. A simulation–measurement difference smaller than the repeat spread is not resolvable |
| Uncertainty budget | Marker or scan error, registration, pose repeatability, material parameter uncertainty propagated through the simulation |

### 5.5 Acceptance criteria

The numerical acceptance criteria for each comparison are **set and approved before** the validation data is compared. No criterion is proposed here. The existing simulation thresholds (20% stretch p95, 2% penetration, 15 mm depth and seam gap) are engineering limits for the simulation. They are not validated physical tolerances and are not changed by this plan.

## 6. Staged plan

| Stage | Content | Depends on | Output |
|---|---|---|---|
| 0 | Governance, consent, storage, ethics | — | Approved protocol |
| 1 | Rest scan, anthropometry, SMPL shape fit | 0 | Geometry residuals |
| 2 | Posed static scans with markers, envelope poses | 1 | Measured principal stretches; avatar surface-deformation error |
| 3 | Coupon tests (body knit, gusset, waistband, binding) | Lab, materials | Calibrated material per identity, with uncertainty |
| 4 | Friction tests (fabric on skin surrogate) | 3, a friction model able to use the result | Friction parameters, or a declared model gap |
| 5 | Static garment trials (same subject, same poses) | 1–4 | Regional garment comparison (validation set) |
| 6 | Dynamic trials (mocap plus garment markers) | 5 | Dynamic comparison |
| 3a | Numerical study: cloth triangle and edge clearance against collision offset, mesh resolution and substeps (no physical data needed). **Done 2026-11-23** ([`COLLISION_OFFSET_AND_SURFACE_CLEARANCE_VALIDATION.md`](COLLISION_OFFSET_AND_SURFACE_CLEARANCE_VALIDATION.md)): 8 mm kept. Smaller offsets lower stretch only by losing surface clearance. Particle-only contact cannot guarantee triangle clearance at any offset. | — | A justified collision offset, for every garment |
| 7 | Re-assessment of the BoxerBriefs limits, collision offset and construction **with** the evidence | 2, 3a, 5 | A justified decision, with approval |

## 7. Explicitly not done

- No avatar weight, blend shape or pose-corrective change.
- No fabric value invented or taken from a datasheet as a measurement.
- No threshold changed.
- The 0.92–0.98 correlation between cloth stretch and body-surface strain (8 of 11 clips) is **not** evidence of physiological accuracy. It shows that the cloth follows the simulated body.
