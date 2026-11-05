# Real Fabric Measurement Protocol for XPBD Cloth Physics

> **CRITICAL STATUS NOTICE: NOT_VALIDATED**
> No real physical fabric measurements currently exist within this repository. The XPBD simulation material parameters (stretch compliance, bending compliance) are **uncalibrated** against physical reality. Numerical stability, internal consistency, and monotonicity do **not** imply physical accuracy. Any claim of physical fidelity without experimental reference data is scientifically invalid.

---

## 1. Overview & Scope

This protocol defines the experimental test procedures required to obtain physical reference measurements of real textiles. The resulting experimental data provides the ground truth necessary to calibrate the position-based dynamics parameters (`distComp`, `bendComp`) in `clo3d::XPBDClothSolver`.

Until physical specimens are tested under this protocol and fitted via the calibration methodology, all fabric behavior in CLO3D must be labeled `NOT_VALIDATED`.

---

## 2. Environmental Conditioning Standards

Textile properties, particularly of hygroscopic natural fibers (cotton, wool, silk), are highly sensitive to ambient temperature and moisture regain.

* **Standard Atmosphere:** ISO 139 / ASTM D1776:
  * Temperature: $20.0 \pm 2.0^\circ\text{C}$ ($68.0 \pm 4.0^\circ\text{F}$)
  * Relative Humidity: $65.0 \pm 4.0\%$ RH
* **Pre-conditioning:** Pre-dry specimens at $<10\%$ RH and $\le 50^\circ\text{C}$ for at least 2 hours if arriving from unknown humidity.
* **Conditioning Duration:** Minimum 24 hours in the standard atmosphere on a flat, perforated rack until weight equilibrium is reached (change $<0.1\%$ over 2 hours).

---

## 3. Standard Test Methods & Specimen Specifications

### 3.1 Areal Density & Thickness (Mass per Unit Area)
* **Governing Standards:** ASTM D3776 / ISO 3801 (Option C), ISO 5084 (Thickness)
* **Apparatus:**
  * Analytical balance with $\le 0.1\,\text{mg}$ precision.
  * Precision sample die cutter ($100\,\text{mm} \times 100\,\text{mm}$ square or $100\,\text{cm}^2$ circular).
  * Digital fabric thickness gauge ($1.0\,\text{kPa}$ pressure foot, $\ge 20\,\text{mm}$ presser foot diameter, $0.001\,\text{mm}$ resolution).
* **Specimen Count:** 5 specimens sampled diagonally across fabric bolt, excluding 100 mm from selvedges.
* **Procedure:**
  1. Cut $100 \times 100\,\text{mm}$ specimens.
  2. Weigh each specimen to $0.1\,\text{mg}$.
  3. Compute areal weight in grams per square meter ($\text{g/m}^2$, GSM).
  4. Measure thickness under $1\,\text{kPa}$ preload after 10 s dwell time.

---

### 3.2 Cantilever Bending Stiffness (Flexural Rigidity)
* **Governing Standards:** ASTM D1388 (Option A — Cantilever Test) / ISO 9073-7 / BS 3356
* **Apparatus:**
  * Fixed-angle cantilever bending tester with a $41.5^\circ$ inclined datum slope.
  * Specimen slide rule with millimeter vernier.
* **Specimen Specifications:**
  * Dimensions: $200.0\,\text{mm} \times 25.0\,\text{mm}$.
  * Orientations: 5 specimens in **warp (machine)** direction, 5 in **weft (cross)** direction.
* **Procedure:**
  1. Place specimen on horizontal platform with face side up.
  2. Advance the specimen at a constant speed of $\sim 10\,\text{mm/s}$ over the edge until the leading edge touches the $41.5^\circ$ inclined plane.
  3. Read overhang length $l_o$ to the nearest $0.5\,\text{mm}$.
  4. Repeat for face-up, face-down, and reverse ends (4 readings per specimen, averaged).
* **Derived Physical Quantities:**
  * **Bending Length:** $c = \frac{l_o}{2}\;[\text{mm}]$
  * **Flexural Rigidity per unit width ($G$ or $B$):**
    $$B = w \cdot c^3 \times 10^{-3}\;[\mu\text{N}\cdot\text{m}]$$
    where $w$ is fabric weight in $\text{mg/cm}^2$ and $c$ is in mm.
  * **Cantilever Tip Deflection Profile:** High-resolution digital photograph of the cantilever profile side-view for direct geometric curve comparison against simulated mesh.

---

### 3.3 Uniaxial Tensile & Stretch Resistance
* **Governing Standards:** ASTM D5034 / ISO 13934-1 / KES-FB1 Tensile
* **Apparatus:**
  * Universal Testing Machine (UTM) with pneumatic grips (rubber-faced, flat jaws).
  * Load cell: $50\,\text{N}$ or $500\,\text{N}$ depending on fabric weight (class 0.5 calibration).
  * Optical extensometer or crosshead LVDT tracking gauge elongation.
* **Specimen Specifications:**
  * Dimensions: $200.0\,\text{mm} \times 50.0\,\text{mm}$ (strip test).
  * Gauge Length: $100.0 \pm 0.5\,\text{mm}$.
  * Orientations: 5 specimens **warp**, 5 **weft**, 5 **bias ($45^\circ$)**.
* **Procedure:**
  1. Mount specimen with $0.1\,\text{N}$ mounting pretension.
  2. Extend at constant crosshead speed of $50\,\text{mm/min}$ ($50\%/\text{min}$ strain rate) up to $20\%$ strain (or rupture, whichever occurs first).
  3. Record full force-elongation data at $\ge 50\,\text{Hz}$ sampling rate.
* **Derived Physical Quantities:**
  * Engineering Strain: $\varepsilon = \Delta L / L_0$.
  * Tensile Force per width: $F_w = F / W_0\;[\text{N/m}]$.
  * Initial Tangent Modulus ($E_{0-2\%}$), Intermediate Secant Modulus ($E_{5\%}$), and non-linear hardening curve.

---

## 4. Reference Specimen Archetypes

To cover the practical envelope of garment simulations, three standard fabric archetypes must be measured:

| Specimen Archetype | Target Composition | Target GSM | Target Thickness | Mechanical Characteristics |
| :--- | :--- | :--- | :--- | :--- |
| **Archetype A: Cotton Jersey** | 95% Cotton / 5% Elastane | $140 - 160\,\text{g/m}^2$ | $0.45 - 0.55\,\text{mm}$ | Very low bending stiffness, high non-linear stretch, pronounced shear/bias compliance |
| **Archetype B: Wool Suiting** | 100% Worsted Wool | $220 - 250\,\text{g/m}^2$ | $0.35 - 0.45\,\text{mm}$ | Moderate bending stiffness, crisp drape, low-to-moderate tensile stretch |
| **Archetype C: Denim / Heavy Canvas** | 100% Cotton 3/1 Twill | $380 - 420\,\text{g/m}^2$ | $0.75 - 0.90\,\text{mm}$ | High bending resistance, high tensile stiffness, heavy self-gravitational load |

---

## 5. Machine-Readable Data Formats

All experimental measurements must be stored in structured, version-controlled formats under `data/fabrics/`.

### 5.1 Tensile Force-Strain Curve (`.csv`)
File: `data/fabrics/<fabric_id>_tensile_<direction>.csv`

```csv
fabric_id,direction,sample_index,gauge_length_mm,width_mm,strain_percent,force_N,tensile_force_N_per_m
cotton_jersey_01,warp,1,100.0,50.0,0.000,0.000,0.00
cotton_jersey_01,warp,1,100.0,50.0,0.500,0.125,2.50
cotton_jersey_01,warp,1,100.0,50.0,1.000,0.310,6.20
cotton_jersey_01,warp,1,100.0,50.0,2.000,0.850,17.00
cotton_jersey_01,warp,1,100.0,50.0,5.000,3.400,68.00
cotton_jersey_01,warp,1,100.0,50.0,10.000,9.800,196.00
```

### 5.2 Material Property Manifest (`.json`)
File: `data/fabrics/<fabric_id>_manifest.json`

```json
{
  "schema_version": "1.0.0",
  "fabric_id": "cotton_jersey_01",
  "name": "Single Jersey 95CO/5EA",
  "validation_status": "PENDING_PHYSICAL_MEASUREMENTS",
  "provenance": {
    "testing_facility": "Unassigned (Protocol Defined)",
    "date_tested": null,
    "operator": null,
    "standards_followed": ["ISO 139", "ASTM D3776", "ASTM D1388", "ISO 13934-1"]
  },
  "environmental_conditions": {
    "temperature_celsius": 20.0,
    "relative_humidity_percent": 65.0
  },
  "physical_properties": {
    "areal_density_gsm": null,
    "thickness_mm": null,
    "bending_length_warp_mm": null,
    "bending_length_weft_mm": null,
    "flexural_rigidity_warp_uNm": null,
    "flexural_rigidity_weft_uNm": null,
    "tensile_modulus_warp_N_per_m": null,
    "tensile_modulus_weft_N_per_m": null,
    "tensile_modulus_bias_N_per_m": null
  },
  "cantilever_profile_curve_m": {
    "strip_length_m": 0.200,
    "strip_width_m": 0.025,
    "sampled_x_m": [],
    "measured_y_m": []
  }
}
```

---

## 6. Checklist for Physical Validation

Before any material profile is accepted as "Physically Validated":
- [ ] 5 test specimens conditioned for $\ge 24\,\text{h}$ under ISO 139 atmosphere.
- [ ] Areal density verified by analytical balance ($100 \times 100\,\text{mm}$ die).
- [ ] Cantilever overhang lengths recorded in both warp and weft directions.
- [ ] Tensile force-strain curves obtained across warp, weft, and $45^\circ$ bias up to $\ge 10\%$ strain.
- [ ] Raw `.csv` time-series data committed to repository.
- [ ] Optimization routine fitted `(distComp, bendComp)` against the physical measurements.
- [ ] Out-of-sample validation test (e.g. Cusick drape meter or 3D hemispherical punch) passed with $<10\%$ error.
