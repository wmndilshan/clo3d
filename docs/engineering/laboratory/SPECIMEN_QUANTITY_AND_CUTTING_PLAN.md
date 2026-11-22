# Specimen Quantity, Sizing & Directional Cutting Plan

**Project:** CLO3D Atelier — Garment Simulation Workstation  
**Subsystem:** Boxer Briefs Material Testing Campaign  
**Document ID:** `SPECIMEN_QUANTITY_AND_CUTTING_PLAN`  
**Date:** 2026-11-14  
**Author:** Materials Research Engineer, Laboratory Test-Method Reviewer & QA Specialist  
**Status:** **PROPOSED SPECIMEN QUANTITIES & CUTTING PLAN — REVISED & ARITHMETICALLY RECONCILED (PRE-PROCUREMENT PLANNING)**  

---

## 0. Technical Correction & Audit Summary (2026-11-14)

Following an independent technical consistency audit, the specimen quantity and cutting plan has been thoroughly corrected:
1. **Specimen Count Arithmetic Reconciled:** The previous version reported an inconsistent primary count of 78, 29 spares, and a total of 107. The table has been completely rebuilt row-by-row. Non-destructive measurement spots (thickness, stitch density) are explicitly separated from physical cut coupons. Replicate and spare sums now reconcile 100% across all rows.
2. **True Strain-Rate Test Design:** The strain-rate comparison is restructured as a true, comparable experiment: 30% cyclic loading across all three proposed rates (50 mm/min, 500 mm/min, 2000 mm/min) under identical specimen geometry ($50 \times 200\text{ mm}$, $100\text{ mm}$ gauge).
3. **Corrected Bias Terminology:** All instances of "45° bias shear" have been corrected to **45° bias tensile characterization — not a pure shear measurement**. Uniaxial 45° pull couples tension and shear; pure shear requires specialized fixtures.
4. **Material B Separation:** Material B is now explicitly bifurcated:
   - **Material B1 (Existing Self-Fabric Binding Baseline):** The jersey binding used in the current boxer briefs implementation, characterized as sewn loop assemblies cut from the body jersey.
   - **Material B2 (Optional Future Design Alternative):** 35 mm woven plush-back elastic webbing or heavy 1x1 rib, subject to a formal project decision gate before procurement.
5. **Dimensional Yardage Revalidation:** Procurement yardage is re-derived from full roll geometry, selvage clearances ($150\text{ mm}$ each edge), roll end exclusions ($750\text{ mm}$ total), inter-specimen spacing ($25\text{ mm}$), staggered grain alignment, and bias nesting. Total yardages are classified as **procurement planning estimates requiring laboratory confirmation**, not unverified exact minimums.

---

## 1. Scope & Standards Baseline

This document specifies the specimen counts, cut dimensions, directional cutting layouts, and estimated procurement yardages for the close-fit textile testing protocol specified in `CLOSE_FIT_MATERIAL_RESEARCH.md` (sections 2 and 3).

### Relevant Standards
- **Conditioning:** ISO 139 ($20 \pm 2^\circ\text{C}$, $65 \pm 4\%\text{ RH}$, $\ge 24\text{ h}$ relaxed flat).
- **Areal Density:** ISO 3801 / ASTM D3776 (Option C, small swatches).
- **Thickness:** ISO 5084 (foot area $20\text{ cm}^2$, pressure $0.5\text{ to }1.0\text{ kPa}$).
- **Stitch Density:** EN 14971 (courses and wales per cm in relaxed state).
- **Tensile & Elastic Recovery (Strip):** EN 14704-1 Method A (Strip test for elastic fabrics).
- **Elastic Narrow Fabrics:** EN 14704-3 (Narrow elastic fabrics) or ASTM D4964 (Loop test).
- **Skin Friction (Exploratory):** Custom adapted sled method against documented skin simulant (**non-accredited exploratory research**; ASTM D1894 is scoped to plastic films and is not an accredited textile skin-friction standard).

---

## 2. Material A (Cotton/Elastane Single Jersey): Specimen Requirements

### 2.1 Replicate Strategy & Reuse Constraints
- **Destructive Testing (Zero Reuse):** Monotonic tensile tests pull specimens to break or permanent yield; cyclic tests impose plastic deformation and unrecoverable set. **No tested tensile coupon may be reused for subsequent tensile, cyclic, or rate tests.**
- **Non-Destructive Sharing:** Thickness (ISO 5084) and stitch density (EN 14971) measurements are non-destructive and may be performed on areal density discs (PHY-01) prior to weighing, or on designated undamaged coupon margins.
- **Statistical Replication:** Primary properties require $N = 5$ valid replicates; exploratory rate pulls require $N \ge 3$ replicates per rate.
- **Spare Allowance:** A $+40\%$ spare buffer is applied across destructive coupon cuts to protect against clamp slippage, jaw breaks, and knit edge curling.

### 2.2 Reconciled Specimen Count Table (Row-by-Row Arithmetic)

The table below presents the fully reconciled specimen count. Two operational options are detailed for the strain-rate comparison:
- **Case 1 (Recommended Dedicated Series):** Independent dedicated specimens for all three rates (50, 500, 2000 mm/min), ensuring a strictly balanced, isolated statistical study.
- **Case 2 (Shared Baseline Rate):** The 500 mm/min rate data is shared directly from the 5 primary CYC-C30 and CYC-W30 specimens (if permitted by laboratory sequence and data-logging feasibility).

```
====================================================================================================================================
Test ID      Test Description                     Direction / Axis      Cut Dimensions       Gauge L0   Primary  Spares  Total Cut
====================================================================================================================================
PHY-01       Areal Density (ISO 3801 / D3776)     Non-directional       Ø 112.8 mm (100 cm²) N/A           5       2       7 discs
PHY-02       Thickness (ISO 5084 @ 0.5-1.0 kPa)   Non-directional       Measured on PHY-01   N/A          (10)     (0)    0 (10 spots)
PHY-03       Stitch Density (EN 14971)            Course & Wale         Measured on PHY-01   N/A           (5)     (0)    0 (5 spots)
TEN-C        Monotonic Tensile to 60% / Break     Course (Transverse)   50 x 200 mm          100 mm        5       2       7 strips
TEN-W        Monotonic Tensile to 60% / Break     Wale (Longitudinal)   50 x 200 mm          100 mm        5       2       7 strips
CYC-C20      5-Cycle Cyclic Tensile (20% Target)  Course (Transverse)   50 x 200 mm          100 mm        5       2       7 strips
CYC-W20      5-Cycle Cyclic Tensile (20% Target)  Wale (Longitudinal)   50 x 200 mm          100 mm        5       2       7 strips
CYC-C30      5-Cycle Cyclic Tensile (30% Target)  Course (Transverse)   50 x 200 mm          100 mm        5       2       7 strips
CYC-W30      5-Cycle Cyclic Tensile (30% Target)  Wale (Longitudinal)   50 x 200 mm          100 mm        5       2       7 strips
CYC-C40      5-Cycle Cyclic Tensile (40% Target)  Course (Transverse)   50 x 200 mm          100 mm        5       2       7 strips
CYC-W40      5-Cycle Cyclic Tensile (40% Target)  Wale (Longitudinal)   50 x 200 mm          100 mm        5       2       7 strips
------------------------------------------------------------------------------------------------------------------------------------
CASE 1: DEDICATED STRAIN-RATE COMPARISON (30% Cyclic at 50, 500, 2000 mm/min)
RATE-C       30% Cyclic Rate Sensitivity (Course) Course (Transverse)   50 x 200 mm          100 mm        9*      3*     12 strips
RATE-W       30% Cyclic Rate Sensitivity (Wale)   Wale (Longitudinal)   50 x 200 mm          100 mm        9*      3*     12 strips
------------------------------------------------------------------------------------------------------------------------------------
B45-TEN      45° Bias Tensile Characterization    45° to Wales          50 x 200 mm          100 mm        5       2       7 strips
             (Off-axis strip tensile; NOT shear)
FRC-OPT      Sled Friction vs Skin Simulant       Course & Wale sliding 100 x 150 mm         N/A           6**     2       8 swatches
             (Custom exploratory method)
====================================================================================================================================
TOTALS (CASE 1: Dedicated Rate Series):                                                                 74      28     102 coupons
                                                                                                        (+ 15 non-destructive spots)
====================================================================================================================================

* Case 1 RATE breakdown: 3 rates x 3 primary replicates = 9 primary; 1 spare per rate = 3 spares; total = 12 coupons per direction.
** FRC-OPT breakdown: 3 course-sliding + 3 wale-sliding = 6 primary replicates; 2 spares = 8 swatches total.

------------------------------------------------------------------------------------------------------------------------------------
CASE 2: SHARED BASELINE RATE (If Lab Confirms 500 mm/min is Provided by CYC-C30 and CYC-W30)
RATE-C-ALT   30% Cyclic Rate (50 & 2000 mm/min)   Course (Transverse)   50 x 200 mm          100 mm        6       2       8 strips
RATE-W-ALT   30% Cyclic Rate (50 & 2000 mm/min)   Wale (Longitudinal)   50 x 200 mm          100 mm        6       2       8 strips
------------------------------------------------------------------------------------------------------------------------------------
TOTALS (CASE 2: Shared 500 mm/min Baseline):                                                            68      26      94 coupons
                                                                                                        (+ 15 non-destructive spots)
====================================================================================================================================
```

### 2.3 Auditable Arithmetic Proof
- **Case 1 (Dedicated):**
  - Primary Count: $5 + 5 + 5 + 5 + 5 + 5 + 5 + 5 + 5 + 9 + 9 + 5 + 6 = \mathbf{74}$.
  - Spare Count: $2 + 2 + 2 + 2 + 2 + 2 + 2 + 2 + 2 + 3 + 3 + 2 + 2 = \mathbf{28}$.
  - Physical Coupons Cut: $74 + 28 = \mathbf{102\text{ coupons}}$.
  - Non-destructive measurement spots: $10\text{ (thickness)} + 5\text{ (stitch density)} = \mathbf{15\text{ spots}}$ (zero additional cut coupons).
- **Case 2 (Shared 500 mm/min Baseline):**
  - Primary Count: $5\times 9 + 6 + 6 + 5 + 6 = \mathbf{68}$.
  - Spare Count: $2\times 9 + 2 + 2 + 2 + 2 = \mathbf{26}$.
  - Physical Coupons Cut: $68 + 26 = \mathbf{94\text{ coupons}}$.

---

## 3. Material B Specimen Requirements: Baseline vs Alternative

In accordance with garment construction reconciliation:
- **Material B1:** Represents the **Existing Self-Fabric Waistband Baseline** as currently implemented in `BoxerBriefs` (folded or single-ply waistband sewn from Material A jersey).
- **Material B2:** Represents the **Optional Alternative Woven Elastic Webbing / Heavy Rib**, requiring a formal project decision gate prior to procurement.

### 3.1 Material B1: Existing Self-Fabric Binding Baseline (Cut from Material A Yardage)
To characterize the waistband construction as currently simulated without altering garment geometry:

| Test ID | Test Description | Specimen Type | Cut Dimensions ($W \times L$) | Gauge Length ($L_0$) | Primary | Spares | Total Cut |
|---|---|---|---|---|---|---|---|
| **B1-LOOP** | Relaxed Circumference & Sewn Loop Tension | Self-fabric jersey strip sewn into circular band | $80\text{ mm (width)} \times 760\text{ mm}$ (course cut) | Relaxed circumference $\approx 720\text{ mm}$ | 5 | 2 | **7 sewn loops** |

*(Note: B1-LOOP specimens are cut directly from the Material A single jersey roll; see Section 5 for yardage impact).*

### 3.2 Material B2: Optional Alternative Woven Elastic Webbing (35 mm Continuous Tape)
*(Subject to Project Decision Gate Approval prior to commercial inquiry)*

| Test ID | Test Description | Specimen Type | Cut Dimensions ($W \times L$) | Working Gauge ($L_0$) | Primary | Spares | Total Cut |
|---|---|---|---|---|---|---|---|
| **B2-TEN** | Monotonic Tensile to 100% / Limit | Continuous tape | As-supplied ($35\text{ mm}$) $\times 250\text{ mm}$ | $100\text{ mm}$ | 5 | 2 | **7 strips** |
| **B2-CYC** | 5-Cycle Cyclic ($40, 60, 80\%$ strain) | Continuous tape | As-supplied ($35\text{ mm}$) $\times 250\text{ mm}$ | $100\text{ mm}$ | 15 (5 per target) | 6 (2 per target) | **21 strips** |
| **B2-RAT** | Rate Sensitivity ($50, 500, 2000\text{ mm/min}$ @ 60% strain) | Continuous tape | As-supplied ($35\text{ mm}$) $\times 250\text{ mm}$ | $100\text{ mm}$ | 9 (3 per rate) | 3 (1 per rate) | **12 strips** |
| **B2-SEW** | Finished Sewn Band Loop Test | Pre-sewn circular band | Relaxed circumference $\approx 720\text{ mm}$ | Dual-pin loop rig | 5 | 2 | **7 sewn loops** |
| **TOTALS** | **Material B2 Elastic Webbing** | — | — | — | **34** | **13** | **47 specimens** |

*Auditable B2 Arithmetic Proof:* Primary: $5 + 15 + 9 + 5 = 34$; Spares: $2 + 6 + 3 + 2 = 13$; Total physical cuts = $34 + 13 = \mathbf{47\text{ specimens}}$.

---

## 4. Directional Orientation & Precision Cutting Rules

Single jersey knit containing elastane curls immediately upon cutting along both course and wale boundaries. Strict directional layout controls must be maintained:

```
+-----------------------------------------------------------------------------------------------+
|  <-- 150 mm Selvage Exclusion -->                             <-- 150 mm Selvage Exclusion -->|
|                                                                                               |
|  +-----------------------------------------------------------------------------------------+  |
|  |  [Course Strips: 200 mm length along Course direction (transverse / width-wise)]         |  |
|  |  +-------+ +-------+ +-------+ +-------+ +-------+                                      |  |
|  |  | C-01  | | C-02  | | C-03  | | C-04  | | C-05  |   ... (Rows across usable width)     |  |
|  |  +-------+ +-------+ +-------+ +-------+ +-------+                                      |  |
|  |                                                                                         |  |
|  |  [Wale Strips: 200 mm length along Wale direction (longitudinal / roll-length)]          |  |
|  |  +---+ +---+ +---+ +---+ +---+ +---+ +---+ +---+ +---+ +---+ +---+ +---+ +---+ +---+     |  |
|  |  | W | | W | | W | | W | | W | | W | | W | | W | | W | | W | | W | | W | | W | | W |     |  |
|  |  | 01| | 02| | 03| | 04| | 05| | 06| | 07| | 08| | 09| | 10| | 11| | 12| | 13| | 14|     |  |
|  |  +---+ +---+ +---+ +---+ +---+ +---+ +---+ +---+ +---+ +---+ +---+ +---+ +---+ +---+     |  |
|  |                                                                                         |  |
|  |  [45° Bias Strips (Off-Axis Pull)]   [Density Discs: 100 cm²]     [Friction Swatches]   |  |
|  |    / /   / /   / /   / /   / /         (O)   (O)   (O)   (O)       [   ]   [   ]         |  |
|  |                                                                                         |  |
|  |  [B1 Self-Fabric Waistband Strips: 80 x 760 mm across Course Direction]                 |  |
|  |  +-------------------------------------------------------------+                        |  |
|  |  | B1-LOOP-01 (760 mm across course)                           |                        |  |
|  |  +-------------------------------------------------------------+                        |  |
|  +-----------------------------------------------------------------------------------------+  |
|                                                                                               |
|  <------------------------- Usable Width: 1200 mm (Roll: 1500 mm) -------------------------->  |
+-----------------------------------------------------------------------------------------------+
```

### 4.1 Cutting Rules
1. **Selvage Exclusion Zone:** No coupon may be cut within $150\text{ mm}$ of either fabric selvage. Selvage loops suffer differential tension, pin-chain distortion, and chemical gumming during stenter finishing.
2. **Roll-End Buffer:** Exclude the first $500\text{ mm}$ and final $250\text{ mm}$ of the delivered roll to avoid distorted, soiled, or non-uniform handling ends.
3. **Staggered Placement:** Stagger tensile strips so that no two specimens in a replicate series share the same longitudinal wale column or transverse course row.
4. **Grain Strictness:**
   - **Course (`DIR = C`):** Long axis ($200\text{ mm}$) cut **strictly parallel to course rows** ($\pm 0.5^\circ$). Tensile axis pulls across courses.
   - **Wale (`DIR = W`):** Long axis ($200\text{ mm}$) cut **strictly parallel to wale columns** ($\pm 0.5^\circ$). Tensile axis pulls along wales.
   - **45° Bias (`DIR = B45`):** Long axis cut at exactly $45.0^\circ \pm 0.5^\circ$ to wale columns. **Labelled strictly as 45° off-axis tensile characterization; never reported as pure shear.**
5. **Clearance Spacing:** Minimum $25\text{ mm}$ clearance between cut edges to prevent distortion during rotary shearing or die-clicking.
6. **Marking Rule:** Markings must be confined strictly to the outer $25\text{ mm}$ clamping tabs (outside the active $100\text{ mm}$ gauge length).

---

## 5. Dimensional Cutting Layout & Yardage Revalidation

The required procurement yardages must not be assumed without a dimensional geometric nesting calculation.

### 5.1 Material A Dimensional Nesting Model
- **Fabric Geometry:**
  - Nominal roll width: $1500\text{ mm}$.
  - Usable width after $2 \times 150\text{ mm}$ selvage exclusions: $W_{\text{usable}} = 1200\text{ mm}$.
  - Roll end exclusions: $500\text{ mm}$ (lead-in) $+ 250\text{ mm}$ (trail-out) $= 750\text{ mm}$.
- **Coupon Allocations (Case 1: Dedicated Rates + B1 Baseline Loops):**
  1. **Course Strips ($50 \times 200\text{ mm}$, $N = 40$):**
     - Orientation: Long axis ($200\text{ mm}$) across width; short axis ($50\text{ mm}$) along length.
     - Cell size with $25\text{ mm}$ clearance: $225\text{ mm (width)} \times 75\text{ mm (length)}$.
     - Coupons per row: $\lfloor 1200 / 225 \rfloor = 5\text{ strips/row}$.
     - Rows required: $\lceil 40 / 5 \rceil = 8\text{ rows}$.
     - Length required: $8 \times 75\text{ mm} = \mathbf{600\text{ mm}}$.
  2. **Wale Strips ($50 \times 200\text{ mm}$, $N = 40$):**
     - Orientation: Short axis ($50\text{ mm}$) across width; long axis ($200\text{ mm}$) along length.
     - Cell size with $25\text{ mm}$ clearance: $75\text{ mm (width)} \times 225\text{ mm (length)}$.
     - Coupons per row: $\lfloor 1200 / 75 \rfloor = 16\text{ strips/row}$.
     - Rows required: $\lceil 40 / 16 \rceil = 3\text{ rows}$ (staggered across width).
     - Length required: $3 \times 225\text{ mm} = \mathbf{675\text{ mm}}$.
  3. **45° Bias Strips ($50 \times 200\text{ mm}$, $N = 7$):**
     - Rotated bounding box: $W_{\text{box}} = L_{\text{box}} = (200 + 50)/\sqrt{2} \approx 177\text{ mm}$.
     - Cell size with clearance: $205 \times 205\text{ mm}$.
     - Nested diagonally across width: 2 staggered rows $\implies \mathbf{350\text{ mm}}$.
  4. **Physical Discs ($100\text{ cm}^2$, $\varnothing 112.8\text{ mm}$, $N = 7$) & Friction Swatches ($100 \times 150\text{ mm}$, $N = 8$):**
     - Discs: 7 across width in a single row ($140\text{ mm}$ pitch) $\implies 140\text{ mm}$.
     - Friction swatches: 8 swatches ($125 \times 175\text{ mm}$ cells) $\implies 200\text{ mm}$.
     - Subtotal length: $\mathbf{340\text{ mm}}$.
  5. **Material B1 Self-Fabric Loops ($80 \times 760\text{ mm}$ across course, $N = 7$):**
     - Orientation: Long axis ($760\text{ mm}$) across course direction.
     - Across $1200\text{ mm}$ usable width: 1 loop strip per row ($760\text{ mm} + 25\text{ mm} = 785\text{ mm}$).
     - Rows required: 7 rows $\times (80 + 25\text{ mm}) = \mathbf{735\text{ mm}}$.
- **Layout Length Summation:**
  $$\text{Net Pattern Length} = 600 + 675 + 350 + 340 + 735 = 2700\text{ mm} = 2.70\text{ m}$$
  $$\text{Add Roll-End Exclusions} = 2.70\text{ m} + 0.75\text{ m} = 3.45\text{ m}$$
  $$\text{Add Fabric Relaxation / Shrinkage Buffer (5–8\%)} \approx +0.25\text{ m}$$
  $$\text{Total Required Length} \approx \mathbf{3.70\text{ linear meters}}$$

### 5.2 Material A Procurement Classification
- **Classification:** **Procurement Planning Estimate.**
- **Recommended Procurement Quantity:** **$3.5\text{ to }4.0\text{ linear meters}$** (at roll width $\ge 150\text{ cm}$).
- *Caution:* If the laboratory prefers to cut specimens in-house using laboratory clicker dies, this yardage must be confirmed with the laboratory before issuing purchase orders. Do not cite $3.5\text{ m}$ as an exact minimum.

### 5.3 Material B2 Dimensional Calculation (Alternative Elastic Webbing)
*(Contingent on Decision Gate)*
- Specimen strips: 40 strips $\times 250\text{ mm} = 10.0\text{ linear meters}$.
- Sewn loops: 7 loops $\times 760\text{ mm} = 5.32\text{ linear meters}$.
- Roll lead-in, clamp waste, and machine threading: $2.5\text{ to }3.0\text{ linear meters}$.
- **Classification:** **Procurement Planning Estimate.**
- **Recommended Procurement Quantity:** **$18.0\text{ to }20.0\text{ linear meters}$** continuous roll goods.

---

## 6. Pre-Cutting Verification & Laboratory Interface

Before physical cutting commences:
1. **Grip Geometry Confirmation:** Verify whether the laboratory's UTM clamps use flat pneumatic grips ($50\text{ mm}$ tab length, $200\text{ mm}$ total specimen) or roller/capstan grips requiring extended lengths ($250–300\text{ mm}$).
2. **In-House Lab Die Cutting:** Request whether the laboratory prefers receiving continuous conditioned yardage to execute in-house die cutting with calibrated cutting dies.
3. **Flat Relaxation:** Fabric must relax flat, unrolled, without tension for $\ge 24\text{ hours}$ in standard atmosphere ($20\pm 2^\circ\text{C}$, $65\pm 4\%\text{ RH}$) prior to marking or cutting.
