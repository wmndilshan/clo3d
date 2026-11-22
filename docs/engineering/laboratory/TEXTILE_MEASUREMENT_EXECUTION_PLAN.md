# Textile Measurement Campaign: Execution Plan, Data Handover & Quality Gate

**Project:** CLO3D Atelier — Garment Simulation Workstation  
**Subsystem:** Boxer Briefs Close-Fit Material Calibration  
**Document ID:** `TEXTILE_MEASUREMENT_EXECUTION_PLAN`  
**Date:** 2026-11-14  
**Author:** Materials Research Engineer, Quality-Assurance Lead & Systems Architect  
**Status:** **REVISED EXECUTION PLAN & THREE-TIER QUALITY-CONTROL FRAMEWORK (PRE-PROCUREMENT PLANNING)**  

---

## 0. Technical Revision & Audit Summary (2026-11-14)

Following an independent technical consistency audit:
1. **Restructured Three-Tier Quality-Control Framework:** The previous 13-point checklist contained several unjustified hard rejection gates that erroneously rejected physical data if the material did not conform to generic knit assumptions (e.g. hard rules on course/wale modulus ratios, monotonic rate stiffening, or fixed density windows). The quality gate is now formally separated into:
   - **Category A: Mandatory Data-Integrity Gates (Hard Rejection):** Strictly technical provenance, calibration, raw data completeness, and test execution integrity.
   - **Category B: Material Characterization Observations (Recorded Diagnostics):** Empirical behavioral phenomena (modulus ratios, rate sensitivity, hysteresis area, cycle set) that must be recorded and evaluated, **never rejected merely because the physical material behaves differently from an a priori simulation assumption**.
   - **Category C: Project-Specific Suitability Decisions (Procurement Decisions):** Fit-for-purpose criteria (target areal mass, thickness, fiber content) determining whether the fabric is suitable for boxer briefs, evaluated separately from physical data validity.
2. **Specimen Count & Layout Synchronization:** Reconciled with `SPECIMEN_QUANTITY_AND_CUTTING_PLAN.md` (102 cut coupons for Material A dedicated series + 15 non-destructive spots; 47 coupons for Material B2 if activated).
3. **Material B Bifurcation:** Preserved baseline self-fabric binding (Material B1) while establishing a formal decision gate before any procurement of alternative elastic webbing (Material B2).
4. **Anti-Fabrication Principle Reaffirmed:** Explicitly states that `canClaimPhysicalValidation()` must remain `false` until physical specimens are tested by an accredited facility and verified against Category A data-integrity gates.

---

## 1. End-to-End Workflow & Dependency Graph

The measurement campaign follows an unbroken 12-stage sequential workflow from commercial procurement through to virtual coupon calibration:

```
[1. Material Sourcing & Selection]
               │
               ▼
[2. Supplier Technical Evidence & Lot Verification]
               │
               ▼
[3. Laboratory RFQ Issue & Technical Dialogue]
               │
               ▼
[4. Laboratory Selection & Testing Agreement]
               │
               ▼
[5. Sample Procurement & Receiving Inspection]
               │
               ▼
[6. Specimen Preparation, Tagging & Custody]
               │
               ▼
[7. Laboratory Dispatch, Inward In-Check & Conditioning]
               │
               ▼
[8. Physical, Tensile & Cyclic Testing Execution]
               │
               ▼
[9. Raw Digital Data Return & Package Handover]
               │
               ▼
[10. Three-Tier Data Quality Audit & Provenance Verification Gate]
               │
               ▼
[11. Ingestion into Project Schema (FabricMeasurementData)]
               │
               ▼
[12. Virtual Coupon Calibration & Benchmark Execution]
```

---

## 2. Step-by-Step Execution Specifications

### Step 1: Material Sourcing & Supplier Identification
- **Responsible Party:** Materials Research Engineer / Procurement Coordinator.
- **Required Inputs:** `MATERIAL_PROCUREMENT_SPECIFICATION.md` (reconciled targets: $165\text{ g/m}^2$, $155–175\text{ g/m}^2$ screening range).
- **Outputs:** Verified contact list of candidate mills (Teejay Lanka, Hayleys Fabric, Stretchline) and developmental sample stockists.
- **Approval Required:** Project Engineering Lead approval of candidate fabric specifications.
- **Potential Blockers:** High mill minimum order quantities (MOQs) or non-availability of sample cuts.
- **Acceptance Criteria:** Supplier confirms availability of $3.5\text{ to }4.0\text{ m}$ of circular single jersey and developmental sample tracking.

### Step 2: Supplier Technical Evidence & Lot Verification
- **Responsible Party:** Materials Research Engineer.
- **Required Inputs:** Mill commercial invoices, Technical Data Sheets (TDS), Mill Test Certificates (MTC).
- **Outputs:** Verified supplier metadata (article code, lot number, machine gauge, certified fiber blend).
- **Approval Required:** Quality Assurance Specialist sign-off on documentation authenticity.
- **Potential Blockers:** Missing fiber composition certification or unverified yarn origins.
- **Acceptance Criteria:** Certified fiber content by mass provided; composition is **not** assumed.

### Step 3: Laboratory RFQ Issue & Technical Dialogue
- **Responsible Party:** Textile Testing Coordinator.
- **Required Inputs:** `LAB_TEST_REQUEST_AND_RFQ.md`, `LABORATORY_CANDIDATE_REGISTER.md`.
- **Outputs:** Formal RFQ packages issued to candidate laboratories (SGS Lanka [TL 003-03], Bureau Veritas, Intertek, Univ. of Moratuwa).
- **Approval Required:** Engineering Project Coordinator sign-off on RFQ text.
- **Potential Blockers:** Commercial laboratory reluctance to export continuous raw $(t, \Delta L, F)$ CSV time series.
- **Acceptance Criteria:** Written technical confirmation from laboratory acknowledging raw data export requirements at $\ge 10\text{ Hz}$ ($\ge 50\text{ Hz}$ for high rate).

### Step 4: Laboratory Selection & Testing Agreement
- **Responsible Party:** Engineering Project Coordinator.
- **Required Inputs:** Completed Laboratory Response Matrices, formal written quotations, and active accreditation schedules.
- **Outputs:** Signed commercial purchase order, agreed test schedule, and assigned laboratory project ID.
- **Approval Required:** User / Project Director financial and commercial approval.
- **Potential Blockers:** Laboratory machine backlog or clamp fixture incompatibility.
- **Acceptance Criteria:** Formal written test booking with accredited ISO 17025 laboratory or calibrated academic research facility.

### Step 5: Sample Procurement & Receiving Inspection
- **Responsible Party:** Materials Coordinator.
- **Required Inputs:** Physical fabric delivery from mill or authorized stockist.
- **Outputs:** Inspected roll yardage logged into repository inventory.
- **Approval Required:** Visual quality inspection sign-off.
- **Potential Blockers:** Fabric transit damage, oil stains, excessive spirality ($> 3\%$), or width shortfall ($< 145\text{ cm}$).
- **Acceptance Criteria:** Clean, uncreased fabric roll meeting screening range ($155–175\text{ g/m}^2$).

### Step 6: Specimen Preparation, Labeling & Chain of Custody
- **Responsible Party:** Laboratory QA Specialist / Precision Cutter.
- **Required Inputs:** `SPECIMEN_QUANTITY_AND_CUTTING_PLAN.md`, `SPECIMEN_CHAIN_OF_CUSTODY.md`.
- **Outputs:** 102 labeled jersey specimens (dedicated series) + 15 non-destructive spots, packaged with Tyvek tags and custody form.
- **Approval Required:** Directional grain alignment audit (verified course vs. wale vs. 45° cuts).
- **Potential Blockers:** Edge curling during cutting or off-axis alignment error ($> 0.5^\circ$).
- **Acceptance Criteria:** $100\%$ of specimens labeled strictly within outer $25\text{ mm}$ clamping margins with correct directional arrows.

### Step 7: Laboratory Dispatch, Inward In-Check & Conditioning
- **Responsible Party:** Textile Testing Coordinator / Lab Receiving Staff.
- **Required Inputs:** Interleaved flat specimen packaging, chain-of-custody dispatch form.
- **Outputs:** Signed laboratory receipt, laboratory inward job number, conditioning chamber log.
- **Approval Required:** Laboratory receiving technician sign-off on package condition.
- **Potential Blockers:** Transit damage or specimen count mismatch upon lab receipt.
- **Acceptance Criteria:** 24-hour conditioning in ISO 139 atmosphere verified by continuous temperature/humidity chart.

### Step 8: Physical, Tensile & Cyclic Testing Execution
- **Responsible Party:** Laboratory Testing Officer / UTM Operator.
- **Required Inputs:** Test schedule (Module A, B1, B2, C), calibrated Instron/CRE tensile machine.
- **Outputs:** Monotonic tensile runs, 5-cycle loading/unloading runs, timed recovery measurements (60s, 30m, 24h).
- **Approval Required:** Laboratory supervisor sign-off on test execution compliance.
- **Potential Blockers:** Jaw slippage on elastane knits or specimen clamp-line breaks.
- **Acceptance Criteria:** Zero jaw breaks within the $100\text{ mm}$ gauge; all 5 cycles completed per specimen.

### Step 9: Raw Digital Data Return & Package Handover
- **Responsible Party:** Laboratory Quality Manager.
- **Required Inputs:** Completed test runs on computerized UTM.
- **Outputs:** Complete digital data handover package containing raw CSV streams, metadata, and formal report.
- **Approval Required:** Preliminary file integrity check by Textile Testing Coordinator.
- **Potential Blockers:** Laboratory delivering only PDF summaries without underlying raw time-series CSVs.
- **Acceptance Criteria:** All requested CSV files present with uncompressed raw force, displacement, and time columns.

### Step 10: Three-Tier Data Quality Audit & Provenance Verification Gate
- **Responsible Party:** Simulation QA Lead / Principal Software Engineer.
- **Required Inputs:** Digital handover package, `CLOSE_FIT_LAB_DATA_GUIDE.md` validation rules.
- **Outputs:** Formal Data Quality Audit Report and provenance status update (`VERIFIED` or `REJECTED`).
- **Approval Required:** Mandatory project engineering approval; **must pass Section 4 Category A Gate**.
- **Potential Blockers:** Uncalibrated load cells, smoothed curves, missing unloading phases, or corrupted headers.
- **Acceptance Criteria:** 100% compliance with Category A Data-Integrity Gates.

### Step 11: Ingestion into Schema (`FabricMeasurementData`)
- **Responsible Party:** C++ Simulation Integration Engineer.
- **Required Inputs:** Verified laboratory CSV files, `data/schemas/primary_fabric_measurement_schema.json`.
- **Outputs:** C++ data structure populated via `FabricMeasurementData::loadFromJson()`; unit test pass in `test_fabric_measurement_ingestion`.
- **Approval Required:** C++ build and test pass.
- **Potential Blockers:** Schema validation failure due to unexpected column formatting or non-standard missing value tokens.
- **Acceptance Criteria:** Ingestion unit test passes without warnings; provenance record registered as `REAL_PHYSICAL_MEASUREMENT`.

### Step 12: Virtual Coupon Calibration & Benchmark Execution
- **Responsible Party:** Computational Mechanics Engineer / QA Lead.
- **Required Inputs:** Ingested physical material record, `FabricCalibrationBenchmarks.h`.
- **Outputs:** Calibrated orthotropic non-linear tensile curves ($T(\varepsilon)$ knots for course and wale); coupon benchmark report.
- **Approval Required:** Verification that virtual tensile coupon matches physical laboratory curve within acceptable tolerance ($\pm 5\%$).
- **Potential Blockers:** Secant solver divergence under steep elastomeric stiffening.
- **Acceptance Criteria:** Strip tensile coupon benchmark passes; model is ready for garment simulation re-validation.

---

## 3. Laboratory Data Handover Specifications

The laboratory handover must adhere strictly to the conventions of `data/templates/close_fit_material/` and `CLOSE_FIT_LAB_DATA_GUIDE.md`:
1. **Original Machine Instrument Files:** Unaltered proprietary files (e.g. Instron `.is_tens_raw`, `.dat`, `.csv`) directly from the testing machine workstation.
2. **Standardized Raw Data CSVs:** Formatted per the 6 repository templates:
   - `specimen_metadata_template.csv`
   - `physical_raw_data_template.csv`
   - `tensile_raw_data_template.csv`
   - `cyclic_tensile_raw_data_template.csv`
   - `elastic_binding_raw_data_template.csv`
   - `derived_measurements_template.csv`
3. **Data Integrity Rules:**
   - **No Averaged Curves:** Raw force-extension data must be preserved individually for every specimen. Averaged, smoothed, or filtered curves are strictly prohibited as primary evidence.
   - **Cycle Independence:** Every loading and unloading phase of the 5 cycles must be logged sequentially with explicit `cycle_number` (1 to 5) and `phase` (`LOADING` or `UNLOADING`).
   - **Original Units:** The raw load-cell reading must be preserved in its native unit (e.g. `N`, `kN`, `lbf`, `kgf`) in `force_raw` with the unit stated in `force_raw_unit`. Converted values are reported in `force_N_lab`.
   - **Missing Value Conventions:**
     - `NA`: Field has no physical meaning for this row (e.g. `cycle_number` for monotonic test).
     - `NR`: Field applies but was not recorded.
     - **Forbidden:** Empty cells, spaces, dashes (`-`), `none`, `?`, or using `0` as an unknown indicator.

---

## 4. Re-Engineered Three-Tier Quality-Control Framework

To ensure engineering rigor while eliminating unjustified rejections of real physical behavior, all evaluation criteria are partitioned into three distinct tiers:

```
┌────────────────────────────────────────────────────────────────────────────────────────┐
│ TIER A: MANDATORY DATA-INTEGRITY GATES (Pass / Fail)                                   │
│ Strict technical requirements on traceability, calibration, un-smoothed data, and      │
│ standard conditioning. Failure at Tier A results in REJECTION of the dataset.          │
├────────────────────────────────────────────────────────────────────────────────────────┤
│ TIER B: MATERIAL CHARACTERIZATION OBSERVATIONS (Recorded Diagnostics)                  │
│ Empirical material properties (modulus ratios, rate sensitivity, hysteresis area,      │
│ residual set). Measured and reported as characterization facts; NEVER rejected.        │
├────────────────────────────────────────────────────────────────────────────────────────┤
│ TIER C: PROJECT-SPECIFIC SUITABILITY DECISIONS (Design Decisions)                      │
│ Evaluation of whether the tested material meets boxer briefs design requirements       │
│ (areal density, thickness, retention force). Separate from physical data validity.    │
└────────────────────────────────────────────────────────────────────────────────────────┘
```

### 4.1 Tier A: Mandatory Data-Integrity Gates (Hard Rejection if Failed)

| # | Integrity Criterion | Requirement | Technical Justification | Source Standard | Pass/Fail |
|---|---|---|---|---|---|
| **A1** | **Specimen Traceability** | Specimen IDs in CSV match submission manifest exactly | Ensures unbroken chain-of-custody from fabric roll to solver | ISO 17025 §7.4 | [ ] |
| **A2** | **Material & Lot Identity** | Mill name, article code, and lot number fully documented | Prevents untraceable or mixed-lot fabric contamination | ISO 17025 §7.8 | [ ] |
| **A3** | **Directional Attribution** | `direction` explicitly marked (`C`, `W`, `B45`, `NA`) per specimen | Orthotropic XPBD solvers require exact grain orientation | Research §2 | [ ] |
| **A4** | **Un-smoothed Raw Telemetry**| High-frequency raw data stream present; zero post-filtering | Algorithmic curve fitting requires raw data without spline bias | Research §3 | [ ] |
| **A5** | **Explicit Units** | Native unit in `force_raw_unit`; explicit timestamps and displacements | Eliminates unit conversion and scale errors | Guide §1 | [ ] |
| **A6** | **Instrument Identification**| UTM model, serial number, and load-cell ID recorded | Ensures reproducibility and hardware auditability | ISO 17025 §6.4 | [ ] |
| **A7** | **In-Date Calibration** | Valid, in-date calibration certificate for load cells and sensors | Guarantees absolute force and displacement measurement accuracy | ISO 17025 §6.5 | [ ] |
| **A8** | **Standard Conditioning** | ISO 139 atmosphere ($20\pm 2^\circ\text{C}$, $65\pm 4\%$) logged $\ge 24\text{ h}$ | Cotton/elastane tensile modulus varies significantly with humidity | ISO 139 | [ ] |
| **A9** | **Damage & Slippage Audit** | Zero clamp slippage; zero jaw-edge breaks within gauge length | Jaw breaks and slippage yield invalid, artificially low moduli | EN 14704-1 | [ ] |
| **A10**| **Replicate Count** | Minimum 4 valid replicate test runs per configuration | Provides statistical power to isolate material variance | ASTM D4964 | [ ] |
| **A11**| **Raw / Derived Separation** | Raw instrument data and derived summaries stored in separate files | Preserves uncorrupted raw evidence for future re-analysis | Methodology §0 | [ ] |
| **A12**| **Provenance Sign-Off** | Signed test certificate from accredited or certified test facility | Enforces repository anti-fabrication mandate | Rule §4 | [ ] |

---

### 4.2 Tier B: Material Characterization Observations (Recorded Diagnostics)

These observations characterize the true physical behavior of the material. **Under no circumstances may a dataset passing Tier A be rejected because an observation in Tier B differs from a theoretical expectation.**

| Diagnostic Parameter | Measurement Method | Physical Phenomenon & Interpretation | Action on Observation |
|---|---|---|---|
| **Course / Wale Modulus Ratio ($E_C / E_W$)** | Initial tangent modulus ratio at $\varepsilon \le 2\%$ | Single jersey knits typically exhibit lower modulus along courses ($E_C < E_W$), but tight knit stitches or textured yarns can alter this ratio. | **Record actual ratio.** Feed directly into orthotropic solver axes. |
| **Rate-Dependent Stiffness Variation** | Tangent modulus comparison at 50, 500, 2000 mm/min | Elastomeric yarns exhibit viscoelastic stiffening, but thermal self-heating at high rates can attenuate modulus. | **Record actual modulus vs rate.** Document non-linear rate dependence. |
| **Cycle-to-Cycle Residual Set ($\varepsilon_{\text{set}, k}$)** | Unloaded gauge length after each cycle ($k = 1\dots 5$) | Rapid initial set during cycle 1 followed by cyclic shakedown. Knits with loose elastane plating may show gradual set accumulation. | **Record residual set curve.** Informs XPBD permanent set modeling. |
| **Hysteresis Dissipation Area ($\Delta U_{\text{hyst}}$)** | Enclosed area between loading and unloading curves | Measures internal viscoelastic dissipation and frictional loop damping. | **Record energy loss per cycle.** Used to calibrate cloth solver damping. |
| **Loading / Unloading Curve Separation** | Vertical force gap $F_{\text{load}}(\varepsilon) - F_{\text{unload}}(\varepsilon)$ | Quantifies elasticity lag. If unloading curve approaches zero force prematurely, fabric exhibits loose recovery. | **Record unloading trajectory.** Prevents artificial garment ballooning. |
| **Large-Strain Stiffening Threshold** | Strain $\varepsilon_{\text{lock}}$ where tangent modulus sharply increases | Loop jamming threshold where yarn-on-yarn contact transitions to fiber tension. | **Record lock-up strain.** Informs non-linear spline upper knots. |
| **Specimen-to-Specimen Variance** | Standard deviation and 95% confidence intervals per replicate set | Reflects natural commercial knitting variance across cylinder needles. | **Report mean $\pm$ SD.** Account for variance in motion limits. |

---

### 4.3 Tier C: Project-Specific Garment Suitability Decisions

These criteria evaluate whether the tested material is suitable for close-fitting boxer briefs. A failure at Tier C indicates that the fabric lot may not match the design intent, but **does not invalidate the physical measurement data**.

| Parameter | Preferred Screening Target | Engineering Significance | Suitability Decision if Outside Target |
|---|---|---|---|
| **Areal Density** | $155\text{ to }175\text{ g/m}^2$ (nominal 165) | Determines garment mass and drape under gravity | If $< 155$: Fabric may be too sheer/light; If $> 175$: Fabric may be too heavy for summer underwear. (Data valid). |
| **Thickness** | $0.40\text{ to }0.50\text{ mm}$ (at 0.5–1.0 kPa) | Controls cloth collision offset and bending resistance | If $> 0.50\text{ mm}$: Collision offset must be increased in simulation. (Data valid). |
| **Fibre Composition** | Target 95% Cotton / 5% Elastane | Ensures breathability, soft hand, and elastic recovery | If elastane $< 4\%$: Recovery may be insufficient; If elastane $> 8\%$: Compression may be excessive. (Data valid). |
| **Band Working Extension** | $80–120\%$ elongation under 15 N (Material B2) | Generates comfortable retention without excessive skin pressure | If too stiff: Band will dig into waist; If too loose: Garment will slip down hips. (Data valid). |

---

## 5. Blank Project Tracking Table

The following tracking table is maintained by the project team during execution:

| Step | Milestone Task | Responsible Lead | Target Date | Actual Date | Gate Approval | Status (Pending/In-Progress/Done) |
|---|---|---|---|---|---|---|
| **1** | Material Specification & Mill Outreach | Materials Coord. | YYYY-MM-DD | | | **Pre-Procurement Planning** |
| **2** | Mill Technical Datasheets & Batch Verification | Materials Coord. | YYYY-MM-DD | | | Pending |
| **3** | Laboratory RFQ Distribution (Tier 1 Labs) | Testing Coord. | YYYY-MM-DD | | | Pending (Ready for Human Approval) |
| **4** | Laboratory Selection & Commercial Booking | Project Coord. | YYYY-MM-DD | | | Pending |
| **5** | Fabric Sample Receipt & Roll In-Check | Materials Coord. | YYYY-MM-DD | | | Pending |
| **6** | Specimen Precision Cutting & Tyvek Tagging | QA Specialist | YYYY-MM-DD | | | Pending |
| **7** | Specimen Dispatch & Laboratory Receipt | Testing Coord. | YYYY-MM-DD | | | Pending |
| **8** | Specimen ISO 139 Conditioning | Lab Staff | YYYY-MM-DD | | | Pending |
| **9** | Physical & Tensile Testing Execution | Lab Staff | YYYY-MM-DD | | | Pending |
| **10** | Cyclic 5-Cycle & Recovery Testing Execution | Lab Staff | YYYY-MM-DD | | | Pending |
| **11** | Digital Data Handover Package Receipt | Testing Coord. | YYYY-MM-DD | | | Pending |
| **12** | Three-Tier Quality Gate Audit | Sim QA Lead | YYYY-MM-DD | | | Pending |
| **13** | Ingestion into `FabricMeasurementData` | Integration Eng. | YYYY-MM-DD | | | Pending |
| **14** | Virtual Coupon Model Calibration Benchmark | Simulation Eng. | YYYY-MM-DD | | | Pending |
