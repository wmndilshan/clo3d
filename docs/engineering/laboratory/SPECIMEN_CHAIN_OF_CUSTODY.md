# Specimen Identification, Labeling & Chain-of-Custody Protocol

**Project:** CLO3D Atelier — Garment Simulation Workstation  
**Subsystem:** Boxer Briefs Material Testing Campaign  
**Document ID:** `SPECIMEN_CHAIN_OF_CUSTODY`  
**Date:** 2026-11-14  
**Author:** Laboratory Quality-Assurance Specialist & Test-Method Reviewer  
**Status:** **REVISED CHAIN-OF-CUSTODY & TRACEABILITY PROTOCOL (PRE-PROCUREMENT PLANNING)**  

---

## 0. Technical Revision & Audit Summary (2026-11-14)

Following an independent technical consistency audit:
1. **Directional Terminology Reconciled:** The `B45` direction code is formally designated as **45° off-axis bias tensile characterization — not a pure shear measurement**.
2. **Material B Separation in Identifier Schema:**
   - Self-fabric waistband baseline loops cut from the single jersey roll are tracked under Material A (`CFJ01-C-LOOP-NN`).
   - Alternative woven elastic webbing specimens (if approved at decision gate) are tracked under Material B2 (`CFE01-NA-BTEN-NN`, `CFE01-NA-BCYC-NN`, `CFE01-NA-SEW-NN`).
3. **Specimen Count Alignment:** Total physical coupon counts reconciled with `SPECIMEN_QUANTITY_AND_CUTTING_PLAN.md` (102 physical cut coupons for Material A dedicated series + 15 non-destructive measurement spots; 47 physical specimens for Material B2 if activated).
4. **Friction Status:** Test code `FRC` designated as **custom exploratory friction test (non-accredited research)**.

---

## 1. Traceability Principles & Architecture

To satisfy the simulation engine's anti-fabrication provenance checks (`canClaimPhysicalValidation()` in `FabricCalibrationReadiness.h`), every specimen tested in an accredited laboratory must carry an unbroken, verifiable audit trail:

$$\text{Mill Production Lot} \longrightarrow \text{Roll Receipt} \longrightarrow \text{Conditioning} \longrightarrow \text{Precision Cutting} \longrightarrow \text{Specimen ID} \longrightarrow \text{Lab Test ID} \longrightarrow \text{Raw CSV File}$$

No data point may be admitted into the simulation solver without explicit provenance metadata linking back to its physical roll, cutting orientation, testing machine load cell, and laboratory technician.

---

## 2. Standard Specimen Identifier Schema

All physical specimen tags, cutting logs, laboratory records, and CSV rows must use the standardized identifier format established in `CLOSE_FIT_LAB_DATA_GUIDE.md`:

$$\mathbf{\langle material\_id\rangle - \langle dir\rangle - \langle test\rangle - \langle NN\rangle}$$

### 2.1 Field Definitions

| Component | Allowed Values | Description | Example |
|---|---|---|---|
| `material_id` | Alphanumeric (5 chars) | Assigned material lot identifier | `CFJ01` (Cotton/Elastane Jersey, Lot 01)<br>`CFE01` (Alternative Elastic Webbing, Lot 01) |
| `dir` | `C`, `W`, `B45`, `BX`, `NA` | Principal grain direction of tensile axis | `C` = Course (transverse / weft)<br>`W` = Wale (longitudinal / warp)<br>`B45` = 45° off-axis bias tensile<br>`NA` = Non-directional (elastic tape or physical discs) |
| `test` | Alpha code (3–5 chars) | Planned test type | `PHY` = Physical (weight/thickness)<br>`TEN` = Monotonic tensile to 60%/break<br>`CY20` = 5-cycle cyclic (20% target)<br>`CY30` = 5-cycle cyclic (30% target)<br>`CY40` = 5-cycle cyclic (40% target)<br>`R050` = Rate sensitivity @ 50 mm/min<br>`R500` = Rate sensitivity @ 500 mm/min<br>`R2K` = Rate sensitivity @ 2000 mm/min<br>`LOOP` = Self-fabric baseline sewn loop<br>`BTEN` = Elastic tape monotonic tensile<br>`BCYC` = Elastic tape cyclic tensile<br>`BSEW` = Finished elastic band loop<br>`FRC` = Exploratory friction test<br>`SP` = Unassigned reserve spare |
| `NN` | Two digits (`01`–`99`) | Sequential replicate index | `01`, `02`, `03`... |

### 2.2 Specimen ID Examples
- `CFJ01-C-TEN-01`: Jersey Lot 01, Course direction, monotonic tensile test, replicate 1.
- `CFJ01-W-CY30-04`: Jersey Lot 01, Wale direction, 5-cycle cyclic test to 30% elongation, replicate 4.
- `CFJ01-B45-TEN-02`: Jersey Lot 01, 45° off-axis bias tensile test, replicate 2 (**off-axis strip tension, not shear**).
- `CFJ01-C-LOOP-01`: Jersey Lot 01, Course direction, baseline sewn self-fabric waistband loop, replicate 1.
- `CFE01-NA-BTEN-03`: Alternative Elastic Webbing Lot 01, monotonic tape tensile test, replicate 3.
- `CFJ01-C-SP-05`: Jersey Lot 01, Course direction, reserve spare specimen 5.

---

## 3. Physical Labeling & Marking Specifications

Single jersey knit containing elastane curls tightly at cut edges and can lose directional orientation if improperly marked.

### 3.1 Marking Rules
1. **Marking Location:** All physical markings must be applied strictly within the outer $25\text{ mm}$ clamping tab at the top and bottom of the specimen. **No ink, stamps, or stickers may touch the central $100\text{ mm}$ gauge length**, as solvents or pigments can locally alter fiber friction or elastomeric recovery.
2. **Ink Specification:** Water-insoluble, non-bleeding, ethanol-resistant textile marking pen (e.g. Sakura Pen-Touch or Edding 8050).
3. **Face Identification:** Technical face marked with an encircled $\mathbf{F}$ (`[F]`); technical back left unmarked.
4. **Direction Arrow:** Draw an arrow indicating the principal tensile vector:
   - On Course specimens: Arrow pointing across the width, parallel to course rows ($\rightarrow$).
   - On Wale specimens: Arrow pointing along the length, parallel to wale columns ($\uparrow$).
   - On 45° Bias specimens: Arrow pointing along the $45.0^\circ$ cut axis ($\nearrow$).
5. **Specimen Tagging:** Attach a lightweight Tyvek barcoded / handwritten tag to the clamping margin using a rustproof brass mini-pin.

```
+-------------------------------------------------------------+
|  [CFJ01-C-CY30-01]  [F]  ---->  (Top clamping margin: 25mm) |
|  - - - - - - - - - - - - - - - - - - - - - - - - - - - - -  |
|                                                             |
|                                                             |
|            TEST GAUGE AREA: 50 x 100 mm                     |
|            (NO INK, NO DEFECTS, NO STICKERS)                |
|                                                             |
|                                                             |
|  - - - - - - - - - - - - - - - - - - - - - - - - - - - - -  |
|  [CFJ01-C-CY30-01]              (Bottom clamp margin: 25mm) |
+-------------------------------------------------------------+
```

---

## 4. Chain-of-Custody Record Form (Template)

```text
====================================================================================================
                        CLO3D ATELIER — SPECIMEN CHAIN-OF-CUSTODY FORM
====================================================================================================
PROJECT ID: CLO3D-BOXER-BRIEFS-MAT     MATERIAL ID: CFJ01          MATERIAL ROLE: JERSEY_BODY
SUPPLIER: __________________________   ARTICLE: _________________  LOT / BATCH: ___________________
SUPPLIER COMPOSITION: ______________   COLOUR: __________________  ROLL LENGTH RECEIVED: __________
----------------------------------------------------------------------------------------------------

1. PRIMARY MATERIAL RECEIPT & IN-CHECK
   Received By (Name/Title): ___________________________ Date Received: ___________________________
   Packaging Condition: [ ] Clean & Sealed  [ ] Damaged / Creased   Visual Quality: [ ] Pass  [ ] Fail
   Visual Quality Notes (barre, spirality %): _____________________________________________________

2. SPECIMEN PREPARATION & CUTTING
   Cutting Operator: ___________________________________ Date Cut: ________________________________
   Cutting Method:   [ ] Hand Rotary Cutter  [ ] Pneumatic Die  [ ] In-House Laboratory Die
   Selvage Margin Observed (≥ 150 mm): [ ] Yes  [ ] No      Curling Noted: [ ] Mild  [ ] Severe
   Specimens Cut:    Course Strips: _____   Wale Strips: _____  Bias Strips: _____  Density Discs: _____
   Face/Direction Verified by: _________________________ Date Verified: __________________________

3. DISPATCH & TRANSFER TO TESTING LABORATORY
   Carrier / Delivery Method: [ ] Personal Drop-off   [ ] Lab Courier   [ ] Direct Courier
   Dispatched By: ______________________________________ Date Dispatched: _________________________
   Waybill / Tracking Reference: _______________________ Total Package Count: _____________________

4. LABORATORY RECEIVING & LOGGING (To be filled by Receiving Laboratory)
   Laboratory Name: ____________________________________ Facility Location: ______________________
   Received By (Lab Staff Name): _______________________ Date Received: ___________________________
   Laboratory Inward Job / Reference Number: ______________________________________________________
   Package Condition on Arrival: [ ] Intact & Dry     [ ] Breached / Wet / Creased
   Specimen Count Match:         [ ] Exactly Matches Shipping Log     [ ] Discrepancy Noted
   Discrepancies / Physical Anomalies Observed: ___________________________________________________

5. LABORATORY CONDITIONING & TEST EXECUTION
   Conditioning Start (Date & Time): ___________________ Conditioning End: ________________________
   Conditioning Room Temp (°C): _____ ± ___              Relative Humidity (%): _____ ± ___
   Testing Date Range: From ____________________________ To _______________________________________
   Test Operator(s): ___________________________________ Instrument Model / ID: ___________________
   Load Cell Capacity & ID: ____________________________ Calibration Certificate Ref: ____________

6. POST-TEST SPECIMEN RETENTION & RETURN
   Tested Specimen Status: [ ] Retained in Laboratory Archive (90 Days)   [ ] Returned to Submitter
   Date of Return / Disposal: __________________________ Authorized Signature: ____________________
====================================================================================================
```

---

## 5. Specimen Shipping & Packaging Rules

Because elastane single jersey edges can permanently crease if bent during transit, the following packaging rules are mandatory:
1. **Flat Card Interleaving:** Tensile strip specimens must be placed flat between rigid, acid-free cardboard interleaves (maximum 10 specimens per sleeve). Do **not** fold, roll, or compress specimens with elastic bands.
2. **Moisture Barrier:** Place cardboard sleeves inside a heavy-duty ($100\,\mu\text{m}$) polyethylene bag sealed with heat or waterproof tape.
3. **Desiccant Protection:** Include two fresh $10\text{ g}$ silica gel sachets inside the outer bag (separated from direct contact with fabric).
4. **Documentation Enclosure:** Place a printed copy of the Specimen Submission Sheet (`CLOSE_FIT_FABRIC_SPECIMEN_SUBMISSION.md`) and the Chain-of-Custody Form inside a clear exterior pouch on the transport container.
