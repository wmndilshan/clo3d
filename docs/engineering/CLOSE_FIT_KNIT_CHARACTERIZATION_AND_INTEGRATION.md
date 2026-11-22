# Close-Fit Knit: Characterization Protocol and Material Data Integration

Date: 2026-11-21. Repository: `main` at `557dac1` plus the uncommitted working tree. This document covers the knit side of the BoxerBriefs investigation. The avatar side is in `SMPL_AVATAR_DEFORMATION_VALIDATION.md`, and the motion investigation is section 14 of `BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md`.

**Status: no physical specimen has been measured, so no material is calibrated.** All values in the repository for the BoxerBriefs fabric are estimates (`CottonJersey`, linear isotropic). Nothing in this document is a measurement.

This document builds on the existing preparation package without replacing it:

| File | Content |
|---|---|
| `CLOSE_FIT_MATERIAL_RESEARCH.md` | Model audit and the proposed test programme |
| `templates/CLOSE_FIT_FABRIC_SPECIMEN_SUBMISSION.md` | Specimen submission sheet |
| `templates/CLOSE_FIT_LAB_DATA_GUIDE.md` | Data guide and field dictionary |
| `laboratory/*.md` | Procurement, chain of custody, cutting plan, request for quotation, execution plan |
| `data/templates/close_fit_material/*.csv` | CSV templates |

What this document adds:
1. A verified list of standards, which corrects several citations in that package (section 2).
2. An audit of what the solver actually uses from a material record (section 3).
3. Four defects found and fixed in the CSV importer (section 4).
4. The specification for integrating material data (section 5).
5. The staged calibration order (section 6).

## 1. What the solver needs, and what it can use today

| Physical property | Needed for | Solver use today (default BoxerBriefs) | Available but off | Not representable |
|---|---|---|---|---|
| Areal density | Mass, sag, inertia | **Used** (`density`, 0.16 kg/m², estimate) | Per-triangle density | — |
| In-plane tensile, course and wale | Stretch under body motion: the failing metric | **One linear isotropic stiffness** (`stretchStiffness`, 1500 N/m, estimate) | Orthotropic course/wale stiffness and nonlinear `FabricTensileCurve` per direction (`useOrthotropicKnit`, off) | — |
| In-plane shear | Diagonal edges; a third of the over-limit edges are diagonal | Not separate (the isotropic edge springs carry shear) | `shearStiffness` in the orthotropic path (250 N/m placeholder) | A shear law from a pure-shear test |
| Unloading, hysteresis, recovery, permanent set | Recovery after motion and the proposed knit motion policy | **Not used** (elastic, path-independent) | Parsed and stored (cyclic series, unloading curves, residual set) | Hysteresis or a rate-dependent constitutive law in time stepping |
| Rate dependence | Dynamic clips | Not used | Stored (rate-comparison series) | Viscoelastic law |
| Bending, course and wale | Hem curl, drape, wrinkles | **Used**: one scalar `bendingStiffness` (4e-6 N·m, estimate) | `bendingWale` / `bendingCourse` in the orthotropic path | — |
| Body friction | Contact coupling. With the corrected reference (section 14), near-stick contact carries skin deformation into the cloth | **Used**: `friction` = 0.3 **fraction of relative tangential displacement removed per substep** | — | **A Coulomb μ_s or μ_k.** The model has no normal force, no friction cone and no static/kinetic distinction, so a measured coefficient cannot be inserted directly (section 5.5) |
| Thickness | Collision offset | `thickness` 8 mm (a collision offset, not the fabric thickness) | — | Compressibility |
| Waistband elastic and binding | Waistband (B1 / B2) | B1, self-fabric (the body material) | B2 webbing (3500 N/m, 2e-5 N·m), **only inside the orthotropic branch** | — |

The motion experiments (section 14.6) varied stiffness between 750 and 3000 N/m and the stretch hardly changed: the motion is displacement-controlled. Measured knit stiffness alone is therefore not expected to make the motion test pass.

The measurements that change the physics are:
- the nonlinear, orthotropic tensile response at large strain (20–60%);
- recovery and permanent set, the basis of any knit motion policy;
- the body–fabric friction behaviour, which the current model cannot represent as measured.

## 2. Verified test methods (checked 2026-11-21)

Standards were checked against publisher and national-body catalogues. "Verified" means the identity, scope and edition were confirmed from those listings, not from the full text, which is paywalled. **The laboratory must still confirm the edition in force on the test date, and record it in `test_method_edition`.**

| Property | Method | Status found | Notes and corrections |
|---|---|---|---|
| Conditioning | **ISO 139:2005 + Amd 1:2011** (EN ISO 139) | Current; ISO lists it as confirmed in 2025 | As already cited |
| Elasticity of knit strips: cyclic loading, recovery, permanent deformation | **EN ISO 20932-1:2020** (= ISO 20932-1:2018) | Supersedes **EN 14704-1:2005**, which is withdrawn | **Correction:** the package and the importer default (`EN_14704_1`) cite the withdrawn EN 14704-1. The ISO edition adds a pretension step for automatic calculation on CRE machines and renames "un-recovery elongation" to "permanent deformation". One DIN listing shows a 2022 German edition; the CEN status of that edition is unconfirmed |
| Elasticity of narrow fabrics (elastic waistband, binding) | **EN ISO 20932-3:2020** (= ISO 20932-3:2018) **+ A1:2025** | Supersedes **EN 14704-3:2006** | **Correction**, as above. Method A covers quality assurance, method B in-use performance |
| Elastic fabric tension and elongation (US alternative) | ASTM D4964-96 (reapproved 2020) | Listings conflict on which reapproval is current | Wide or narrow elastic fabrics, CRE, loop specimens |
| Low-power knit stretch and growth | ASTM D2594/D2594M-21 | Active | Stretch under a known load and growth after a known extension. Not for high-power support fabrics |
| Monotonic tensile to break (reference only) | ISO 13934-1:2013 | Current (confirmed 2024); CRE only | Mainly for wovens, including elastomeric stretch wovens. "Can be applicable" to other fabrics. Use for maximum force only, not for the working range of a knit |
| Mass per unit area | **EN 12127:1997** (woven and knitted, small samples) or ASTM D3776/D3776M | EN 12127 is listed as current | **Correction:** ISO 3801:1977, cited in the package, covers **woven** fabrics only. It is current (confirmed 2023) but out of scope for a knit |
| Thickness | ISO 5084:1996 | Current | Under a specified pressure; record the pressure and the foot area |
| Stitch density (courses and wales per cm) | **EN 14971:2006** | Current (BSI: under review) | **Correction:** ISO 7211-2, cited in the package, is the woven thread-count standard and is not applicable |
| Bending | ASTM D1388-23 (cantilever / heart loop) | Active | ASTM notes these procedures suit wovens better than knits. Single jersey curls at cut edges, so record curl, test course and wale separately, and treat results as indicative. A pure-bending tester (KES-FB2 type) is preferable. Kawabata KES-FB is an instrument system, not a standard: cite the instrument and settings |
| In-plane shear | **No verified standard.** Picture-frame or bias-extension tests, or KES-FB1 shear | — | A 45° bias strip is **not** a pure-shear test: it combines shear with tension and edge effects. Report bias-extension results as bias-extension data. Do not derive a shear modulus without an analysis of the deformation mode (section 5.4) |
| Fabric–skin and fabric–fabric friction | **No verified textile standard found.** ASTM D1894-24 is for plastic film and sheeting | — | **Correction:** the package cites ASTM D1894 as though it were a textile method. A sled-on-plane apparatus of that type can be used as a **project-defined method**, with the counterface (skin surrogate) material, normal load, speed and direction recorded, and labelled as such |
| Fibre composition | ISO 1833 series (quantitative), AATCC 20 (qualitative) | Not re-verified here | Composition is never inferred from appearance |
| Laboratory competence | ISO/IEC 17025 (accreditation scope must include the methods used) | — | — |

## 3. Specimen programme

The existing cutting and quantity plan (`laboratory/SPECIMEN_QUANTITY_AND_CUTTING_PLAN.md`) stands, with these requirements:

- **Materials, characterized separately:** the main body knit, the B1 self-fabric waistband loop, the B2 elastic webbing (only if B2 is ever used), and any hem binding. Body-knit parameters are never reused for the elastic.
- **Identification:**
  - supplier, article, lot, dye/finish, construction and knit type;
  - stated composition and its source (supplier certificate, or ISO 1833 analysis);
  - face, direction and cut angle;
  - specimen dimensions, operator, instrument, load cell, calibration certificate, test date, and the conditioning record.
- **Directions:** course, wale, and 45° bias. Use **at least 5 specimens per direction and test**; follow the standard's own number where it is higher. Include cyclic tests at several peak extensions covering the motion range (the cloth strains are 20–60%, section 14). Include rate comparison series.
- **Quality checks:**
  - grip-slip check (gauge marks or video extensometer against crosshead displacement);
  - machine-compliance correction;
  - preload as defined by the standard;
  - specimens that fail at the jaws are recorded and excluded with a reason;
  - the load cell is used within its calibrated range.
- **Uncertainty:** report per derived quantity: the replicate spread, the instrument uncertainty from the calibration certificate, and the method used (`derived_measurements` has `uncertainty_value`, `uncertainty_unit`, `uncertainty_basis`).
- **Retention:** the raw instrument files are kept unaltered with SHA-256 checksums (`raw_source_file_sha256`). The CSVs are exports of them.

## 4. Importer audit: defects found and fixed (2026-11-21)

`FabricCsvImporter` turns the template CSVs into `CloseFitMaterialDataset`. Its only caller is a test (`test_close_fit_material_calibration`): nothing in simulation consumes imported data yet. The audit found four defects. They are fixed in `cpp/physics/FabricCsvImporter.h` and covered by the new `test_fabric_csv_import_integrity`, which runs in under a second.

| # | Defect | Effect | Before (pre-fix importer, same test) | After |
|---|---|---|---|---|
| 1 | `cycle_number` passed to `parseNumber` through `numToFloat()`, which returned a reference to a static dummy | Every cyclic point and derived record read as cycle 1. The "first-cycle" loading and unloading curves mixed all cycles | `CLO3D_CHECK FAILED: cycles == {1,2,3}` | Cycle numbers preserved. The cycle-1 loading curve gives 300 N/m at 15% (expected 300). Invalid cycle numbers (for example 2.5) are rejected |
| 2 | Tensile and cyclic series appended to **every** material's dataset regardless of `material_id` | A two-material import (jersey plus webbing) mixed each material's curves into the other | `CLO3D_CHECK FAILED: tensile.size() == 1` | Each specimen stays with its own material. Jersey 400 N/m and webbing 4000 N/m at 20%, as input |
| 3 | Result-level `calibrationState` started at `TEST_ONLY` and could only be lowered | The import result could never report anything but `TEST_ONLY` | `CLO3D_CHECK FAILED: all.calibrationState == PHYSICAL_DATA_VERIFIED` | Minimum over materials. An empty import is `TEST_ONLY` |
| 4 | The verification gate looked at the **last** metadata row of a material only, accepted the template placeholders `NA`/`NR` as values, and did not require the reviewer, review and verification dates or the raw-file checksum, which the lab data guide makes mandatory | A material could become `PHYSICAL_DATA_VERIFIED` with an unverified specimen, or with "NA" as reviewer, "NR" as laboratory, or "NA" as checksum | All four cases → `PHYSICAL_DATA_VERIFIED` | All four → `MEASURED_UNVERIFIED`, with a blocker naming the specimen and field. A complete audit trail → `PHYSICAL_DATA_VERIFIED` |

The provenance states (`TEST_ONLY`, `MEASURED_UNVERIFIED`, `PHYSICAL_DATA_VERIFIED`) and their serialization are unchanged, and no new state was introduced. Any synthetic specimen makes its material `TEST_ONLY`. Published literature values are never verified. `FabricSpecimenRecord::canClaimPhysicalValidation()` (the JSON path) is unchanged.

### 4.1 Remediation of the remaining limitations (2026-11-22)

The four limitations left open on 2026-11-21 were fixed, and one further routing defect found during the audit (elastic binding) was fixed as well. The "before" column is the pre-change importer (scratch copy) running the same probe.

| # | Limitation | Before | After |
|---|---|---|---|
| 5 | Cyclic series keyed by specimen only: two tests of one specimen merged into one series; one series per speed in the rate maps (later replicates overwrote earlier ones); rows with unreadable values skipped silently | 13 rows (specimen A tested twice, plus replicate B, plus one bad row) → 2 series, 1 series kept at 500 mm/min, 0 errors | 3 series, all 3 kept at 500 mm/min, the bad row rejected with an error |
| 6 | Replicates concatenated into one point cloud before curve building | Course curve at 20% = 238 N/m (replicate mean 240) | Per-group aggregate: n = 3, mean 240.0, sd 40.0, CV 0.167, 95% CI ±99.4 N/m. Curve = group mean |
| 7 | Missing `test_method` filled with the withdrawn `EN_14704_1` | `EN_14704_1` | `UNSPECIFIED` plus a warning. A stated method (including `EN_14704_1` in historical files) is kept verbatim |
| 8 | Raw-file SHA-256 checked for format only | A well-formed digest never compared with any file → `PHYSICAL_DATA_VERIFIED` | Digest computed over the raw file's bytes and compared; only a match can lead to `PHYSICAL_DATA_VERIFIED` |
| 9 | **Defect, found during this audit:** elastic-binding records keyed by specimen only and copied into **every** material | Jersey and webbing in one import: the jersey received 2 binding records and `hasAlternativeB2` = 1. With no metadata rows, the records were not stored at all | Keyed by (material, specimen, test); stored in its own material (jersey: 1 record, B1 only). Cycle, phase and sample index kept; recovery rows kept; unreadable rows rejected with errors |

**Series identity.** A tensile or cyclic series is (`material_id`, `specimen_id`, `test_id`), matching the template columns.
- All rows of a series must agree on direction, method, target extension, speed, width and gauge. A disagreeing row is rejected and told to use its own `test_id`.
- Within a series, every observation is kept in CSV order with its cycle, phase (LOADING / UNLOADING; recovery rows separately), `sample_index`, both time columns, the raw force and unit, and the displacement.
- A duplicate (cycle, phase, sample_index) is rejected.
- `IngestionReport` (`tensileReport`, `cyclicReport`) accounts for every row: input = parsed + recovery + rejected, with the reasons.

**Replicates.** Raw records (`tensileSeries`, `cyclicSeries`) are never modified.
- **Groups:** specimens are grouped only when direction, test method, gauge length, specimen width and crosshead speed match, plus target extension for cyclic branches (cycle 1, loading and unloading separately).
- **Not yet part of the key:** lot and conditioning. They are in the metadata but not yet joined into the key. Until they are, a mixed-lot import must be separated by material ID.
- **Per group (`ReplicateAggregate`):**
  - the specimen and test IDs, and n (the number of specimens; samples are not replicates);
  - the common observed domain [max of the minima, min of the maxima], with no extrapolation;
  - a grid made of the union of the specimens' own sample strains inside that domain, with each specimen linearly interpolated onto it (strains repeated within a specimen are averaged within that specimen);
  - mean, sd (n − 1), min, max, CV;
  - a 95% Student-t half-width, only for n ≥ 3, assuming independent, normally distributed specimen responses.
- **Special cases:**
  - a single specimen keeps its own knots exactly (`SINGLE_SPECIMEN`; sd, CV and CI undefined);
  - disjoint ranges give `NO_COMMON_DOMAIN` and no mean.
- **Curve selection:** a constitutive curve is built only when exactly one compatible group exists for that direction, monotonic tests taking precedence over cycle-1 loading. Otherwise the curve is **not built**, the fallback stiffness is kept, and `*CurveSource` says why. The caller then selects explicitly (`buildCurveFromAggregate`).
- **Uncertainty limit:** instrument uncertainty is not yet propagated into the aggregate; it stays in `derived_measurements`.

**Byte integrity.** `cpp/core/Sha256.h` is a FIPS 180-4 implementation, checked against the NIST example vectors including one million 'a'.
- **Imported CSVs:** `importFromDirectory` reads each CSV once and hashes and parses **the same buffer**, with no line-ending, whitespace or encoding change. The digests are recorded in `inputFiles` as generated fingerprints.
- **Raw files:** `verifyRawFileDigests` streams each specimen's `raw_source_file` (relative to the import directory) in 64 KiB chunks and compares the result with `raw_source_file_sha256` using a non-short-circuit comparison.
- **Status values:** `VERIFIED_MATCH`, `MISMATCH` (an import error), `FILE_NOT_FOUND`, `NO_EXPECTED_DIGEST` (computed digest recorded as a fingerprint only), `MALFORMED_EXPECTED_DIGEST`, `NO_RAW_FILE`, and `NOT_CHECKED` (string imports).
- **Gate:** the `PHYSICAL_DATA_VERIFIED` gate now requires `VERIFIED_MATCH` **in addition to** the audit trail. A match alone never verifies a dataset.
- **Covered by tests:** one-byte and line-ending changes, BOM, trailing whitespace, empty and large files, a missing file, and a file changed after import.
- **What a match does not show:** who produced the file (authenticity), the laboratory's accreditation, or measurement provenance. Certificate references are still checked only for presence. Their validity is the reviewer's responsibility.

**Integration readiness.** `assessIntegrationReadiness(dataset, result)` reports:
- metadata presence, rows accounted for, raw checksums, replicate groups, stated test methods, course and wale curves, and provenance;
- the measured behaviour the solver cannot represent (hysteresis, rate dependence, Coulomb friction, bias shear).

`productionLoaderEnabled` is always false. **No production loader exists, and none was added.**

Remaining limitations:
- Closed in section 4.2: lot and conditioning in the key, instrument uncertainty, scalar property aggregation, binding row diagnostics.

### 4.2 Grouping identity, measurement uncertainty, property aggregation, binding diagnostics (2026-11-22, later)

The pre-change importer is kept as a SHA-256-identified backup outside the repository (`D:\clo3d-backup-2026-11-22\FabricCsvImporter.h`, `992c014a…21f6`). New test: `test_fabric_measurement_aggregation`.

**Replicate grouping identity.**
- **Key, before:** kind, direction, method, gauge, width, speed (plus target extension for cyclic).
- **Key, now, adds:**
  - the test-method edition;
  - preload (monotonic tests);
  - the specimen's **manufacturing lot** and **conditioning** (standard, temperature, relative humidity, duration), all from its metadata row.
- **Unknown values:** stored as `?` in the key. Unknown is therefore never pooled with known, and specimens that are unknown in the same fields form their own group flagged `INSUFFICIENT_METADATA` (with `missingMetadata`).
- **Comparison:** values are compared exactly as recorded, with no tolerance; a reviewer can harmonise stated values before import.
- **Conflicts:** metadata rows of one specimen that disagree on lot or conditioning are rejected.
- **Classification:** `compareGrouping` classifies a pair as COMPATIBLE, INCOMPATIBLE (a known value differs) or INSUFFICIENT_METADATA.
- **Historical records:** records without this metadata remain readable. A single group still yields a curve, and its source names the metadata status.
- **Test result:** with 10 specimens (same lot; different lot, temperature, humidity, speed or method; missing conditioning; no metadata row; unknown lot), there are 9 groups and only the one compatible pair is pooled. Within every group, all grouping attributes are identical.

**Measurement uncertainty.** The raw templates have no instrument-uncertainty columns. The importer now accepts **optional** columns: `force_uncertainty` (in the force unit), `displacement_uncertainty_mm`, `gauge_length_uncertainty_mm`, `specimen_width_uncertainty_mm`, `uncertainty_basis`. They should be added to the templates in a reviewed schema change.
- **Stated or unavailable:** absent, NA or NR means unavailable (NaN), never zero. A stated zero propagates as zero. A negative value is rejected.
- **Propagation** (first order, inputs uncorrelated):
  - `u_T² = (u_F/w)² + (F·u_w/w²)²`
  - `u_ε² = (u_d/L)² + (d·u_L/L²)²`
  - at a grid strain, per specimen: `u_eff² = u_T² + (dT/dε·u_ε)²`
- **Interpolation:** uncertainties are interpolated linearly, treating neighbouring samples as fully correlated (the conservative choice for one instrument).
- **Mean of the group:** the average of the specimens' `u_eff`, an **upper bound** for any non-negative correlation between specimens.
- **When the mean has no uncertainty:** it is `UNAVAILABLE` if any specimen lacks inputs, and `INCONSISTENT_BASIS` if specimens state different bases (for example k = 1 against expanded k = 2).
- **Stored separately from the statistics:** instrument uncertainty (`instrumentUncertainty`) is stored apart from the between-specimen sd, CV and CI, and is never combined with them.
- **Instruments:** the instrument and load-cell identities of the group are recorded.

| Uncertainty type | Status |
|---|---|
| Between-specimen variability (sd, CV, min/max; 95% Student-t CI for n ≥ 3) | Implemented |
| Within-specimen variation (repeated readings, scalar properties) | Implemented (pooled sd) |
| Instrument uncertainty (force, displacement, gauge, width) | Implemented when supplied; otherwise unavailable |
| Calibration uncertainty (certificate) | Not modelled: only the certificate reference is stored |
| Interpolation uncertainty | Not modelled. Linear interpolation of the input uncertainties only |
| Instrument uncertainty for scalar properties (balance, thickness gauge, sled) | Not modelled: no input columns exist |

- **Statistics check:** the CI was recomputed independently with the closed-form Student-t CDF for 2 degrees of freedom, `F(t) = 1/2 + t/(2√(2+t²))`, which gives t₀.₉₇₅ = 4.3027. For n = 3 and sd 40, the half-width is 4.3027·40/√3 = 99.37. The method (specimens as the statistical unit; normality and independence assumed) is correct for that example. With n = 3 the interval is wide and its assumptions cannot be checked from the data.
- **Numeric checks:**
  - `u_T = √8` for F = 10 N, w = 50 mm, u_F = 0.1 N, u_w = 0.5 mm;
  - group bound 3.206 N/m (expected (√5 + √17.44)/2);
  - widths of 50 mm and 25 mm give 1 and 2 N/m.

**Scalar physical properties.** Before, only the last areal-density and thickness rows were kept. `AREAL_MASS` and `COURSE_COUNT` / `WALE_COUNT` (the guide's codes) were dropped silently. A friction force was stored as the coefficient, kinetic readings were attached to whichever static record came last (even another specimen's), and a missing counterface became `SILICONE_SKIN_SIMULANT`. The probe on the pre-change importer showed areal density 0, thickness from the last row (0.47), courses 0, and one friction record holding F1's 0.70 N force as μ_s plus F2's kinetic value.

Now every row is a `PhysicalReading` (DERIVED, NOT_DERIVABLE or UNRECOGNIZED_PROPERTY, with a note), and each specimen's readings are averaged before between-specimen statistics are taken:

| Property | Interpretation | Group key (besides method, edition, lot, conditioning) | Output |
|---|---|---|---|
| Areal density | `AREAL_MASS`: mass / specimen area. `AREAL_DENSITY`: a historical direct reading | unit | Arithmetic mean of specimen values (EN 12127 reports specimens), sd, CV, CI, within-specimen sd, plus the pooled ratio Σmass/Σarea for information |
| Thickness | mm | presser pressure (unknown = INSUFFICIENT_METADATA) | as above |
| Friction | `FRICTION_STATIC` / `_KINETIC` separately; coefficient = friction force / normal load, or a historical direct coefficient | direction, **counterface**, **normal load** | as above. Different counterfaces or loads are never combined. A force without a normal load is NOT_DERIVABLE. **The coefficient is not the solver's `friction` (a per-substep slip fraction) and is not converted to it** |
| Stitch density | courses or wales per cm | — | as above |
| Bending | **No schema** in the raw or derived templates | — | Readings kept as UNRECOGNIZED_PROPERTY, **not aggregated**. A schema (method, direction, specimen size, overhang or curvature, face) is needed first |
| Shear | **No schema** | — | As for bending. A 45° bias tensile test is aggregated as `BIAS45` tensile data, never as shear |

Example: areal mass of 3 specimens with 2 readings each → n = 3, mean 160.667 g/m², sd 9.504, within-specimen sd 1.155, pooled ratio 160.667.

**Binding row diagnostics.**
- **Per row:** each row gets a `RowDiagnostic` (source file, row, material, specimen, binding type, status `ACCEPTED`, `ACCEPTED_RECOVERY` or `REJECTED`, reason, short numeric summary; no other cell contents), plus an `IngestionReport`.
- **Rejected:** a missing or unknown material (when metadata was imported), a missing specimen or binding type, an unrecognised unit, an unreadable value, a non-positive length or width, an invalid cycle, a duplicate (cycle, phase, sample index), or a binding type that differs within one record.
- **Not checked against a list:** `binding_construction` is free text in the guide.
- **Defaults removed:** the old defaults (relaxed length 720 mm, width 35 mm) are no longer substituted.
- **Test result:** 12 rows → 3 accepted, 1 recovery, 8 rejected, with 8 distinct reasons. Routing is unchanged.

**No invented defaults.**
- **Tensile and cyclic geometry:** previously 50 mm width, 100 mm gauge (and 500 mm/min, 30% for cyclic) were assumed when missing. Now a missing width or gauge rejects the row (both are needed for strain and tension), and a missing speed or target is recorded as unknown (`INSUFFICIENT_METADATA`, not filed as a 30% rate series).
- **Defaults still in place:** in the derived-measurement importer.

## 5. Data integration specification

### 5.1 Pipeline stages

These must be kept distinct:

| Stage | Meaning | Where today |
|---|---|---|
| Parsed | CSV fields read | `FabricCsvImporter::import*` |
| Unit-normalized | Converted to SI (`force_N`, `line_tension_N_m`) **alongside** the raw value and unit | `FabricUnitNormalizer`; raw `force_raw` and `force_raw_unit` kept |
| Validated | Integrity and provenance gate passed | `finalizeDatasets` (fixed, section 4) |
| Constitutive | Converted into a model representation (`FabricTensileCurve`) | `buildDirectionalCurves`: a **derived** artifact, sanitized and made monotonic |
| Assigned | Bound to garment panels | **Not implemented** for imported data. `BoxerBriefsStyle` holds hand-entered curves and stiffnesses only |
| Active | Used in time stepping | Only when the garment enables the orthotropic path and receives the curves |

### 5.2 Raw-data immutability

- Raw rows (`rawCurve`, cyclic `points`, recovery readings) are stored as read: original displacement, raw force and its unit, and cycle and phase.
- Smoothing, monotonic projection, interpolation knots and tangent estimates live only in derived objects (`FabricTensileCurve`, `derivedFittedCurve`, `derived_measurements` rows).
- Each derived object names its sources (`source_test_ids`, `specimen_ids`, `calculation_method`, `software_name_version`).
- A derived curve must never be written back into a raw record.

### 5.3 Panel assignment for BoxerBriefs

| Component | Panels | Material | Grain |
|---|---|---|---|
| Body | 0–3: FL, FR, BL, BR | Body knit (course/wale curves, shear, bending) | Wale along the leg (`panelGrainDirUV`, already in the orthotropic path) |
| Gusset | 4 | Body knit (or a separately measured gusset fabric, if different) | As cut |
| Waistband | 5 | B1 self-fabric loop, measured as a loop (EN ISO 20932-3), or B2 webbing | Along the band |
| Hem bands | 6, 7 | Body knit, or the binding if different | Course around the leg |

**Missing capability:** a loader that builds a `BoxerBriefsStyle` / `ClothSimSettings::TriangleMaterial` from a validated dataset, refuses anything below `PHYSICAL_DATA_VERIFIED` for production defaults, and records the dataset ID and checksum in the garment's provenance. Not implemented: there is no data to load, and the BoxerBriefs fingerprint and defaults must stay unchanged until there is.

### 5.4 Constitutive gaps

These are reported rather than invented:
- **Hysteresis, permanent set and rate dependence:** stored, not simulated. A recovery-based motion policy can use the measurements without a solver change. Simulating them needs a new constitutive model.
- **Shear:** the orthotropic path has one `shearStiffness`. Bias-extension data needs an inverse analysis (a coupon simulation that reproduces the test) before a value can be stated. `FabricCalibrationBenchmarks` / `FabricCalibrationOptimizer` provide virtual coupons and an optimizer framework; they have been exercised on wovens only.
- **Bending anisotropy:** representable (`bendingWale` / `bendingCourse`) in the orthotropic path.

### 5.5 Friction

The solver's `friction` (0–1) removes that fraction of the particle's tangential motion relative to the body in each substep. The removal is independent of the contact force and the substep count changes its effect. A measured Coulomb coefficient (μ_s, μ_k) **cannot be mapped to it** without a model change, for example a force-based Coulomb projection that uses the normal correction depth as the normal impulse.

Until then:
- fabric–skin-surrogate friction measurements are stored as data (`SurfaceFrictionRecord`);
- the 0.3 value stays a documented estimate;
- no measured μ may be written into `friction`.

## 6. Calibration order

Uncertain subsystems must not be tuned together against one garment-level number. Each stage needs independent evidence first.

| Stage | Evidence required | Status |
|---|---|---|
| 1. Avatar geometry and skeleton | Body dimensions against the ISO 8559-1 definitions; scan per ISO 20685-1:2018 | Not started; no subject data (see `SMPL_AVATAR_DEFORMATION_VALIDATION.md`) |
| 2. Avatar surface deformation | Posed scans or marker/strain-field measurements against the skinned surface | Not started; software verified only |
| 3. Fabric tensile | Section 3 tests; virtual coupon reproduces the measured curves | Not started; importer fixed |
| 4. Fabric bending and shear | Section 2; inverse coupon analysis | Not started |
| 5. Fabric–body friction | Project-defined sled method; a friction **model** that can use the result (section 5.5) | Model gap |
| 6. Garment geometry and ease | Pattern against the validated avatar in the pose envelope | Envelope implemented (section 14); avatar unvalidated |
| 7. Solver numerical verification | Convergence in substeps and iterations (section 14.6), coupon tests | Partial |
| 8. Full garment motion | All of the above, then the 11-clip matrix under the unchanged thresholds | Blocked by 1–5 |

## 7. Classification (knit and material side)

| Item | Classification |
|---|---|
| Fabric data | **PHYSICAL_KNIT_CALIBRATION_PENDING**: no measurement exists |
| Material ingestion software | Four defects fixed (2026-11-21) and four limitations remediated (2026-11-22), with regression tests. No known open ingestion defect in the paths covered (tensile, cyclic, metadata, provenance, raw digests) and elastic binding (routing fixed 2026-11-22) |
| Constitutive solver | Implemented for elastic orthotropic and nonlinear tension. Hysteresis, rate dependence and Coulomb friction are not representable |
| Physical material calibration | **PHYSICAL_KNIT_CALIBRATION_PENDING** |
