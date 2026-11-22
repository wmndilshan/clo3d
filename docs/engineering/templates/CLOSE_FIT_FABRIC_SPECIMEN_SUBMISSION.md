# Close-Fit Fabric Specimen Submission Sheet

**Purpose:** completed by the submitting project **before** specimens are sent to the textile laboratory. It identifies the fabrics, the directions and the specimens, and lists the tests requested.

**What this sheet is not:** a completed sheet records what was *requested and sent*. It does not establish that any measurement has been performed, and nothing on it is a measurement result.

**Background:** the test programme comes from `docs/engineering/CLOSE_FIT_MATERIAL_RESEARCH.md` (sections 2 and 3). Field definitions, file formats and identifier rules are in `CLOSE_FIT_LAB_DATA_GUIDE.md` (same folder). Raw results are returned in the CSV templates in `data/templates/close_fit_material/`.

**How to fill it in:**

- Write values in the blank cells.
- A field that does not apply: `NA`. A field that applies but is not known: `NR`. Never leave a required field blank, and never use `0` for "unknown".
- Values marked *Example* are illustrations of format only. Replace them; do not copy them.

**Two materials per submission:**

| Material role | Code | Description |
|---|---|---|
| Close-fit jersey | `JERSEY` | The cotton/elastane single jersey used for the garment body |
| Elastic binding | `BINDING` | The separate rib, knitted elastic or woven elastic used for waistbands and leg bands |

Submit each material with its own material ID. If several lots or articles are submitted, each one is a separate material ID.

---

## A. Project and specimen identification

Complete one table per material.

| Field | Jersey | Binding |
|---|---|---|
| Project / reference ID | | |
| Material ID (see guide section 3; *Example:* `CFJ01`, `CFB01`) | | |
| Fabric supplier | | |
| Supplier article or product number | | |
| Manufacturing lot or batch | | |
| Fabric composition by mass, **as stated by the supplier** (*Example format only:* `cotton 95%; elastane 5%`. Do not assume this value) | | |
| Source of the composition (supplier data sheet / supplier certificate / fibre analysis by ___) | | |
| Fabric construction (*Example:* single jersey; 1x1 rib; knitted elastic; woven elastic) | | |
| Colour | | |
| Finish (if known) | | |
| Face side identification (how the face is marked; see section B) | | |
| Intended garment use (*Example:* close-fit boxer briefs, body panels / waistband) | | |
| Quantity supplied (length × width, or number of finished bands) | | |
| Date submitted (ISO 8601, YYYY-MM-DD) | | |
| Laboratory reference number (filled by the laboratory) | | |

**Finished bindings only** (if finished, sewn bands are also sent):

| Field | Value |
|---|---|
| Number of finished bands | |
| Band construction (how it is sewn, closure seam type) | |
| Intended position (waistband / left leg / right leg) | |
| Relaxed circumference, if measured before dispatch (mm; method; else `NR`) | |

**Contacts** (fill in; do not invent):

| Role | Name | Organisation | Email | Telephone |
|---|---|---|---|---|
| Submitter | | | | |
| Technical contact for questions | | | | |
| Laboratory contact | | | | |

---

## B. Fabric direction identification

The laboratory **cannot infer directions reliably from an unmarked knit.** Directions must be marked on the original fabric by the submitter before cutting.

| Direction | Code | Definition | Garment meaning |
|---|---|---|---|
| Course | `COURSE` | Across the fabric, along a row of loops (perpendicular to the selvedge or tubular fold) | The garment's circumferential (girth) direction |
| Wale | `WALE` | Along the fabric, along a column of loops (parallel to the selvedge) | The garment's vertical direction |
| Bias 45° | `BIAS45` | 45° between course and wale; state which diagonal (see below) | Optional additional direction |
| Biaxial | `BIAXIAL` | Combined loading of course and wale | Optional |
| Not applicable | `NA` | Bindings tested as loops or finished bands, or tests without a direction | — |

**Marking instruction:**

1. On the **face** side, draw an arrow pointing along the wale, labelled `W`, and a line across it labelled `C`, every 300 mm or less across the whole piece.
2. Mark `FACE` at the same intervals.
3. For bias specimens, mark the diagonal used: `BIAS45-R` (rising to the right when the wale points up) or `BIAS45-L`.
4. Use a fine fabric marker, **outside the gauge area** of every specimen. Ink must not stiffen the test region.
5. Photograph the marked piece with a ruler, and attach the photograph reference here: ______

**Confirmation:**

| Check | Submitter (initials, date) | Laboratory on receipt (initials, date) |
|---|---|---|
| Course and wale marked on the face | | |
| Face side marked | | |
| Bias diagonal marked (if bias specimens requested) | | |
| Markings legible and outside the gauge areas | | |

---

## C. Specimen inventory

Specimen IDs follow `<MATERIAL_ID>-<DIRECTION CODE>-<TEST CODE>-<NN>` (guide section 3). For example, `CFJ01-C-CYC30-03` is the third course specimen of jersey CFJ01 for the 30% cycle test. Direction codes in IDs: `C`, `W`, `B45`, `BX`, `NA`.

The counts are the proposed **minimum**. **Each specimen is used for one test only**: a specimen that has been cycled is not reused for another target or rate.

**Jersey:**

| Specimen ID range | Material ID | Direction | Test type (code) | Count | Nominal dimensions (mm) | Notes |
|---|---|---|---|---|---|---|
| `__-NA-DEN-01…05` | | NA | Areal density (`DEN`) | 5 | per the standard | |
| `__-NA-THK-01…05` | | NA | Thickness (`THK`) | 5 readings | per the standard | Record the presser-foot pressure |
| `__-NA-STI-01…05` | | NA | Stitch density (`STI`), courses and wales | 5 locations | — | |
| `__-C-TEN-01…05` | | COURSE | Tensile to 60% (`TEN`) | 5 | 50 wide, 100 gauge | Large strain included |
| `__-W-TEN-01…05` | | WALE | Tensile to 60% (`TEN`) | 5 | 50 wide, 100 gauge | |
| `__-C-CYC20-01…05` | | COURSE | 5 cycles to 20% (`CYC20`) | 5 | 50 wide, 100 gauge | |
| `__-C-CYC30-01…05` | | COURSE | 5 cycles to 30% (`CYC30`) | 5 | 50 wide, 100 gauge | |
| `__-C-CYC40-01…05` | | COURSE | 5 cycles to 40% (`CYC40`) | 5 | 50 wide, 100 gauge | |
| `__-W-CYC20-01…05` | | WALE | `CYC20` | 5 | 50 wide, 100 gauge | |
| `__-W-CYC30-01…05` | | WALE | `CYC30` | 5 | 50 wide, 100 gauge | |
| `__-W-CYC40-01…05` | | WALE | `CYC40` | 5 | 50 wide, 100 gauge | |
| `__-C-RATE050-01…03` | | COURSE | 30% cycle at 50 mm/min (`RATE050`) | 3 | 50 wide, 100 gauge | |
| `__-C-RATE500-01…03` | | COURSE | 30% cycle at 500 mm/min (`RATE500`) | 3 | 50 wide, 100 gauge | |
| `__-C-RATE2000-01…03` | | COURSE | 30% cycle at 2000 mm/min (`RATE2000`) | 3 | 50 wide, 100 gauge | |
| `__-W-RATE050/500/2000-01…03` | | WALE | As above | 3 per rate | 50 wide, 100 gauge | |
| `__-B45-TEN-01…03` | | BIAS45 | Optional 45° **strip** tensile (`TEN`) | 3 | 50 wide, 100 gauge | A strip test, **not** a shear test |
| `__-BX-BIAX-01…03` | | BIAXIAL | Optional biaxial (`BIAX`) | 3 | per the instrument | |
| `__-NA-FRIC-01…03` | | NA | Optional friction against skin simulant (`FRIC`) | 3 | per the instrument | |
| `__-*-SPARE-01…` | | | Spares | ≥ 20% of each set | | Unassigned until used; reassign and record |

**Binding:**

| Specimen ID range | Material ID | Direction | Test type (code) | Count | Nominal dimensions (mm) | Notes |
|---|---|---|---|---|---|---|
| `__-NA-BTEN-01…05` | | NA (lengthwise) | Binding tensile, strip or loop (`BTEN`) | 5 | per EN 14704-3 / ASTM D4964 | State the form |
| `__-NA-BCYC-01…05` | | NA | Binding cycles to the working extension (`BCYC`) | 5 | as above | Working extension from section E |
| `__-NA-BFIN-01…03` | | NA | Finished sewn band: relaxed circumference, then a loop cycle (`BFIN`) | 3 | finished band | Seam and edge observations required |
| `__-NA-SPARE-01…` | | | Spares | ≥ 20% | | |

If the laboratory changes any count or dimension, it is recorded as a deviation (section F).

---

## D. Conditioning and preparation

**Proposed procedure** (from the research document):

- ISO 139 standard atmosphere: **20 °C, 65% relative humidity**.
- **At least 24 hours**, relaxed, flat, without tension, before cutting, and again after cutting before testing.
- Specimens cut exactly on the marked direction; cut angle recorded.

**The laboratory must confirm the current edition of every referenced standard and follow its requirements where they differ from this proposed procedure.** Each difference is recorded as a deviation.

| Field | Value (filled by the laboratory) |
|---|---|
| Conditioning standard and edition applied | |
| Actual temperature (°C, mean and range) | |
| Actual relative humidity (%, mean and range) | |
| Conditioning start (ISO 8601 date and time) | |
| Conditioning end (ISO 8601 date and time) | |
| Duration (h) | |
| Fabric laid flat without tension? (Y / N) | |
| Test atmosphere if different from conditioning | |
| Deviations (reference to section F) | |

---

## E. Requested tests

Proposed values are from `CLOSE_FIT_MATERIAL_RESEARCH.md` section 2. **Any change to a proposed value is recorded as a laboratory deviation (section F).** The standards are the intended references; the laboratory confirms the edition.

| # | Test | Material | Proposed method | Proposed parameters | Return in | Requested? (Y / N) |
|---|---|---|---|---|---|---|
| 1 | Areal density | Jersey, binding | ISO 3801 or ASTM D3776 | ≥ 5 specimens | `physical_raw_data_template.csv` | |
| 2 | Thickness | Jersey, binding | ISO 5084 | ≥ 5 readings; state pressure and foot area | `physical_raw_data_template.csv` | |
| 3 | Stitch density, courses and wales per cm | Jersey | Count over a stated length | ≥ 5 locations | `physical_raw_data_template.csv` | |
| 4 | Course tensile | Jersey | EN 14704-1 strip (or ASTM D4964) | 50 mm wide, 100 mm gauge, extension-controlled, data ≥ 10 Hz | `tensile_raw_data_template.csv` | |
| 5 | Wale tensile | Jersey | As 4 | As 4 | `tensile_raw_data_template.csv` | |
| 6 | Large-strain tensile | Jersey | As 4 | To 60% extension, or the fabric's limit; record where curling, necking or clamp slip begins | `tensile_raw_data_template.csv` | |
| 7 | Biaxial or combined direction (optional) | Jersey | EN 14704-2 multiaxial, or a KES-FB1-type strip with transverse restraint | State the method | `tensile_raw_data_template.csv` (one row per axis per sample) | |
| 8 | 45° strip (optional) | Jersey | As 4, cut at 45° | **Reported as a strip test, not a shear test** | `tensile_raw_data_template.csv` | |
| 9 | Five-cycle loading and unloading | Jersey | As 4 | 5 cycles each to 20%, 30% and 40% extension; unload to zero force; fresh specimens per target | `cyclic_tensile_raw_data_template.csv` | |
| 10 | Residual extension | Jersey | Gauge length remeasured at zero force | Immediately after the last unload, then 60 s, 30 min and 24 h | `cyclic_tensile_raw_data_template.csv` (RECOVERY rows) | |
| 11 | Rate comparison | Jersey | The 30% cycle of test 9 | 50, 500 and 2000 mm/min | `cyclic_tensile_raw_data_template.csv` | |
| 12 | Friction against skin simulant (optional) | Jersey | Sled method; state the simulant | Static and kinetic | `physical_raw_data_template.csv` | |
| B1 | Binding tensile | Binding | EN 14704-3 (narrow fabrics) or ASTM D4964 loop | Load and unload, to beyond the working extension | `elastic_binding_raw_data_template.csv` | |
| B2 | Binding cycles | Binding | As B1 | 5 cycles to the working extension: ___ % (from the submitter, else `NR` and test B1 only) | `elastic_binding_raw_data_template.csv` | |
| B3 | Binding recovery | Binding | As B1 | Residual at 1 min, 30 min and 24 h | `elastic_binding_raw_data_template.csv` | |
| B4 | Finished band | Binding (sewn) | Relaxed circumference, then a loop cycle | Seam and edge observations | `elastic_binding_raw_data_template.csv`; relaxed circumference also in `specimen_metadata_template.csv` | |

**Working extension for the binding (submitter):** only the submitter can supply this, from a measured relaxed band circumference and a stated body circumference.

| Field | Value |
|---|---|
| Measured relaxed circumference of the finished band (mm) | |
| Body circumference at the band line (mm) and its source | |
| Working extension = body / relaxed − 1 (%) | |

If either input is not measured, write `NR`. **No pre-tension or working extension is to be assumed.**

---

## F. Deviation log (filled by the laboratory)

| Deviation ID | Test # / specimen IDs | Requested | Actually done | Reason | Approved by (submitter) |
|---|---|---|---|---|---|
| DEV-01 | | | | | |
| DEV-02 | | | | | |

---

## G. Provenance and return

**Filled by the laboratory on return:**

| Field | Value |
|---|---|
| Laboratory name | |
| Laboratory accreditation (e.g. ISO/IEC 17025 scope reference) | |
| Operator(s) | |
| Measurement dates | |
| Instrument identification (make, model, serial) | |
| Load cell(s) (ID, capacity) | |
| Calibration certificate reference(s) and dates | |
| Test methods and editions applied | |
| Raw instrument files supplied (names and SHA-256 checksums; see the guide) | |
| CSV exports supplied | |
| Deviations (section F references) | |

**Filled by the project reviewer only, after return:**

| Field | Value |
|---|---|
| `data_origin` recorded as | `REAL_PHYSICAL_MEASUREMENT` only if the laboratory performed the measurement; otherwise the true origin |
| Audit status | `UNVERIFIED` on receipt. Changed only by the project's review process, outside this package |
| Reviewer | |
| Review date | |
| Verification date | |
| Audit reason / notes | |

Returned data **does not become verified by being returned**. Verification, and any calibration claim, follow the project's own review and the requirements of `FabricSpecimenRecord::canClaimPhysicalValidation()` (`cpp/physics/FabricMeasurementData.h`).

**Sign-off:**

| | Name | Signature | Date |
|---|---|---|---|
| Submitter | | | |
| Laboratory (receipt) | | | |
| Laboratory (results issued) | | | |
