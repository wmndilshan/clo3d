# Laboratory Test Request & Request for Quotation (RFQ): Close-Fit Textile Characterization

**Project:** CLO3D Atelier — Garment Simulation Workstation  
**Document ID:** `LAB_TEST_REQUEST_AND_RFQ`  
**Date:** 2026-11-14  
**Author:** Textile Testing Coordinator, Laboratory Test-Method Reviewer & Project Engineering Lead  
**Status:** **REVISED RFQ PACKAGE & LABORATORY RESPONSE MATRIX (PRE-PROCUREMENT PLANNING — NOT DISPATCHED)**  

---

## 0. Technical Revision & Audit Summary (2026-11-14)

Following an independent technical consistency audit, this RFQ package has been restructured:
1. **Separation of Existing Baseline vs Alternative Elastic:**
   - **Module A & B1:** Covers characterization of the existing single jersey body fabric and the existing self-fabric waistband binding baseline.
   - **Module B2:** Optional quotation module for alternative woven elastic webbing or heavy rib, clearly marked as contingent on a formal project decision gate.
2. **True Strain-Rate Test Design:** The rate sensitivity test is structured as a true, comparable experiment: 30% cyclic loading across all three proposed rates (50 mm/min, 500 mm/min, and 2000 mm/min) under identical specimen geometry ($50 \times 200\text{ mm}$, $100\text{ mm}$ gauge).
3. **Terminology Correction for 45° Bias:** Formally corrected to **45° bias tensile characterization — not a pure shear measurement**. Laboratories are asked separately whether they can provide a validated pure shear test fixture (e.g. Kawabata KES-FB1).
4. **Friction Scope Correction:** Removed assertions that ASTM D1894 is an accredited textile skin-friction standard. The friction item is structured as an inquiry: labs are invited to propose a validated textile friction method (e.g. KES-FB4) or quote a custom exploratory sled test against a documented skin simulant.
5. **Itemized Pricing Breakdown & Laboratory Response Matrix:** Laboratories must quote standard accredited tests separately from custom telemetry, high-speed data capture, and non-accredited cyclic sequences. A structured response matrix template is provided.

---

## 1. Project Overview & Testing Objectives

CLO3D Atelier is an advanced 3D garment workstation and cloth simulation platform. We are calibrating an orthotropic, non-linear Extended Position-Based Dynamics (XPBD) cloth simulation model for close-fitting underwear garments (`BoxerBriefs` and `Briefs`).

To replace estimated simulation presets with empirical physical data, we require laboratory physical testing, monotonic tensile testing, and 5-cycle loading/unloading characterization of:
1. **Material A:** Cotton/elastane single jersey knit (body fabric).
2. **Material B1:** Self-fabric waistband binding (baseline construction).
3. **Material B2 (Optional):** Narrow woven elastic webbing (alternative construction).

### Critical Data Requirement: Raw Time-Series Export
Unlike standard apparel compliance testing where only scalar summaries (e.g. peak force, elongation at break) are reported, **our computer simulation solvers require the continuous raw digital force–displacement time series** for every loading and unloading cycle.

The quotation must confirm whether the laboratory can export uncompressed, un-smoothed digital ASCII/CSV instrument files from the universal testing machine (UTM).

---

## 2. Test Requisition Modules

Please provide itemized quotations across the following structured modules:

### Module A: Cotton/Elastane Single Jersey (Body Fabric — Mandatory)

| Item | Test Description | Proposed Standard Reference | Direction / Orientation | Test Parameters & Loading | Minimum Required Data Channels |
|---|---|---|---|---|---|
| **A1** | Standard Conditioning | ISO 139 ($20 \pm 2^\circ\text{C}$, $65 \pm 4\%\text{ RH}$) | All specimens | $\ge 24\text{ hours}$ relaxed flat | Continuous temperature & RH log |
| **A2** | Areal Density (Fabric Weight) | ISO 3801 / ASTM D3776 Option C | Non-directional | 5 circular specimens ($100\text{ cm}^2$) | Individual specimen mass (g), mean $\text{g/m}^2$, SD |
| **A3** | Fabric Thickness | ISO 5084 | Non-directional | Foot area $20\text{ cm}^2$, pressure $0.5\text{ to }1.0\text{ kPa}$ | 10 readings on PHY-01 discs, mean (mm), SD |
| **A4** | Stitch Density | EN 14971 / ISO 7211-2 | Course & Wale | 5 locations on PHY-01 discs | Courses/cm, wales/cm, mean, SD |
| **A5** | Fiber Composition Analysis | ISO 1833-1 / AATCC 20A | Representative swatch | Quantitative chemical selective dissolution | Certified % cotton, % elastane by mass |
| **A6** | Monotonic Tensile to 60% / Break | EN 14704-1 Method A (Strip) | 5 Course, 5 Wale ($50 \times 100\text{ mm}$ gauge) | Rate: $500\text{ mm/min}$; pre-tension $\le 0.05\text{ N}$ | **Raw $(t, \Delta L, F)$ CSV at $\ge 10\text{ Hz}$**; peak force, max elongation |
| **A7** | 5-Cycle Cyclic Tensile (20% Target) | EN 14704-1 adapted | 5 Course, 5 Wale ($50 \times 100\text{ mm}$ gauge) | Rate: $500\text{ mm/min}$; 5 cycles to 20% strain; 60s hold | **Raw loading/unloading CSV for all 5 cycles**; residual set @ 60s, 30m, 24h |
| **A8** | 5-Cycle Cyclic Tensile (30% Target) | EN 14704-1 adapted | 5 Course, 5 Wale ($50 \times 100\text{ mm}$ gauge) | Rate: $500\text{ mm/min}$; 5 cycles to 30% strain; 60s hold | **Raw loading/unloading CSV for all 5 cycles**; residual set @ 60s, 30m, 24h |
| **A9** | 5-Cycle Cyclic Tensile (40% Target) | EN 14704-1 adapted | 5 Course, 5 Wale ($50 \times 100\text{ mm}$ gauge) | Rate: $500\text{ mm/min}$; 5 cycles to 40% strain; 60s hold | **Raw loading/unloading CSV for all 5 cycles**; residual set @ 60s, 30m, 24h |
| **A10** | True Strain-Rate Comparison (30% Cyclic) | EN 14704-1 adapted | 3 Course, 3 Wale at $50\text{ mm/min}$; 3 Course, 3 Wale at $2000\text{ mm/min}$* | 5 cycles to 30% strain at specified rates | **Raw loading/unloading CSV per rate** ($\ge 50\text{ Hz}$ at $2000\text{ mm/min}$) |

*\*Note on Rate Comparison: If the laboratory confirms that Item A8 (CYC-C30/W30 at $500\text{ mm/min}$) serves as the intermediate rate benchmark, dedicated specimens are only required for $50\text{ mm/min}$ and $2000\text{ mm/min}$.*

---

### Module B1: Existing Self-Fabric Waistband Baseline (Mandatory)

| Item | Test Description | Proposed Standard Reference | Specimen Configuration | Test Parameters | Key Deliverables Required |
|---|---|---|---|---|---|
| **B1** | Finished Self-Fabric Sewn Loop Tension | Adapted loop test | 5 sewn circular loops ($80\text{ mm}$ wide, relaxed circ. $\approx 720\text{ mm}$) | Dual-pin fixture; extend to circumference $800–900\text{ mm}$ | Loop force vs extension curve; relaxed circumference before/after |

---

### Module B2: Optional Alternative Woven Elastic Webbing (Quote Separately — Decision Gate Contingent)

| Item | Test Description | Proposed Standard Reference | Specimen Configuration | Test Parameters | Key Deliverables Required |
|---|---|---|---|---|---|
| **B2-1** | Relaxed Dimensions & Linear Density | Direct physical audit | 5 cut lengths ($1.0\text{ m}$) | Conditioned flat, zero tension | Measured width (mm), linear density (g/m) |
| **B2-2** | Monotonic Tensile to 100% / Limit | EN 14704-3 / ASTM D4964 | 5 tape strips ($35 \times 250\text{ mm}$) | Rate: $500\text{ mm/min}$; $100\text{ mm}$ gauge | Raw CSV time series $(t, \Delta L, F)$; load at 50% and 100% |
| **B2-3** | 5-Cycle Cyclic ($40, 60, 80\%$ Target) | EN 14704-3 adapted | 5 replicates per target (15 total) | Rate: $500\text{ mm/min}$; 5 cycles; 60s recovery | Raw cyclic loading/unloading curves; permanent set |
| **B2-4** | Rate Sensitivity ($50, 2000\text{ mm/min}$) | EN 14704-3 adapted | 3 strips per non-standard rate (6 total)| 5 cycles to 60% extension at stated rates | Raw load-extension curves per rate |
| **B2-5** | Finished Sewn Band Loop Test | ASTM D4964 loop test | 5 pre-sewn circular loop bands | Dual-pin loop rig | Loop tension at target waist circumference |

---

### Module C: Optional Advanced Characterization (Quote Separately)

| Item | Test Description | Proposed Reference Method | Specimen Replicates | Key Deliverables / Questions for Laboratory |
|---|---|---|---|---|
| **C1** | 45° Off-Axis Strip Tensile Characterization | EN 14704-1 adapted (45° bias) | 5 strips cut at $45.0^\circ$ to wales | Raw CSV load-extension curve; **labelled strictly as 45° off-axis tensile, not pure shear** |
| **C2** | Validated Pure Shear Fixture Inquiry | Kawabata KES-FB1 / ASTM D7078 / Custom | State proposed fixture | Please state available pure shear fixtures, applicable standard, specimen geometry, and accreditation status |
| **C3** | Fabric Surface Friction Inquiry | Standard textile friction or adapted sled | 3 Course, 3 Wale | State if lab possesses KES-FB4 surface tester. If quoting adapted sled: specify skin-simulant counterface, normal load, and sliding speed |
| **C4** | Cantilever Bending Stiffness | ISO 9073-7 / ASTM D1388 | 5 Course, 5 Wale | Flexural rigidity ($G$), bending length ($c$), mean and SD |

---

## 3. Laboratory Response Matrix (To Be Completed by Laboratory)

Laboratories are requested to return quotations in the structured format below:

```text
====================================================================================================================================
Item  Requested Test            Proposed Method & Edition  Accredited?  Equipment / Grips  Replicates  Channels  Sampling Rate  Price
====================================================================================================================================
A1    Conditioning (ISO 139)    _________________________  [ ]Yes [ ]No _________________  All         T, RH     Periodic       _____
A2    Areal Mass (ISO 3801)     _________________________  [ ]Yes [ ]No _________________  5           Mass, g   Single         _____
A3    Thickness (ISO 5084)      _________________________  [ ]Yes [ ]No _________________  10 spots    Thk, mm   Single         _____
A4    Stitch Density (EN 14971) _________________________  [ ]Yes [ ]No _________________  5 spots     Count/cm  Single         _____
A5    Fibre Blend (ISO 1833)    _________________________  [ ]Yes [ ]No _________________  2           % blend   Single         _____
A6    Monotonic Tensile         _________________________  [ ]Yes [ ]No _________________  10 strips   t, ΔL, F  ≥ 10 Hz        _____
A7-9  5-Cycle Cyclic Tensile    _________________________  [ ]Yes [ ]No _________________  30 strips   t, ΔL, F  ≥ 10 Hz        _____
A10   Rate Sensitivity          _________________________  [ ]Yes [ ]No _________________  12 strips   t, ΔL, F  ≥ 50 Hz        _____
B1    Self-Fabric Loop Test     _________________________  [ ]Yes [ ]No _________________  5 loops     t, ΔL, F  ≥ 10 Hz        _____
B2    Optional Elastic Webbing  _________________________  [ ]Yes [ ]No _________________  34 strips   t, ΔL, F  ≥ 10-50 Hz     _____
C1    45° Bias Off-Axis Tensile _________________________  [ ]Yes [ ]No _________________  5 strips    t, ΔL, F  ≥ 10 Hz        _____
C2    Pure Shear Fixture        _________________________  [ ]Yes [ ]No _________________  ____        ________  _______        _____
C3    Friction (Surface / Skin) _________________________  [ ]Yes [ ]No _________________  6 swatches  μs, μk    _______        _____
C4    Bending Stiffness         _________________________  [ ]Yes [ ]No _________________  10 strips   Bending L Single         _____
====================================================================================================================================
Summary Commercial Terms:
- Standard Turnaround Time: ________ working days
- Expedited Turnaround Time (if available): ________ working days (Surcharge: ____%)
- Raw CSV Export Surcharge (if applicable): ________
- Specimen Preparation Preference: [ ] Continuous roll for in-house die cutting   [ ] Pre-cut specimens from submitter
- Active ISO/IEC 17025 Accreditation Certificate & Schedule Attached: [ ] Yes   [ ] No
====================================================================================================================================
```

---

## 4. Formal RFQ Inquiry Email Draft

```text
Subject: RFQ: Physical & Cyclic Tensile Testing for Cloth Simulation Calibration (CLO3D Atelier Project)

Dear Softlines Testing & Commercial Laboratory Team,

We are requesting a formal quotation for physical characterization, monotonic tensile, and multi-cycle stretch and recovery testing on intimate-apparel materials for computational cloth simulation calibration.

Materials to be Evaluated:
1. Module A: Cotton/elastane circular single jersey knit (body fabric, nominal 165 g/m²).
2. Module B1: Self-fabric waistband binding baseline (sewn circular loop tension).
3. Module B2 (Optional): 35 mm woven plush-back elastic webbing (subject to project approval).
4. Module C (Optional): 45° off-axis tensile characterization, friction, and bending stiffness.

Critical Technical Requirement: Continuous Raw Time-Series Data Export
Because our cloth simulation solvers calibrate non-linear force-displacement curves, we require uncompressed digital raw ASCII/CSV instrument files recording elapsed time (s), crosshead extension (mm), and force (N) at a sampling rate of ≥ 10 Hz (≥ 50 Hz for high-speed trials) for every loading and unloading cycle, in addition to standard summary test reports.

Please review the attached technical schedule (Document ID: LAB_TEST_REQUEST_AND_RFQ) and provide:
1. A completed Laboratory Response Matrix with line-item pricing for Modules A, B1, B2, and C.
2. Confirmation of your facility's capability to export raw uncompressed CSV telemetry from your universal testing machine (e.g. Instron Bluehill).
3. Your standard and expedited turnaround times.
4. Your current ISO/IEC 17025 accreditation certificate and relevant technical schedule.
5. Your preference regarding receiving continuous conditioned yardage for in-house die-cutting versus pre-cut specimens.

Thank you for your assistance. We look forward to receiving your quotation.

Kind regards,

[Name]
Textile Testing Coordinator & Project Engineering Lead
CLO3D Atelier Simulation Project
[Contact Number]
[Colombo, Sri Lanka]
```
