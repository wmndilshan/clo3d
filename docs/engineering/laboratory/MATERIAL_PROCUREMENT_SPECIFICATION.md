# Textile Material Procurement Specification: Close-Fit Knit & Elastic Binding

**Project:** CLO3D Atelier — Garment Simulation Workstation  
**Subsystem:** Boxer Briefs Close-Fit Material Calibration  
**Document ID:** `MATERIAL_PROCUREMENT_SPECIFICATION`  
**Date:** 2026-11-14  
**Author:** Materials Research Engineer, Textile Testing Coordinator & QA Specialist  
**Status:** **REVISED PROCUREMENT SPECIFICATION — READY FOR INTERNAL HUMAN REVIEW (PRE-PROCUREMENT PLANNING)**  

---

## 0. Technical Revision & Audit Summary (2026-11-14)

Following an independent technical consistency audit, this procurement specification has been revised:
1. **Material A Specification Reconciled:** The target areal mass is formally established as:
   - **Desired Engineering Target:** $165\text{ g/m}^2$ (finished, relaxed).
   - **Acceptable Supplier Screening Range:** $155\text{ to }175\text{ g/m}^2$.
   - **Actual Measured Mass:** *Physical measurement pending* (to be measured per ISO 3801 / ASTM D3776; lab measurement uncertainty reported separately).
   - **Fiber Composition Status:** 95% combed cotton / 5% elastane is a **proposed procurement target only**, not an established supplier property, until verified by mill lot certification or ISO 1833-1 chemical dissolution.
2. **Material B Bifurcated into Baseline and Alternative:**
   - **Material B1 (Existing Self-Fabric Binding Baseline):** The actual self-fabric waistband construction used in the current `BoxerBriefs` simulation implementation. Must be characterized as the baseline.
   - **Material B2 (Optional Alternative Woven Elastic Webbing or Rib):** An optional future design alternative. The proposed 35 mm width and 80–120% working extension under 15 N is classified as an **initial supplier-screening proposal**, NOT a validated garment requirement. A formal **project decision gate** must be cleared before any procurement of Material B2.
3. **Friction Method Correction:** Removed claims that ASTM D1894 is a standard textile friction method (ASTM D1894 is officially scoped to plastic film and sheeting). Any adapted sled test against a skin simulant is formally classified as a **custom exploratory method (non-accredited research)**, and laboratories are invited to propose standardized textile friction methods (such as Kawabata KES-FB4 surface testing).

---

## 1. Scope & Objective

This specification defines the physical, structural, and documentation requirements for procuring textile materials to calibrate the close-fitting Boxer Briefs garment model:
- **Material A (Body Fabric):** Cotton/elastane single jersey circular knit for garment body panels and gusset.
- **Material B1 (Existing Waistband Baseline):** Self-fabric binding as designed in the current garment block.
- **Material B2 (Optional Waistband Alternative):** Separate narrow elastic webbing or heavy 1x1 elastane rib, subject to formal engineering review.

### Strict Procurement & Calibration Principles
1. **No Assumed Compositions:** Fiber composition by mass must **never** be assumed. It must be certified by mill lot test certificates or determined through quantitative chemical analysis (ISO 1833-1 / AATCC 20A).
2. **Separation of Target vs Property:** Sourcing targets represent engineering desires for screening; they must not be reported as existing properties of candidate mills until certified sample lot test evidence is in hand.
3. **Preservation of Garment Architecture:** The simulation solver currently models boxer briefs with a self-fabric waistband held kinematically (`bindBandAtStart`). The introduction of an alternative elastic webbing (Material B2) does **not** alter pattern geometry, solver code, or kinematic attachment models without a separate, justified simulation milestone.
4. **Laplace Hoop Tension Principles:** Pre-tension cannot be arbitrarily invented. True garment retention pressure ($P = T / R$) depends on the measured relaxed circumference, the extension curve, and the wearer's body circumference at the band line.

---

## 2. Material A Specification: Cotton/Elastane Single Jersey (Body Panels)

### 2.1 Intended End-Use
Close-fitting men's boxer briefs body panels (front, back, and crotch gusset). The fabric must provide high multi-axial stretch, rapid elastic recovery, low unrecoverable set during dynamic hip flexion and pelvic rotation, and skin-friendly breathability.

### 2.2 Reconciled Physical & Structural Target Parameters

| Parameter | Desired Engineering Target | Acceptable Supplier Screening Range | Standard Test Reference | Status / Traceability |
|---|---|---|---|---|
| **Fabric Construction** | Single Jersey, circular weft knit | Circular plain knit | ISO 8388 | Plain knit structure with clear course/wale loops |
| **Fiber Composition** | 95% Cotton / 5% Elastane by mass | 92–95% Cotton / 5–8% Elastane | ISO 1833-1 / AATCC 20A | **Proposed target only; pending mill certificate or test** |
| **Yarn Quality** | Combed ring-spun cotton (Ne 40/1) plated with bare elastane (30D) | Combed ring-spun cotton (Ne 36/1–44/1) | — | Combed cotton required to prevent pilling and friction skew |
| **Knitting Machine Gauge** | 28G or 32G | 28G to 32G | — | Fine gauge required to avoid sheer thinning at 30% strain |
| **Finished Areal Mass** | **$165\text{ g/m}^2$** (relaxed) | **$155\text{ to }175\text{ g/m}^2$** | ISO 3801 / ASTM D3776 | Target screening range; actual mass pending lab test |
| **Finished Thickness** | **$0.45\text{ mm}$** (at 0.5–1.0 kPa) | **$0.40\text{ to }0.50\text{ mm}$** | ISO 5084 | Measured under standard deadweight foot |
| **Stitch Density** | Courses: $26–30\text{ cm}^{-1}$; Wales: $19–22\text{ cm}^{-1}$ | Relaxed state | EN 14971 | Structural density in relaxed state |
| **Usable Roll Width** | $\ge 150\text{ cm}$ (open width) | $\ge 145\text{ cm}$ (excluding needle pins) | ISO 3932 | Cuttable width between selvage exclusions |
| **Finishing / Dye State** | Scoured, bleached/dyed, heat-set | Light grey or optical white | — | **No topical silicone softeners or stiffening resins** |

### 2.3 Critical Functional & Mechanical Requirements
- **Reversible Elongation:** Target working extension $\ge 50\%$ in course direction and $\ge 35\%$ in wale direction without stitch distortion or loop slippage.
- **Surface Treatment Prohibition:** Topical silicone softeners, fluorocarbon finishes, and resin baths are strictly prohibited. These treatments temporarily mask natural inter-yarn friction and degrade adhesively over time.
- **Heat-Setting & Spirality:** Fabric must be heat-set on a stenter frame to stabilize stitch loops. Loop spirality / course skew must be $\le 3.0\%$ to avoid twisted coupon axes.
- **Grain Contrast:** Solid white, off-white, or light grey finish required to ensure high optical contrast when marking technical face and grain lines.

### 2.4 Required Supplier Evidence Items
Suppliers responding to procurement inquiries must submit:
1. Legal manufacturer identity, plant location, and mill lot/batch ID.
2. Mill Test Certificate (MTC) stating certified fiber composition by mass.
3. Factory technical datasheet (yarn counts, machine gauge, finished areal mass, dimensional stability).
4. Written confirmation that no topical silicone softeners were applied during finishing.
5. Minimum order quantity (MOQ) for developmental sample cuts ($3.5–5.0\text{ m}$) vs commercial production.

---

## 3. Material B Specification: Waistband & Leg Binding

### 3.1 Material B1: Existing Self-Fabric Binding Baseline
- **Design Context:** In the current CLO3D Atelier `BoxerBriefs` pattern block, the waistband and leg hems are constructed from the self-fabric single jersey knit (Material A).
- **Physical Construction:** Folded double-ply or single-ply transverse strip cut along the course direction, sewn around the upper waist perimeter.
- **Testing Requirement:** Characterize the hoop tension, load-elongation, and cyclic recovery of the self-fabric binding in its sewn loop configuration (Test ID `B1-LOOP`).
- **Retained Implementation:** The current garment retains its waistband via kinematic body tracking (`bindBandAtStart`). Physical characterization of Material B1 provides empirical baseline data on whether self-fabric alone generates sufficient retention force ($T/R$) without kinematic pinning.

### 3.2 Material B2: Optional Alternative Woven Elastic Webbing / Heavy Rib
*(Design Proposal — Subject to Project Decision Gate Approval)*

```
┌────────────────────────────────────────────────────────────────────────────────────────┐
│ DECISION GATE: Material B2 Procurement Approval                                        │
│ Before any order is placed for alternative elastic webbing:                            │
│ 1. Evaluate baseline Material B1 loop tension data against torso perimeter.            │
│ 2. Confirm whether garment design requires an exposed plush-backed elastic band.       │
│ 3. If approved, issue RFQ for Material B2; if rejected, proceed with B1 self-fabric.   │
└────────────────────────────────────────────────────────────────────────────────────────┘
```

#### Initial Supplier-Screening Proposal (Not Validated Garment Requirements):
- **Category 1 (Primary Proposal):** Woven narrow elastic webbing with brushed plush/velour inner facing for direct skin contact.
  - *Nominal Width:* $35.0\text{ mm}$ ($\pm 1.0\text{ mm}$).
  - *Target Working Elongation:* $80\text{ to }120\%$ elongation under $15\text{ N}$ applied tensile load (screening proposal).
  - *Fiber Blend:* Polyamide (Nylon) or Polyester warp/weft with $15–25\%$ covered elastane or natural rubber warp inlay.
  - *Edges:* Soft tubular or woven selvedges; non-chafing.
- **Category 2 (Alternate Proposal):** Heavy 1x1 elastane rib knit circular fabric ($220–260\text{ g/m}^2$, $90\%$ cotton / $10\%$ elastane).

---

## 4. Candidate Sourcing Channels & Mill Evaluation

Candidate mills identified in Sri Lanka are recognized industrial leaders in intimate apparel. Sourcing status is classified strictly as **candidate sourcing channel — specific product qualification pending**:

1. **Teejay Lanka PLC (Avissawella / Biyagama):**
   - *Capability:* Large-scale circular knitter of premium cotton/modal/elastane single jersey fabrics.
   - *Status:* Candidate source. Specific single jersey article matching the 165 g/m² target must be identified and sample availability confirmed.
2. **Hayleys Fabric PLC (Horana):**
   - *Capability:* Circular knitting, dyeing, and finishing of stretch knit textiles with accredited in-house testing labs.
   - *Status:* Candidate source. Technical datasheet and certified composition required upon inquiry.
3. **Stretchline Holdings (Pvt) Ltd (Biyagama EPZ):**
   - *Capability:* World leader in narrow elastic waistband webbing and covered elastomeric yarns.
   - *Status:* Candidate source for Material B2 elastic webbing (if activated by decision gate).
4. **Developmental Stockists & Apparel Sample Rooms (Colombo):**
   - *Capability:* Direct access to verified mill-surplus commercial yardage carrying original mill lot tags.

---

## 5. Sample Inspection & Receiving Acceptance Criteria

Upon physical receipt of fabric yardage at the project facility, the following receiving protocol is mandatory:
1. **Packaging Audit:** Roll must be received in sealed, moisture-proof polyethylene packaging, free from water stains, punctures, or transit abrasion.
2. **Documentation Audit:** Attached roll tag must confirm mill identity, article code, manufacturing lot, fiber composition, roll width, and gross/net weight.
3. **Physical Inspection (2 Full Meters):**
   - Unroll 2 meters flat on inspection table under standard D65 illumination.
   - Inspect for knitting defects: dropped stitches, needle lines, barre streaks, oil spots, or uneven dyeing.
   - Check loop spirality / skew: must be $\le 3.0\%$.
4. **Relaxation Swatch Test:** Cut a $100 \times 100\text{ mm}$ specimen. Observe whether edge curling is manageable for precision die cutting.
5. **Quarantine / Rejection Gate:** Any fabric lacking verifiable manufacturer lot documentation, exhibiting topical silicone scents/residues, or failing visual inspection is quarantined and rejected before laboratory submission.
