# Close-Fit Fabric Laboratory Data Guide

**For:** the textile laboratory returning measurements, and the project engineers who will review and ingest them.

**Status of this package:** documentation and data templates only. The templates contain **no measurement records**. A completed template does not establish that a measurement was performed, and a returned file does not establish that the data is verified (section 10).

**Package contents:**

| File | Purpose |
|---|---|
| `docs/engineering/templates/CLOSE_FIT_FABRIC_SPECIMEN_SUBMISSION.md` | Submission sheet: materials, directions, specimen inventory, conditioning, requested tests, deviations, provenance |
| `data/templates/close_fit_material/specimen_metadata_template.csv` | One row per specimen: identity, direction, dimensions, conditioning, laboratory, instrument, provenance, outcome |
| `data/templates/close_fit_material/tensile_raw_data_template.csv` | Raw time series of monotonic tensile tests: course, wale, 45° strip, biaxial |
| `data/templates/close_fit_material/cyclic_tensile_raw_data_template.csv` | Raw time series of the 5-cycle tests (20 / 30 / 40%), the rate tests, and the residual-extension readings |
| `data/templates/close_fit_material/elastic_binding_raw_data_template.csv` | Raw time series and recovery readings for the binding material and finished bands |
| `data/templates/close_fit_material/physical_raw_data_template.csv` | Individual raw readings: areal mass, thickness, stitch counts, friction |
| `data/templates/close_fit_material/derived_measurements_template.csv` | Results calculated from the raw files, each referencing its raw source |

The test programme is defined in `docs/engineering/CLOSE_FIT_MATERIAL_RESEARCH.md` sections 2 and 3.

## 1. General file rules

- **Format:** CSV, UTF-8, comma-separated, first row = the header exactly as in the template. Do not rename, reorder or remove columns. Columns may not be added; put extra information in `observation_note` or `notes`.
- **Quoting:** quote any text containing a comma, quote or line break (RFC 4180: a quote inside a quoted field is doubled).
- **Decimal separator:** a point (`12.5`), never a comma. No thousands separators.
- **One observation per row.** A row is one instrument sample, one reading or one derived value. Never put several samples in one row.
- **Dates and times:** ISO 8601, `YYYY-MM-DD` or `YYYY-MM-DDThh:mm:ss` with a UTC offset (`2027-01-15T10:30:00+05:30`).
- **Units are fixed by the column name** (suffix `_mm`, `_s`, `_pct`, `_N`, `_N_m`, `_C`, `_h`, `_deg`, `_mm_min`, `_Hz`). The only exception is a raw force, which is recorded in the instrument's own unit with that unit in the paired `_unit` column (section 4).
- **Test-constant columns** (method, speed, instrument, operator, conditions) repeat the same value on every row of a test. Within one `test_id` they must be identical.
- **One file per test is allowed, and recommended for large time series:** name it `<test_id>.csv` with the same header. Several tests in one file are also allowed.

## 2. Missing values

| Code | Meaning | Use |
|---|---|---|
| `NA` | Not applicable | The field has no meaning for this row (e.g. `cycle_number` in a monotonic test, `force_raw` on a RECOVERY row) |
| `NR` | Not recorded | The field applies but was not measured or not available |
| empty | **Not allowed** | Every cell holds a value, `NA` or `NR` |

`0` always means a measured zero, never "unknown". Do not use `-`, `N/A`, `none`, `?`, or `999`.

## 3. Identifiers and how files relate

| Identifier | Format | Rule |
|---|---|---|
| `project_id` | Assigned by the submitter | Same in every file of the submission |
| `material_id` | Letters, digits, `_`, `-` (*Example:* `CFJ01` jersey, `CFB01` binding) | One per fabric article and lot |
| `specimen_id` | `<material_id>-<dir>-<test>-<NN>`, characters `A–Z a–z 0–9 _ -` only | Unique across the whole submission. `<dir>`: `C`, `W`, `B45`, `BX`, `NA`. `<test>`: test code (section 3.1). `NN`: 01, 02, … |
| `test_id` | `<specimen_id>-T<NN>` | One per test run on a specimen. A specimen normally has one test (`-T01`); a repeated attempt after a fault gets `-T02` and both are kept |
| `source_piece_id` | Submitter's label for the fabric piece or roll a specimen was cut from | Links specimens cut from the same piece |
| `derived_id` | `<material_id>-D<NNNN>` | One per derived row |
| `deviation_refs` | `DEV-NN` from the submission sheet section F; several separated by `;` | |

The identifier character rule matches the project schema's `specimen_id` pattern (`^[A-Za-z0-9_\-]+$`).

**Linking:** every raw row carries `project_id`, `material_id`, `specimen_id` and `test_id`. The specimen's identity, direction, dimensions, conditioning and provenance are in `specimen_metadata_template.csv`, one row per specimen. A derived row lists the `specimen_ids` and `source_test_ids` it was calculated from.

### 3.1 Test codes

| Code | Test | Raw file |
|---|---|---|
| `DEN` | Areal density | physical |
| `THK` | Thickness | physical |
| `STI` | Stitch density (courses and wales) | physical |
| `FRIC` | Friction against skin simulant (optional) | physical |
| `TEN` | Monotonic tensile, including large strain to 60% (course, wale, 45° strip) | tensile |
| `BIAX` | Biaxial or combined direction (optional) | tensile |
| `CYC20`, `CYC30`, `CYC40` | Five cycles to 20 / 30 / 40% extension | cyclic |
| `RATE050`, `RATE500`, `RATE2000` | 30% cycle at 50 / 500 / 2000 mm/min | cyclic |
| `BTEN` | Binding tensile, strip or loop | binding |
| `BCYC` | Binding cycles to the working extension | binding |
| `BFIN` | Finished sewn band | binding |
| `SPARE` | Unused spare; reassigned specimens get a new ID and the reassignment is noted | — |

## 4. Directions

| `direction` value | ID code | Definition |
|---|---|---|
| `COURSE` | `C` | Across the fabric, along a row of loops. Represents the garment's girth direction |
| `WALE` | `W` | Along the fabric, along a column of loops. Represents the garment's vertical direction |
| `BIAS45` | `B45` | 45° between course and wale. The diagonal is given by `cut_angle_deg` in the metadata: `+45` when it rises to the right with the wale pointing up (`BIAS45-R` on the fabric), `-45` for the other diagonal |
| `BIAXIAL` | `BX` | Combined loading. Each sample is recorded as one row per loaded axis, with `load_axis` = `COURSE` or `WALE` |
| `NA` | `NA` | No direction (physical readings without direction, binding loops and finished bands) |

Directions are those **marked by the submitter on the fabric** (submission sheet section B). The laboratory does not infer them. If markings are missing or unclear, the specimen is not tested and the problem is reported.

**Course and wale are recorded as such.** They are not translated into `warp` / `weft` in these files (see section 11 on the schema mapping).

## 5. Forces, extension and units

| Quantity | Column | Unit | Rule |
|---|---|---|---|
| Raw force | `force_raw` + `force_raw_unit` | The instrument's unit: `N`, `cN`, `gf` or `kgf` | **Exactly as recorded by the instrument.** Not converted, smoothed or zeroed after the fact |
| Force in newtons | `force_N_lab` | N | Optional laboratory conversion. `NR` if not supplied. Never replaces `force_raw` |
| Line tension | `line_tension_N_m_lab` | N/m (force / specimen width) | Optional laboratory value, `NR` if not supplied. The project recalculates it from `force_raw` and the measured width |
| Pre-load | `preload_raw` + `preload_raw_unit` | Instrument unit | The pre-tension applied before the gauge length was set |
| Displacement | `displacement_mm` | mm | Crosshead (or extensometer) displacement from the start of the test |
| Gauge length | `gauge_length_mm` | mm | The actual length between clamps at the start, after pre-load |
| Extension | `extension_pct` | % of the gauge length | = 100 × displacement / gauge length. 25.0 means 25%, not 0.25 |
| Time | `time_from_test_start_s`, `time_in_cycle_s` | s | |
| Speed | `crosshead_speed_mm_min` | mm/min | |
| Sample rate | `data_rate_Hz` | Hz | Proposed ≥ 10 Hz |
| Temperature, humidity | `temperature_C`, `relative_humidity_pct` | °C, % | Of the test atmosphere at the time of the test |
| Load cell capacity | `load_cell_capacity` + `load_cell_capacity_unit` | Instrument unit | |

The project calculates strain = `extension_pct` / 100 for ingestion. Derived values never overwrite raw columns.

## 6. Loading, unloading and repeated cycles

**`phase` values** (cyclic and binding files):

| `phase` | Meaning | Force columns | Recovery columns |
|---|---|---|---|
| `LOAD` | Extension increasing within a cycle | Filled | `NA` |
| `UNLOAD` | Extension decreasing within a cycle | Filled | `NA` |
| `HOLD` | A dwell at constant extension (only if the method requires one) | Filled | `NA` |
| `RECOVERY` | A residual-length reading at zero force after the last unload | `NA` | Filled |

**Rules:**

- Every cycle is recorded **separately and completely**: all LOAD rows, then all UNLOAD rows, with `cycle_number` 1 to 5. **Never average loading and unloading, or several cycles, into one curve.** Hysteresis and cycle-to-cycle change are evaluated from the raw rows.
- `sample_index` counts samples from 1 across the whole test and never resets. `time_in_cycle_s` restarts at 0 at the start of each cycle's LOAD.
- `target_extension_pct` is the requested target (20, 30 or 40 for the jersey; the submitter's working extension for the binding). `cycle_peak_extension_pct` is the **actual** maximum reached in that cycle, repeated on every row of that cycle.
- `cycles_planned` is 5. If a test stops early, the rows recorded are kept, the last cycle's rows are flagged, and `test_outcome` in the metadata is `FAILED` or `ABANDONED`.
- `unload_end_criterion`: `ZERO_FORCE` (unload until the force returns to the pre-load; proposed) or `ZERO_EXTENSION` (return to the start position), as actually used.
- **Residual extension.** After the last unload, record RECOVERY rows with:
  - `recovery_elapsed_s` = 0 (immediately), 60, 1800 and 86400 for the jersey. The binding uses 60, 1800 and 86400 (and 0 if measured);
  - `residual_gauge_length_mm` (binding: `residual_length_mm`);
  - `residual_extension_pct` = 100 × (residual length / original gauge length − 1).

  Where the specimen was removed from the clamps for the later readings, say how it was stored and measured in `observation_note`.
- **Rate tests** (`RATE050`, `RATE500`, `RATE2000`) are 30% cycle tests and use the cyclic file. `crosshead_speed_mm_min` distinguishes them.

## 7. Quality flags, failures and anomalies

`quality_flag` holds one or more codes separated by `;`. `OK` only when nothing below applies.

| Code | Meaning |
|---|---|
| `OK` | No anomaly observed |
| `CLAMP_SLIP` | Specimen slipped in a clamp (visible movement, or a force drop at constant displacement) |
| `JAW_BREAK` | Failure at or inside a clamp |
| `CURLING` | Edge curling changed the effective width |
| `NECKING` | Pronounced narrowing in the gauge area |
| `LADDERING` | Loops running (ladder) in the gauge area |
| `EDGE_FRAY` | Fraying or unravelling at a cut edge |
| `SPECIMEN_DAMAGE` | Damage before or during the test (state which in the note) |
| `BREAK` | Specimen broke in the gauge area |
| `OVERLOAD` | Force exceeded the load-cell range |
| `INSTRUMENT_FAULT` | Instrument or software fault |
| `CONDITIONS_OUT_OF_RANGE` | Test atmosphere outside the stated tolerance |
| `MARKING_UNCLEAR` | Direction marking missing or unclear |
| `OTHER` | Explain in `observation_note` |

**Rules:**

- **Flag the rows where the event occurs** (for example from the first slipping sample onward), not only the test.
- **Do not delete rows from a failed test.** Keep them, flag them, and record the outcome in the metadata (`test_outcome`).
- Damaged specimens that were not tested get a metadata row with `test_outcome` = `NOT_TESTED` and the reason.
- Record the extension at which curling, necking or slip **began** in `observation_note` (requested for test 6).

## 8. Raw file preservation and delivery

- Deliver the **original instrument files** (native format) for every test, unchanged, plus the CSV exports.
- Name each raw file in `raw_source_file` (metadata) with its SHA-256 checksum in `raw_source_file_sha256`, and the CSV export in `export_file`.
- Raw files are not edited after the test. A correction is a new export with a note, never an overwrite.
- Include the calibration certificates (or their references and dates) for every load cell and extensometer used.
- Include the completed submission sheet with its deviation log.

## 9. Derived values

`derived_measurements_template.csv` holds results **calculated from raw data**, by the laboratory or later by the project. It never holds a raw instrument sample.

**Every derived row must:**

- name the `specimen_ids` and `source_test_ids` it was calculated from, and the `source_raw_files`;
- state the `calculation_method` and the `software_name_version`;
- state who calculated it (`calculated_by`, with `calculated_by_role` = `LABORATORY` or `PROJECT`).

A derived value without a raw source is not accepted. **Derived values are never estimated, filled in from data sheets or the literature, or copied from another fabric.** A value that could not be calculated is `NR`.

**`statistic` values:**

| Code | Meaning |
|---|---|
| `SPECIMEN` | Value for a single specimen (one specimen in `specimen_ids`) |
| `MEAN` | Mean over `sample_count` specimens |
| `SD` | Standard deviation over `sample_count` specimens |
| `CI95_LOW`, `CI95_HIGH` | Bounds of a 95% interval; state the method in `calculation_method` |
| `MIN`, `MAX` | Range |

**`quantity` codes:**

| Code | Unit | Notes |
|---|---|---|
| `AREAL_DENSITY` | g/m2 | |
| `THICKNESS` | mm | State the pressure in `calculation_method` |
| `COURSES_PER_CM`, `WALES_PER_CM` | 1/cm | |
| `INITIAL_TANGENT_MODULUS` | N/m | Line-tension slope over the first 2% extension, unless stated otherwise |
| `SECANT_MODULUS` | N/m | Line tension / strain at `target_extension_pct` (5, 10, 20, 30, 40) |
| `LINE_TENSION_AT_EXTENSION` | N/m | Line tension at `target_extension_pct` |
| `LOADING_CURVE` | NA | Reference to a derived curve file (`curve_reference`); `value` = `NA` |
| `UNLOADING_CURVE` | NA | As above, per `cycle_number` |
| `HYSTERESIS_LOOP_AREA` | J/m2 | Area between loading and unloading T(ε) for `cycle_number` |
| `RESIDUAL_EXTENSION` | % | At `recovery_elapsed_s` |
| `MAX_FORCE`, `EXTENSION_AT_BREAK` | N, % | If the specimen was taken to break |
| `FRICTION_STATIC`, `FRICTION_KINETIC` | 1 (dimensionless) | Against the simulant named in `calculation_method` |
| `BAND_RELAXED_CIRCUMFERENCE` | mm | Finished band |
| `BAND_WORKING_EXTENSION` | % | **Project only** (`calculated_by_role` = `PROJECT`). Needs a measured relaxed circumference and a stated body circumference (source in `note`). Not calculated by the laboratory, and never assumed |

Columns not used by a quantity are `NA`. `uncertainty_value` / `uncertainty_unit` / `uncertainty_basis` state the measurement uncertainty and how it was obtained (e.g. "expanded, k = 2, from calibration class and width tolerance"). `NR` if not determined.

`review_status`: `NOT_REVIEWED` on creation; `REVIEWED` or `REJECTED` by the project reviewer only.

## 10. Provenance safeguards

**`data_origin`** (metadata and derived files) uses the project's categories:

| Value | Use |
|---|---|
| `REAL_PHYSICAL_MEASUREMENT` | The laboratory performed this measurement on this specimen |
| `PUBLISHED_LITERATURE_SUMMARY` | Values taken from a publication or a supplier data sheet. **Not** a measurement by this programme |
| `SYNTHETIC_SIMULATED` | Produced by simulation (the project's term for "simulated") |
| `ESTIMATED` | **Not a valid origin for any row in these files.** Estimates are not recorded here. The project schema has no such category (section 11) |
| `ILLUSTRATIVE_SYNTHETIC_FIXTURE` | Test fixtures only. Never in a laboratory return |

**Rules:**

- `provenance_verified` is **always `false`** in a returned file. It must be written explicitly; never leave it out (section 11, gap G7).
- `audit_status` is **always `UNVERIFIED`** in a returned file. Only the project's review sets `VERIFIED` or `REJECTED`, outside this package, with `reviewer`, `review_date_iso8601` and `verification_date_iso8601`.
- Nothing in these templates, and nothing returned in them, constitutes physical validation or calibration. Those require the project review and the conditions of `FabricSpecimenRecord::canClaimPhysicalValidation()`: real measurement, verified provenance, a named laboratory, a calibration certificate, and audit status `VERIFIED`. This package does not weaken or bypass them.
- **No synthetic example rows are included in any template.** Examples in the documents are labelled *Example* and are format illustrations only.

## 11. Field dictionary

`M` = mandatory (value, `NA` or `NR` as defined; must not be empty), `O` = optional (`NR` if not supplied), `C` = conditional (mandatory when the stated condition applies, otherwise `NA`).

### 11.1 Shared columns

| Column | Req. | Unit / values | Meaning |
|---|---|---|---|
| `project_id` | M | text | Submission project ID |
| `material_id` | M | ID | Material (section 3) |
| `specimen_id` | M | ID | Specimen (section 3) |
| `test_id` | M | ID | Test run (section 3) |
| `test_start_iso8601` | M | ISO 8601 date-time | Start of the test run |
| `test_method` | M | text | Standard or method applied (e.g. `EN 14704-1`) |
| `test_method_edition` | M | text | Edition / year applied, or `NR` |
| `sample_index` | M (time series) | integer from 1 | Sample counter within the test |
| `time_from_test_start_s` | M (time series) | s | Time since test start |
| `crosshead_speed_mm_min` | M | mm/min | Speed used |
| `data_rate_Hz` | M | Hz | Sampling rate |
| `temperature_C` | M | °C | Test atmosphere |
| `relative_humidity_pct` | M | % | Test atmosphere |
| `instrument_id` | M | text | Make, model, serial or the laboratory's asset ID |
| `load_cell_id` | M | text | Load cell used |
| `load_cell_capacity` | M | number | Capacity, in `load_cell_capacity_unit` |
| `load_cell_capacity_unit` | M | `N`, `cN`, `gf`, `kgf` | |
| `operator` | M | text | Who ran the test |
| `quality_flag` | M | codes (section 7) | |
| `observation_note` | O | text | Free observations |

### 11.2 `specimen_metadata_template.csv` (one row per specimen)

| Column | Req. | Unit / values | Meaning |
|---|---|---|---|
| `material_role` | M | `JERSEY`, `BINDING` | |
| `source_piece_id` | M | text | Fabric piece or roll cut from |
| `supplier_name`, `supplier_article`, `manufacturing_lot` | M | text | From the submission sheet |
| `composition_as_supplied` | M | text, e.g. `cotton NN%; elastane NN%` | As stated by the source; `NR` if unknown. Never assumed |
| `composition_source` | M | text | Data sheet, certificate, fibre analysis |
| `fabric_construction` | M | `knit`, `woven`, `nonwoven` | The schema's categories |
| `knit_or_binding_type` | M | text | e.g. single jersey, 1x1 rib, knitted elastic |
| `colour`, `finish` | O | text | |
| `face_identification` | M | text | How the face was identified and marked |
| `direction` | M | section 4 | |
| `cut_angle_deg` | M | deg | Angle from the wale: 0 wale, 90 course, ±45 bias; `NA` for loops and physical tests |
| `test_type` | M | test code (section 3.1) | |
| `test_method`, `test_method_edition` | M | text | |
| `nominal_width_mm`, `nominal_length_mm`, `nominal_gauge_length_mm` | M | mm | Requested |
| `measured_width_mm`, `measured_length_mm` | M | mm | Measured after conditioning, before testing |
| `finished_band_relaxed_circumference_mm` | C (`BFIN`) | mm | Measured, relaxed, conditioned |
| `finished_band_measurement_method` | C (`BFIN`) | text | How it was measured |
| `cut_date_iso8601`, `cut_by` | M | date, text | |
| `conditioning_standard`, `conditioning_standard_edition` | M | text | e.g. ISO 139 and its year |
| `conditioning_start_iso8601`, `conditioning_end_iso8601` | M | date-time | |
| `conditioning_temperature_C`, `conditioning_relative_humidity_pct`, `conditioning_duration_h` | M | °C, %, h | Actual values |
| `test_date_iso8601` | M | date | |
| `laboratory_name`, `laboratory_reference`, `laboratory_accreditation` | M | text | Accreditation `NR` if none |
| `operator`, `instrument_id`, `load_cell_id` | M | text | |
| `calibration_certificate_ref` | M | text | Certificate reference and date for the force measurement chain |
| `raw_source_file`, `raw_source_file_sha256`, `export_file` | M | text | Section 8 |
| `data_origin` | M | section 10 | |
| `provenance_verified` | M | `false` | Section 10 |
| `deviation_refs` | M | `DEV-NN;…` or `NA` | |
| `test_outcome` | M | `COMPLETED`, `FAILED`, `ABANDONED`, `NOT_TESTED` | |
| `audit_status` | M | `UNVERIFIED` | Section 10 |
| `audit_reason` | O | text | |
| `reviewer`, `review_date_iso8601`, `verification_date_iso8601` | M | text, date | `NA` on return; filled by the project review |
| `notes` | O | text | |

### 11.3 `tensile_raw_data_template.csv` (monotonic; one row per sample)

| Column | Req. | Unit / values | Meaning |
|---|---|---|---|
| `direction` | M | `COURSE`, `WALE`, `BIAS45`, `BIAXIAL` | |
| `load_axis` | M | `COURSE`, `WALE`, or the direction for uniaxial | Axis of this row's force (biaxial: one row per axis per sample) |
| `test_type` | M | `TEN`, `BIAX` | |
| `displacement_mm`, `gauge_length_mm`, `extension_pct` | M | mm, mm, % | Section 5 |
| `force_raw`, `force_raw_unit` | M | instrument unit | Section 5 |
| `force_N_lab`, `line_tension_N_m_lab` | O | N, N/m | Section 5 |
| `specimen_width_mm` | M | mm | Measured width |
| `preload_raw`, `preload_raw_unit` | M | instrument unit | |

### 11.4 `cyclic_tensile_raw_data_template.csv` (one row per sample or recovery reading)

| Column | Req. | Unit / values | Meaning |
|---|---|---|---|
| `direction` | M | `COURSE`, `WALE` | |
| `test_type` | M | `CYC20`, `CYC30`, `CYC40`, `RATE050`, `RATE500`, `RATE2000` | |
| `target_extension_pct` | M | % | Requested target |
| `cycles_planned` | M | integer | 5 |
| `cycle_number` | M | 1–5 | `NA` on RECOVERY rows |
| `phase` | M | section 6 | |
| `unload_end_criterion` | M | `ZERO_FORCE`, `ZERO_EXTENSION` | |
| `time_in_cycle_s` | C (LOAD, UNLOAD, HOLD) | s | |
| `displacement_mm`, `gauge_length_mm`, `extension_pct` | C (LOAD, UNLOAD, HOLD) | mm, mm, % | `gauge_length_mm` (the original gauge length) is mandatory on every row |
| `cycle_peak_extension_pct` | C (LOAD, UNLOAD, HOLD) | % | Actual maximum of this cycle |
| `force_raw`, `force_raw_unit` | C (LOAD, UNLOAD, HOLD) | instrument unit | |
| `force_N_lab`, `line_tension_N_m_lab` | O | N, N/m | |
| `specimen_width_mm` | M | mm | |
| `recovery_elapsed_s` | C (RECOVERY) | s | 0, 60, 1800, 86400 |
| `residual_gauge_length_mm`, `residual_extension_pct` | C (RECOVERY) | mm, % | Section 6 |

### 11.5 `elastic_binding_raw_data_template.csv`

Raw material tests on the binding only. **Garment-specific calculations (body circumference, working extension, pre-tension) do not belong in this file** (section 9, `BAND_WORKING_EXTENSION`).

| Column | Req. | Unit / values | Meaning |
|---|---|---|---|
| `binding_construction` | M | text | e.g. 1x1 rib, knitted elastic, woven elastic; width; for finished bands, the seam type |
| `specimen_form` | M | `STRIP`, `LOOP`, `FINISHED_BAND` | |
| `length_basis` | M | `LENGTH`, `CIRCUMFERENCE` | Whether the length columns are a strip length or a loop circumference |
| `relaxed_length_mm` | M | mm | Specimen relaxed length or circumference, conditioned, before testing |
| `working_length_mm` | C (`BCYC`) | mm | The length or circumference the cycle is taken to (from the submitter's working extension); `NR` if none was supplied |
| `gauge_length_mm` | C (`STRIP`) | mm | |
| `specimen_width_mm` | M | mm | Band width |
| `loop_pin_diameter_mm` | C (`LOOP`, `FINISHED_BAND`) | mm | Diameter of the pins or rollers. Record the **total** force across both legs of the loop; do not halve it |
| `target_extension_pct`, `cycles_planned`, `cycle_number`, `phase`, `unload_end_criterion` | as 11.4 | | |
| `time_in_cycle_s`, `displacement_mm` | as 11.4 | s, mm | |
| `current_length_mm` | C (LOAD, UNLOAD, HOLD) | mm | Current length or circumference |
| `extension_pct` | C (LOAD, UNLOAD, HOLD) | % | = 100 × (current / relaxed − 1) |
| `cycle_peak_extension_pct`, `force_raw`, `force_raw_unit`, `force_N_lab` | as 11.4 | | |
| `recovery_elapsed_s` | C (RECOVERY) | s | 60, 1800, 86400 (0 if measured) |
| `residual_length_mm`, `residual_extension_pct` | C (RECOVERY) | mm, % | Against `relaxed_length_mm` |
| `conditioning_temperature_C`, `conditioning_relative_humidity_pct`, `conditioning_duration_h` | M | °C, %, h | Repeated here because bindings are often conditioned separately |
| `calibration_certificate_ref` | M | text | |
| `seam_or_edge_observation` | C (`FINISHED_BAND`) | text | Seam extension, stitch breakage, edge roll; `NA` for plain material |

### 11.6 `physical_raw_data_template.csv` (one row per reading)

| Column | Req. | Unit / values | Meaning |
|---|---|---|---|
| `property` | M | `AREAL_MASS`, `THICKNESS`, `COURSE_COUNT`, `WALE_COUNT`, `FRICTION_STATIC`, `FRICTION_KINETIC` | |
| `direction` | M | section 4 | `NA` except for friction (sliding direction) |
| `reading_index` | M | integer from 1 | |
| `reading_value`, `reading_unit` | M | see below | The raw reading |
| `secondary_value`, `secondary_unit` | M | see below | The paired raw quantity |
| `contact_surface` | C (friction) | text | Skin simulant name and grade |

| `property` | `reading_value` | `secondary_value` |
|---|---|---|
| `AREAL_MASS` | mass, g | specimen area, cm2 |
| `THICKNESS` | thickness, mm | presser-foot pressure, kPa (foot area in `observation_note`) |
| `COURSE_COUNT`, `WALE_COUNT` | count of courses or wales | length counted over, cm |
| `FRICTION_STATIC`, `FRICTION_KINETIC` | friction force, instrument unit | normal load, same unit |

### 11.7 `derived_measurements_template.csv`

| Column | Req. | Unit / values | Meaning |
|---|---|---|---|
| `derived_id` | M | ID | Section 3 |
| `quantity` | M | section 9 | |
| `direction` | M | section 4 | |
| `target_extension_pct` | C | % | For secant, line tension and cycle quantities |
| `cycle_number` | C | 1–5 | For cycle quantities |
| `recovery_elapsed_s` | C | s | For residual extension |
| `statistic` | M | section 9 | |
| `sample_count` | M | integer | Number of specimens contributing |
| `value`, `unit` | M | per quantity | `NA` for curve references |
| `specimen_ids`, `source_test_ids`, `source_raw_files` | M | `;`-separated lists | Raw sources |
| `curve_reference` | C (curves) | file name | Derived curve file |
| `calculation_method`, `software_name_version` | M | text | |
| `uncertainty_value`, `uncertainty_unit`, `uncertainty_basis` | M | per quantity | `NR` if not determined |
| `calculated_by`, `calculated_by_role`, `calculation_date_iso8601` | M | text, `LABORATORY` / `PROJECT`, date | |
| `data_origin` | M | section 10 | Origin of the underlying raw data |
| `reviewer`, `review_status`, `review_date_iso8601` | M | text, section 9, date | `NA`, `NOT_REVIEWED`, `NA` on creation |
| `note` | O | text | |

## 12. Compatibility with the project measurement schema (for the project team)

The returned data will later be converted into `FabricSpecimenRecord` JSON (`data/schemas/primary_fabric_measurement_schema.json`, parsed by `FabricMeasurementParser` in `cpp/physics/FabricMeasurementData.h`). **Neither was changed for this package.**

### 12.1 What maps directly

| Template field | Schema / parser field |
|---|---|
| `material_id` | `specimen_id` (a schema "specimen" is one material record; see G2) |
| `fabric_construction`, `knit_or_binding_type`, `composition_as_supplied` | `fabric_construction`, `weave_knit_type`, `fiber_composition` (fractions 0–1 from the percentages) |
| `AREAL_DENSITY`, `THICKNESS` (derived, `MEAN`) | `areal_density` (`g/m2`), `thickness` (`mm`) |
| `conditioning_*`, `conditioning_standard` | `environmental_conditions.temperature_C`, `relative_humidity_pct`, `standard` |
| `laboratory_name`, `laboratory_accreditation`, `operator`, `test_date_iso8601`, `instrument_id`, `calibration_certificate_ref`, `test_method` + edition | `provenance.laboratory_or_source`, `laboratory_accreditation`, `operator`, `measurement_date`, `instrument_details`, `calibration_certificate_ref`, `test_protocol_version` |
| `data_origin`, `audit_status`, `audit_reason`, `provenance_verified` | `provenance.data_origin`, `audit_status`, `audit_reason`, `provenance_verified` |
| Monotonic `TEN` rows per specimen | `tensile_measurements[].raw_curve[]` with `strain` = `extension_pct`/100, `force_N` from `force_raw` and its unit, `line_tension_N_m` = force / width |
| `gauge_length_mm`, `specimen_width_mm`, `crosshead_speed_mm_min` | `gauge_length`, `specimen_width`, `crosshead_speed` (quantities with units) |
| `INITIAL_TANGENT_MODULUS`; `SECANT_MODULUS` at 5% | `initial_tangent_modulus_N_m`; `secant_modulus_5pct_N_m` |

Force units: the parser converts `N`, `cN` and `gf`. **`kgf` is not among its units** (G10); convert it explicitly, keeping the raw value.

### 12.2 Schema gaps (recommendations for a future change, not made here)

| # | Gap | Effect | Recommendation |
|---|---|---|---|
| G1 | `direction` allows only `warp`, `weft`, `bias_45` | Course and wale cannot be stated. The solver's "warp" is pattern x (the girth direction, i.e. course for these garments), while the textile convention pairs warp with the lengthwise direction (wale). Mapping without a rule risks swapping them | Add `course`, `wale`, `biaxial`, with an explicit, documented mapping to the solver axes |
| G2 | One record per material; tensile entries carry no specimen ID | Replicate specimens cannot be told apart or traced to raw files | Add `specimen_id`, `test_id` and `raw_source_file` per tensile entry |
| G3 | Raw curve points hold only `strain`, `force_N`, `line_tension_N_m` | No time, displacement, sample index, original force unit or quality flag. The raw force is stored converted | Add these fields; keep the raw value and unit |
| G4 | No cycle number, load/unload phase, target or peak extension | Cyclic tests cannot be represented; loading and unloading would collapse into one curve | Add a cyclic-test structure with per-cycle loading and unloading curves |
| G5 | No recovery or residual-extension fields | Recovery, the basis of the proposed policy, cannot be stored | Add residual readings with elapsed times |
| G6 | No rate field beyond `crosshead_speed`, no data rate | Acceptable for the rate tests (speed distinguishes them); data rate is lost | Add `data_rate_Hz` |
| G7 | The parser infers `provenance_verified` = true when the field is absent, the origin is real, and `provenance_audit` lacks "UNVERIFIED" | A return without the field could be read as verified at the provenance step (`canClaimPhysicalValidation` still also requires `VERIFIED` and a certificate) | Treat an absent field as `false`. Until then, always write it explicitly (section 10) |
| G8 | No `ESTIMATED` origin; "simulated" is `SYNTHETIC_SIMULATED` | Estimated values have no category | Keep estimates out of measurement records (as now). If a category is wanted, add `ESTIMATED` and exclude it from every validation path |
| G9 | No stitch density, friction, thickness pressure, conditioning duration (in the struct but not parsed), uncertainty (in the struct, `uncertaintyPct`, but neither in the schema nor parsed), max force / elongation at break (in the struct but not parsed) | Recorded data would be dropped | Add to the schema and parser |
| G10 | Parser units do not include `kgf`, `%` strain, or `J/m2` | Must be converted before ingestion | Add or document conversions |
| G11 | No elastic-binding structure: specimen form, loop pins, relaxed / working circumference, seam observations | Binding data cannot be ingested | Add a binding record type, separate from fabric tensile data |
| G12 | No deviation log, reviewer, review or verification date, raw-file checksum | Audit trail held outside the record | Add to `provenance` |
| G13 | Only secant at 5%; no secant at 10–40%, no hysteresis area | Derived results beyond 5% dropped | Store derived quantities as a list (`quantity`, `value`, `unit`, statistic, sources) |
| G14 | The validator accepts only `schema_version` `1.0.0`; the schema lists `1.1.0` too | A 1.1.0 record fails validation | Align the two when the schema is next changed |

Until these are addressed, the CSV files are the primary record. Only the subset in 12.1 can be ingested; nothing in the CSVs may be discarded to fit the schema.

## 13. Validation scripts (proposal only)

Not included in this package. Useful later:

- a header and structure check (column names and order against the templates);
- a missing-value check (no empty cells, no `0` placeholders in identity fields);
- an ID consistency check (every raw `specimen_id` has a metadata row; IDs match the pattern);
- a cycle-completeness check (5 cycles, LOAD then UNLOAD, peaks against targets);
- a provenance check (`provenance_verified` = `false`, `audit_status` = `UNVERIFIED` on return).

These would be a small standalone script, not application code.
