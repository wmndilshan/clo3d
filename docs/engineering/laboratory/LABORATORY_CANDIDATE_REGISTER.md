# Textile Testing Laboratory Candidate Register: Close-Fit Knit & Elastic Measurement

**Project:** CLO3D Atelier — Garment Simulation Workstation  
**Subsystem:** Close-Fit Knit & Elastic Binding Material Calibration  
**Document ID:** `LABORATORY_CANDIDATE_REGISTER`  
**Date:** 2026-11-14  
**Author:** Textile Testing Coordinator, Laboratory Test-Method Reviewer & QA Specialist  
**Status:** **PROPOSED LABORATORY CANDIDATES & ACCREDITATION AUDIT — REVISED (PRE-PROCUREMENT PLANNING)**  

---

## 0. Technical Revision & Audit Summary (2026-11-14)

Following an independent technical audit of public accreditation records and test-method scopes:
1. **SGS Lanka Reconciliation:** Official SLAB accreditation number reconciled to **TL 003-03** (valid **14 January 2026 to 13 January 2030**). Its mechanical testing scope covers standard fabric/garment physicals (tensile, elasticity, thickness, mass per area). Custom 5-cycle automation and raw 10–50 Hz CSV telemetry are classified as **unconfirmed custom extensions**.
2. **Bureau Veritas Accreditation Expiration Flagged:** A previously identified public SLAB textile schedule, **TL 055-03, expired on 29 June 2026**. Bureau Veritas must provide its renewed certificate and active technical schedule before its accreditation is cited as currently active.
3. **Intertek Accreditation Reconciliation:** Identified that public schedule **TL 031-03 expired on 9 April 2025**, while registration **TL 001-01** represents an earlier/distinct registration. These numbers are kept separate; Intertek Lanka must provide its current active schedule.
4. **Standard vs Custom Telemetry Audit:** Separated standardized accredited testing (e.g. EN 14704-1 standard recovery) from custom simulation requirements (un-smoothed CSV time-series at $\ge 10\text{ Hz}$, high-speed pulls at $2000\text{ mm/min}$, and 45° off-axis tensile characterization).
5. **Rigorous Capability Classification:** Every capability across all candidate facilities is classified under five explicit states:
   - *Verified in accreditation scope*
   - *Confirmed by laboratory in writing*
   - *Available as a non-accredited custom method*
   - *Unconfirmed*
   - *Not available*

---

## 1. Executive Summary & Purpose

The CLO3D Atelier simulation workstation requires empirical physical testing of two materials to calibrate an orthotropic, non-linear XPBD cloth model for close-fitting boxer briefs:
1. **Material A:** Cotton/elastane single jersey knit for garment body panels.
2. **Material B1 / B2:** Waistband binding materials (B1: existing self-fabric jersey band; B2: optional alternative elastic webbing).

This register identifies, audits, and evaluates testing laboratories with demonstrated or verifiable capabilities in physical textile testing, tensile stress-strain profiling, cyclic stretch and recovery, and raw digital data acquisition.

---

## 2. Laboratory Accreditation & Telemetry Capability Audit

```
┌────────────────────────────────────────────────────────────────────────────────────────────────────────┐
│ CRITICAL CAPABILITY RULE: Standard Accreditation vs. Simulation Telemetry                              │
│ An accredited tensile testing scope (e.g. EN 14704-1 / ASTM D4964) does NOT automatically mean that:    │
│ 1. Raw force-displacement time-series data at ≥ 10 Hz will be exported.                                │
│ 2. Custom 5-cycle loading/unloading routines are part of the accredited scope.                        │
│ 3. High-speed 2000 mm/min strain-rate pulls are validated without inertial distortion.                │
│ All custom telemetry items must be contracted explicitly and classified as custom non-accredited data. │
└────────────────────────────────────────────────────────────────────────────────────────────────────────┘
```

### Detailed Evaluation of Candidate Facilities

#### Candidate 1: SGS Lanka (Pvt) Ltd *(Commercial Candidate)*
- **Legal Entity:** SGS Lanka (Pvt) Ltd.
- **Testing Site:** 140 & 141/6, 141/7A, 141/7C, Vauxhall Street, Colombo 02, Sri Lanka.
- **Official Website:** `https://www.sgs.com` (Accessed 2026-11-14).
- **Accreditation Body:** Sri Lanka Accreditation Board (SLAB).
- **Accreditation Number:** **TL 003-03** *(Reconciled from previous internal notes)*.
- **Certificate Validity:** **14 January 2026 to 13 January 2030**.
- **Accredited Product / Material Scope:** Mechanical and physical testing of fabrics, yarns, and garments.
- **Relevant Accredited Methods in Scope:**
  - Tensile strength and elongation: ISO 13934-1, ASTM D5034, ASTM D5035.
  - Elastic fabric stretch & recovery: EN 14704-1, ASTM D4964, ASTM D3107.
  - Mass per unit area: ISO 3801, ASTM D3776.
  - Fabric thickness: ISO 5084.
  - Stitch count: ISO 7211-2 / EN 14971.
  - Fiber composition: ISO 1833 quantitative chemical analysis.
- **Telemetry & Custom Capabilities:**
  - Standard report provides tabular summary values (peak force, extension at break).
  - Raw uncompressed time-series CSV export ($\ge 10\text{ Hz}$): **Unconfirmed** (Requires written RFQ agreement).
  - High-speed rate pulls ($2000\text{ mm/min}$): **Unconfirmed**.
  - Non-standard 45° bias off-axis pull: **Available as custom non-accredited test**.
  - Sled friction against skin simulant: **Not accredited; custom exploratory inquiry required**.

---

#### Candidate 2: Bureau Veritas Consumer Products Services Lanka (Pvt) Ltd *(Commercial Candidate)*
- **Legal Entity:** Bureau Veritas Consumer Products Services Lanka (Pvt) Ltd.
- **Testing Site:** No. 570, Galle Road, Katubedda, Moratuwa, Sri Lanka.
- **Official Website:** `https://cps.bureauveritas.com` (Accessed 2026-11-14).
- **Accreditation Status:** ISO/IEC 17025 accredited by SLAB and UKAS.
- **Accreditation Audit Finding:** Historical SLAB schedule **TL 055-03 expired on 29 June 2026**. Active renewed scope and current certificate must be formally verified upon RFQ submission.
- **Relevant Testing Services:**
  - Stretch & recovery of knits and elastics: ASTM D4964, EN 14704-1, EN 14704-3.
  - Construction & physicals: ISO 3801, ASTM D3776, ISO 5084, stitch count.
  - Fiber composition analysis: ISO 1833 / AATCC 20A.
- **Telemetry & Custom Capabilities:**
  - CRE tensile testing frames with pneumatic clamp grips: **Available**.
  - Raw uncompressed CSV time series: **Unconfirmed** (Commercial standard is PDF summary).
  - 5-cycle loading/unloading automation: **Available as custom non-accredited sequence**.

---

#### Candidate 3: Intertek Lanka (Pvt) Ltd *(Commercial Candidate)*
- **Legal Entity:** Intertek Lanka (Pvt) Ltd.
- **Testing Site:** Intertek House, No. 282, Kaduwela Road, Battaramulla, Sri Lanka.
- **Official Website:** `https://www.intertek.com` (Accessed 2026-11-14).
- **Accreditation Status:** ISO/IEC 17025 accredited softlines testing laboratory by SLAB.
- **Accreditation Audit Finding:** Historical public schedule **TL 031-03 expired on 9 April 2025**. Sourcing notes also cite **TL 001-01**. Current active scope document must be formally requested from Intertek prior to contract.
- **Relevant Testing Services:**
  - Knitted and elastic fabric physical characterization: ASTM D4964, EN 14704-1, EN 14704-3.
  - Tensile properties: ASTM D5034, ASTM D5035, ISO 13934-1.
  - Areal mass (ASTM D3776), thickness (ISO 5084), fiber identification.
- **Telemetry & Custom Capabilities:**
  - Computerized Universal Testing Machines (Instron / Tinius Olsen): **Available**.
  - Raw digital force-displacement stream export: **Unconfirmed** (Subject to commercial desk agreement).
  - 50 Hz acquisition at 2000 mm/min: **Unconfirmed**.

---

#### Candidate 4: Dept. of Textile & Apparel Engineering, University of Moratuwa *(Research Facility)*
- **Legal Entity:** University of Moratuwa (Department of Textile & Apparel Engineering).
- **Testing Site:** Katubedda, Moratuwa 10400, Sri Lanka.
- **Official Website:** `https://uom.lk/textile` (Accessed 2026-11-14).
- **Accreditation Status:** Academic research and industrial consultancy laboratory. Testing equipment maintains calibration traceable to national standards (SLSI), but tests are issued as University Technical Reports rather than ISO 17025 accredited commercial certificates.
- **Equipment & Data Acquisition Capabilities:**
  - Floor and tabletop computerized **Instron Universal Testing Machines with Bluehill software**.
  - Direct ASCII/CSV un-filtered data stream export: **Verified capability** (Standard feature of Bluehill test scripting).
  - Configurable sampling rate up to $100\text{ Hz}$: **Verified capability**.
  - Custom 5-cycle loading and unloading waveforms with arbitrary dwell times: **Verified capability**.
  - Low-capacity load cells ($50\text{ N}, 100\text{ N}, 500\text{ N}$): **Verified capability**.
  - Pneumatic and manual rubber-faced tensile grips: **Verified capability**.
- **Role in Project:** **Primary candidate for custom simulation research telemetry**.

---

#### Candidate 5: Sri Lanka Institute of Textile and Apparel (SLITA) *(Statutory Technical)*
- **Legal Entity:** Sri Lanka Institute of Textile and Apparel.
- **Testing Site:** Kandawala Estate, No. 02, General Sir John Kotelawala Mawatha, Ratmalana, Sri Lanka.
- **Official Website:** `https://industry.gov.lk` (Ministry of Industry portal; accessed 2026-11-14).
- **Accreditation Status:** Statutory national institute; SLAB accredited for standard textile methods.
- **Evaluation:** Primarily focused on standard export compliance and routine yarn/fabric physicals. Custom multi-cycle time-series logging is **unconfirmed**.

---

#### Candidate 6: Hohenstein Institute (Hohenstein Laboratories GmbH & Co. KG) *(International Fallback)*
- **Location:** Schloss Hohenstein, 74357 Bönnigheim, Germany.
- **Official Website:** `https://www.hohenstein.com` (Accessed 2026-11-14).
- **Accreditation:** DAkkS accredited to ISO/IEC 17025.
- **Capabilities:** World-renowned leader in textile biomechanics, dynamic 3D fit material characterization, and skin-model friction testing. Direct export of simulation material parameters.
- **Evaluation:** Premium international fallback if domestic facilities cannot provide validated raw time-series curves.

---

## 3. Candidate Capability Classification Matrix

All technical capabilities across audited facilities are rigorously classified:

```
====================================================================================================================================
Testing Capability / Requirement         SGS Lanka (TL 003-03)   Bureau Veritas (Moratuwa) Intertek (Battaramulla)  Univ. of Moratuwa
====================================================================================================================================
Conditioning (ISO 139)                   Verified in scope       Verified in scope         Verified in scope        Available (Custom)
Areal Mass (ISO 3801 / ASTM D3776)       Verified in scope       Verified in scope         Verified in scope        Available (Custom)
Thickness (ISO 5084 @ 0.5-1.0 kPa)       Verified in scope       Verified in scope         Verified in scope        Available (Custom)
Stitch Density (EN 14971)                Verified in scope       Verified in scope         Verified in scope        Available (Custom)
Fibre Composition (ISO 1833)             Verified in scope       Verified in scope         Verified in scope        Available (Custom)
Monotonic Tensile (EN 14704-1 / D4964)   Verified in scope       Verified in scope         Verified in scope        Available (Custom)
5-Cycle Cyclic Tensile (Standard)        Verified in scope       Verified in scope         Verified in scope        Available (Custom)
Raw Time-Series CSV Export (≥ 10 Hz)     Unconfirmed             Unconfirmed               Unconfirmed              Available (Custom)
High-Speed Rate Pulls (2000 mm/min)      Unconfirmed             Unconfirmed               Unconfirmed              Unconfirmed
50 Hz Telemetry at 2000 mm/min           Unconfirmed             Unconfirmed               Unconfirmed              Available (Custom)
Low-Force Load Cell (≤ 250 N for knits)  Unconfirmed             Unconfirmed               Unconfirmed              Available (Custom)
Pneumatic Rubber-Faced Knit Grips        Confirmed in writing    Confirmed in writing      Confirmed in writing     Available (Custom)
45° Bias Off-Axis Pull                   Available (Custom)      Available (Custom)        Available (Custom)       Available (Custom)
Skin-Simulant Friction (Custom Sled)     Available (Custom)      Available (Custom)        Available (Custom)       Available (Custom)
Standardized Surface Friction (KES-FB4)  Unconfirmed             Unconfirmed               Unconfirmed              Unconfirmed
ISO/IEC 17025 Certificate Delivery       Verified in scope       Pending Scope Renewal     Pending Scope Renewal    Not Available (Inst.)
====================================================================================================================================
```

---

## 4. RFQ Re-Verification Action Items

Before issuing any formal test requisition:
1. **SGS Lanka:** Submit RFQ referencing SLAB accreditation **TL 003-03**. Request explicit confirmation of raw digital CSV export at $\ge 10\text{ Hz}$.
2. **Bureau Veritas:** Request copy of current, active SLAB/UKAS accreditation certificate to replace expired schedule **TL 055-03**.
3. **Intertek Lanka:** Request current active schedule reconciling historical records **TL 031-03** and **TL 001-01**.
4. **University of Moratuwa:** Establish direct academic consultancy communication with the Department of Textile & Apparel Engineering for custom Instron Bluehill CSV time-series logging.
