# Boxer Briefs: Implementation and Validation

Status on 2026-11-12, on HEAD `b3732fc` plus the uncommitted working tree. Nothing is committed. The blunt-tipped hexagonal gusset experiment (2026-11-12) is in section 6: it was rejected, and the diamond remains the construction. The crotch-curve reshaping experiment (section 7) was stopped: no curve change reaches the gate. The left/right asymmetry audit and the controlled sizing study (section 8) found no construction defect: the asymmetry comes from the solver's processing order. The one sizing combination that passes the gate loads the crotch seams and was not adopted. A garment-scoped gusset-width control (section 9) separates the gusset width from the thigh ease. It removes the gusset overload, but no candidate reaches the gate in either solver order, so nothing was adopted. The waist, hip and waistband investigation (section 10) found the cause of the fit failure: the centre path is 5.5% short of the body's crotch length. A boxer-briefs-only centre waist extension, now the default, passes the fit gate (9.29%). The motion test that followed fails (section 10.6).

| Label | Status |
|---|---|
| Implemented | yes: trouser-style construction with a crotch gusset |
| Unit-tested | yes: pattern, sewing, topology, determinism, variations and invalid input all pass |
| Fit-tested | yes: every fit check passes; fitted stretch p95 9.29% (9.29–9.40% in both orders, mirrored meshes and a doubled fit) |
| Fit-approved | **yes**, under the general 10% gate, no waiver (2026-11-12, section 10). The margin is 0.6–0.7 points |
| Motion-tested | yes: 11 ZD_ECN clips, Accurate and Interactive (section 10.6); **the registered motion test fails**: stretch p95 21.6–28.0% in every Accurate clip, Spin penetrating fraction 3.6% |
| Strictly motion-validated | **no** |
| Visually reviewed | fitted state only (offline renders of the extension, section 10.4) |
| Physically calibrated | **no** |

`test_boxer_briefs_garment` is registered and **passes** (since 2026-11-12, section 10). `test_boxer_briefs_motion_cloth` is registered and **fails** on the motion stretch limit and, for Spin, the penetrating fraction. No limit was relaxed and no waiver was added.

## 1. The first construction and why it was replaced

The first construction was the briefs body (front, back, gusset, waistband) with a straight-topped leg tube sewn around each briefs leg opening, plus a hem band. It had 8 panels and 19 seams.

It passed construction:

- 19 matched seams;
- 3 open loops;
- no non-manifold edges;
- deterministic.

**It failed its own fit checks:**

- leg panels 25–33 mm off the thigh (p90);
- a flap at the front of the inner thigh at the hem, 60–90 mm off;
- fitted stretch p95 12–15%.

| Variant measured | Range | Outcome |
|---|---|---|
| Back rise ease | 0–0.20 | Rejected: the flap and stand-off remained |
| Thigh ease | 0–6% | Rejected |
| Leg taper power | 1–3 | Rejected |
| Side seam | 5–12 cm | Rejected |
| Leg rotation following the thigh | (a placement fix) | Helped the hem level only |

**Cause, geometric:** the briefs leg opening runs diagonally from the hip to the crotch. It is 0.72–0.78 m around the thigh root, against a horizontal thigh girth of about 0.6 m plus allowance. A straight-topped tube hung from it cannot have the thigh's girth at every height, and below the front crotch its columns hang from points in front of the thighs.

The construction is kept as a **comparison baseline only**:

- `BoxerBriefsTubePatternGenerator.h`, `BoxerBriefsTubeGarments.h`;
- the diagnostic `diagnostic_boxer_briefs_tube` (built, not a CTest test; its fit checks fail);
- images `images/garment_library/boxer_briefs_tube_superseded_*.jpg`.

## 2. Construction (active)

Source: `cpp/pattern/BoxerBriefsPatternGenerator.h`, `cpp/fitting/BoxerBriefsGarments.h`.

**Reused from the trouser block:**

- `TrouserGarments::block`: body-measured width profiles, rise, inseam rule;
- the leg-panel frame and its edge construction (`TrouserPatternGenerator`: waist, centre front or back, crotch curve, inseam, hem, outseam; right panels mirrored);
- the waistband;
- the placement, through **`TrouserGarments::arrangements`**. It was extracted unchanged from `TrouserGarments::build`: the jeans, shorts and boxer shorts builds are bit-identical before and after (fingerprints `04db991ff4072682`, `22c24e1fcb6feab2`, `bcd8dbe822ed2361`).

**New:**

- the gusset cut and the diamond gusset;
- the hem bands;
- the boxer-brief `TrouserStyle`.

| Panel | Purpose |
|---|---|
| 0–3 Front left, front right, back left, back right | Waist to hem, continuous through the seat and down the leg. The crotch corner is cut off by a straight **gusset edge**, from the crotch curve (`frontCut` 5 cm / `backCut` 6 cm of arc before the crotch point) to the inseam (`inseamCut` 5 cm below it) |
| 4 Gusset | A diamond between the legs: front tip, back tip and two side corners. Centre length = (front cut + back cut) × `gussetLengthScale` (1.15) = 12.6 cm. Its four sides are exactly the four panels' gusset edges (8.0 cm front, 7.5 cm back), so its side corners (8.9 cm apart) sit where the inseams start |
| 5 Waistband | The trouser waistband: four lower segments, closure at centre front |
| 6, 7 Hem bands | Lower edge = the leg's front and back hem widths; closure at the outseam; 2 cm |

The block has **23 seams**:

- centre front, front crotch, centre back, back crotch;
- 2 inseams and 2 outseams;
- the 4 gusset sides;
- 4 waist seams and the waistband closure;
- per leg: hem band to front hem, to back hem, and its closure.

Seam lengths are compatible by construction:

- the inseams have identical front and back shapes, and both lose the same cut;
- the crotch curves are mirror pairs with the same cut;
- the gusset sides equal the panels' straight cut edges;
- the band segments equal their edges.

**Placement:**

- The leg panels use the trouser arrangements unchanged; a leg mapping covers its whole pattern frame, so the cut corner is simply not used.
- The gusset is placed from its corners, which are the leg panels' own placed cut points, bowed 1.2 cm below the crotch point.
- The hem bands continue their panels below the hem.

**Sizing on the SMPL body:**

| Dimension | Value |
|---|---|
| Waist | 1.077 m (waist ease 4%) |
| Rise | 0.211 m |
| Side length | 0.341 m |
| Hip ease | 8% |
| Crotch room (crotch point below the body's) | 5 cm |
| Centre waist extension (front / back, beyond the trouser 3 cm back raise) | 1.5 / 2.5 cm (since 2026-11-12, section 10) |
| Hem | 13 cm below the crotch; girth 0.575 m (leg girth × 1.04 + allowance) |
| Thigh ease | 4% |
| Mesh | 1,122 particles |

**Configurable** (`BoxerBriefsStyle`):

- the full `TrouserStyle` (ease, rise, crotch room, inseam, front share, back-leg offset, centre-back raise, waistband);
- `frontCut`, `backCut`, `inseamCut`, `gussetLengthScale`;
- `gussetDrop`, `hemBandHeight`, `bandOnBody`.

One body only: **no grading has been demonstrated.**

**Fabric:** the estimated `CottonJersey` preset, isotropic, unchanged (0.16 kg/m², 1500 N/m, bending 4e-6 N·m). The decision and the stiffness-insensitivity measurement are in BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 4. The stand-off and flap of the first construction were geometric: the reconstruction fixed them with the same fabric. Directional stretch is not implemented and was not needed to explain anything here.

**Fit:**

- the waistband top is an elastic band, bound on the body at the cloth offset (as the briefs);
- the trouser fitting pose;
- one post-collision seam pass;
- body friction reference off (not evaluated).

## 3. Tests

**`test_boxer_briefs_garment`** (CTest), at the defaults and at five variants (longer leg, shorter leg, wider gusset, longer gusset, looser leg). All construction checks pass:

- 8 panels, counter-clockwise, with 0 self-intersections;
- 23 seams, 1:1 samples, seam lengths equal within 1 mm;
- minimum triangle angle 26.1° (variants 24–27°);
- after merging sewn vertices: 0 non-manifold edges, open boundary only on the waistband top and the two hem-band edges, **exactly 3 loops**;
- deterministic: fingerprint `c47af73500963583`, identical on rebuild;
- `validate()` rejects an empty block and a cut that cannot form a gusset;
- parameters reach the pattern.

**Fit at the defaults** (trouser fitting pose): 420 steps, seam gap 0.07 mm, **0 of 1,070 particles inside the body**, fitted stretch p95 **11.5%**.

| Panel | Fitted stretch p95 | Body distance median / p90 / max |
|---|---|---|
| Front left | 11.2% | 8.1 / 19.5 / 36.1 mm |
| Front right | 8.6% | 10.4 / 23.7 / 41.8 mm |
| Back left | 11.8% | 8.0 / 23.7 / 40.5 mm |
| Back right | 11.9% | 8.0 / 18.1 / 31.0 mm |
| Gusset | 10.4% | 8.0 / 13.5 / 19.1 mm (in contact; cloth offset 8 mm) |
| Waistband | 13.2% | 8.0 / 13.8 / 19.2 mm (on the body) |
| Hem band left | 7.2% | 9.3 / 19.3 / 27.4 mm |
| Hem band right | 14.2% | 8.6 / 18.9 / 29.9 mm |

- **Hem:** level within 3.7 cm (y 0.615–0.652).
- **Waistband:** at the pattern waist plus its height.
- **Worst point:** 41.8 mm, at the front of the right groin (y 0.85–0.90).

| Measurement | First construction | Reconstruction | Criterion |
|---|---|---|---|
| Leg stand-off p90 | 25–33 mm | **23.7 mm** | < 30 mm: met |
| Hem-region stand-off p90 (the flap) | 43–60 mm (flap 60–90 mm) | **19.3 mm** | < 30 mm: met |
| Fitted stretch p95 | 12–15% | **11.5%** | < 10%: **not met** |

**Where the remaining stretch is:** along the crotch seams and at the gusset's two tips (where three seams meet), the front panels' lower centre edge, and the back panels near the gusset corner. The panel interiors are mostly unstretched.

Measured reconstruction variants (fitted p95; the run that passed every other check is marked):

| Variant | Fitted p95 |
|---|---|
| Initial (crotch room 2 cm, gusset 1.0) | 16.5% (gusset 34%) |
| Crotch room 3.5 / 5 cm | 14.0% / 13.1% |
| Gusset 1.15 (with 5 cm room) | 11.9% (gusset 10.1%) |
| + waist ease 4% (**chosen**) | 11.5% |
| + thigh ease 6% | 11.3% (gusset 18%, band 11%) |
| + hip ease 10% | 11.9% |
| Thigh / opening ease 10% (2 cm room) | 13.5%, hem stand-off 31 mm (fails the hem criterion) |
| Smaller gusset (cuts 3.5 / 4.5 cm) | 12.1% |
| Unequal cuts (4 / 8 cm) | 12.7% |

The remaining 1.5 points were attributed to the three-seam junctions of the diamond's tips, and a blunt-tipped hexagon was proposed. It was tried on 2026-11-12 and made the tip strain worse (section 6).

**Regression:**

- `test_briefs_garment`: fingerprint `e6f4518c261e93ce`, unchanged; passes.
- `test_trouser_garments`: the three trouser fingerprints are unchanged; passes.
- The full suite was not re-run after these changes. The last full run (96/96, POST_MERGE_BASELINE_2026-11-11.md) predates them.

## 4. Motion

**Tested on 2026-11-12, after the fit passed: the registered motion test fails** (section 10.6).

- `test_boxer_briefs_motion_cloth` (`test_new_garment_motion_cloth boxer_briefs`) gates all 11 ZD_ECN clips at Accurate under the unchanged limits, with no waivers.
- Every clip exceeds the 20% stretch limit (21.6–28.0%), and Spin also exceeds the penetrating fraction (3.6%).
- Seam gaps, penetration depth and finiteness are within the limits.

**Comparison with the boxer shorts.** The boxer shorts are a looser woven garment, and their only known limitation is Dance mandiya at 22.8%. Their known limitation is a different kind of failure, so this result does not show the gusset topology to be better or worse in motion.

## 5. Integration, persistence, visual review

- **Desktop:**
  - `GarmentKind::BoxerBriefs` (appended last; existing enum values unchanged);
  - a Garment tab radio button;
  - construction tree "Boxer briefs (8 panels, crotch gusset, leg panels, hem bands, cotton jersey)";
  - the trouser fitting pose and cotton jersey;
  - `--garment boxer_briefs`.
  - The desktop run fits in 420 steps, seam gap 0.065 mm, 0 of 1,070 particles inside the body.
  - The briefs stay separately selectable and unchanged.
- **Persistence: none.** Single garments are not persisted (GARMENT_LIBRARY_ARCHITECTURE.md).
- **Visual review:** fitted state only, from the desktop app (`--garment boxer_briefs --wait-fit --view3d --collapse-studio --camera front|back|left|right --frame 0.80 1.0`). Images: `images/garment_library/boxer_briefs_{front,back,left,right}.jpg`, in `manifest.csv`.
  - Acceptable: a clean boxer-brief silhouette front and back; straight outseams; waistband and hem bands flat; no inner-thigh flap; no fold under the seat (both were visible in the superseded construction's images).
  - Visible: slight ease at the hem, and a small fold at the front of the crotch.
  - Not reviewed: the inner thigh close up, from below, and any motion frame.

## 6. Blunt-tipped hexagonal gusset experiment (2026-11-12)

**Result: rejected.** Every hexagon variant measured worse than the diamond. The tip-junction stretch, which the hexagon was meant to reduce, more than doubled. The diamond stays the default (`gussetTipWidth = 0`, fingerprint `c47af73500963583`, unchanged) and the fit gate is still not met. Motion was not started.

**Hypothesis tested:** the remaining stretch concentrates at the diamond's two sharp tips, where the crotch seam ends and three panels meet. Blunt ends would spread that junction over a short straight edge.

### 6.1 Geometry and seam topology

- **Panels: unchanged outline.** Each leg panel's straight gusset cut Pc → Pi is split at Pt, half the tip width from Pc. Pc → Pt ("Front/Back Gusset End Seam", edge 432) is sewn to half of a gusset end; Pt → Pi (edge 431) to a gusset side.
- **Gusset: a hexagon** with the diamond's side corners kept, so the gusset width (8.9 cm) and the inseam start points are unchanged. Each end is a straight edge of width `gussetTipWidth`, split at its middle where the crotch seam meets it, so each end is two collinear sewn edges (451–454).
- **Seam lengths match by construction:** end half = t = Pc → Pt; side = e − t = Pt → Pi.
- **The centre length follows:** cF² = (eF − t)² − (W − t)², likewise cB; length = cF + cB. That makes it shorter than the diamond's: 11.6 / 11.0 / 10.4 cm at 2 / 3 / 4 cm tips, against 12.6 cm.
- **27 seams** (23 plus the four end-half seams).
- **First parametrisation, rejected before fitting:** keeping the centre length fixed. With fixed panel cuts, the perimeter is fixed, so it narrows the gusset (8.9 → 6.6 cm at a 2 cm tip) and cannot close at 3–4 cm. That shape was nevertheless measured below, by raising `gussetLengthScale`.
- **Parameter:** `BoxerBriefsStyle::gussetTipWidth`, default 0. `validate()` rejects:
  - negative or non-finite values;
  - widths between 0 and 1 cm (degenerate end seams);
  - widths above half the gusset width.
- **Placement:** each half of the hexagon is three triangles, barycentric between the panels' placed points (Pc, Pt, Pi), bowed under the crotch as the diamond. The diamond's placement code is unchanged.

**Construction checks** (`test_boxer_briefs_garment`, variants `blunt_tips_2cm/3cm/4cm`), all pass:

- 27 seams matched within 1 mm;
- 0 self-intersections;
- 0 unintended openings, 0 non-manifold edges, exactly 3 loops;
- minimum triangle angle 19.1° / 25.2° / 27.5°;
- deterministic.

### 6.2 Controlled comparison

Everything else is identical: body, block, fabric, fitting pose, fit settings and metrics. "Junction" is the edge stretch within 25 mm of the junction particle, a diagnostic added in this round. It counts only 4–15 edges, so treat it as indicative.

| Variant | Gusset L × W (cm) | Fitted p95 | Max | Gusset p95 | Front tip | Back tip | Crotch seams p95 | Front panels | Back panels |
|---|---|---|---|---|---|---|---|---|---|
| **Diamond (baseline)** | 12.6 × 8.9 | **11.54%** | 36.1% | 10.4% | 14.1% | 18.6% | 18.1% | 11.2 / 8.6% | 11.8 / 11.9% |
| Hexagon 2 cm, corners kept | 11.6 × 8.9 | 11.92% | 38.9% | 21.1% | 38.9% | 34.5% | 30.6% | 11.5 / 7.9% | 12.7 / 11.9% |
| Hexagon 3 cm, corners kept | 11.0 × 8.9 | 11.72% | 41.0% | 12.5% | 34.5% | 6.8% | 34.5% | 12.0 / 9.0% | 12.2 / 12.0% |
| Hexagon 4 cm, corners kept | 10.4 × 8.9 | 11.68% | 43.7% | 13.2% | 36.0% | 0.0% | 38.7% | 12.2 / 8.9% | 11.1 / 11.3% |
| Hexagon 2 cm, length kept (scale 1.25) | 12.5 × 7.1 | 12.57% | 44.4% | 21.2% | 30.0% | 13.9% | 30.0% | 11.5 / 8.5% | 13.0 / 12.0% |
| Hexagon 2 cm, scale 1.30 | 12.9 × 5.9 | 13.36% | 38.7% | 28.0% | 37.7% | 27.2% | 30.7% | 13.8 / 8.5% | 12.9 / 12.7% |
| *Control:* diamond shortened to 11.6 cm (scale 1.0587) | 11.6 × 10.2 | 11.16% | 37.8% | 10.8% | 29.3% | 24.5% | 24.9% | 11.3 / 8.7% | 12.2 / 11.8% |

| Variant | Leg p90 / worst stand-off | Hem p90 | Seam gap | Inside body | Hem level |
|---|---|---|---|---|---|
| Diamond | 23.7 / 41.8 mm | 19.3 mm | 0.07 mm | 0 / 1070 | 3.7 cm |
| Hexagon 2 cm | 22.6 / 40.0 mm | 20.3 mm | 0.14 mm | 0 / 1079 | 3.7 cm |
| Hexagon 3 cm | 24.5 / 40.8 mm | 20.2 mm | 0.18 mm | 0 / 1075 | 3.8 cm |
| Hexagon 4 cm | 23.8 / 40.8 mm | 20.8 mm | 0.11 mm | 0 / 1072 | 3.5 cm |
| Hexagon 2 cm, scale 1.25 | 22.3 / 39.3 mm | 19.0 mm | 0.20 mm | 0 / 1079 | 3.7 cm |
| Hexagon 2 cm, scale 1.30 | 26.1 / 44.1 mm | 21.0 mm | 0.37 mm | 0 / 1077 | 3.9 cm |
| Diamond scale 1.0587 | 23.9 / 40.7 mm | 19.6 mm | 0.07 mm | 0 / 1072 | 3.6 cm |

### 6.3 Findings

- **The hexagon does not reduce tip strain.** The front-tip junction goes from 14% (diamond) to 30–39% for every hexagon, and the crotch-seam stretch from 18% to 30–39%.
- **The gusset's length does not explain the effect.**
  - The control diamond at the hexagon's 11.6 cm length has a front tip of 29%, between the two.
  - The hexagon with the length restored (scale 1.25) is narrower and worse overall (12.6%).
- The diamond's tip strain therefore rises when the gusset is shortened, and **further** when the tip is made blunt.
- **Why the blunt end strains more is not established.** One possible reason: the straight end edge cannot follow the crotch's front-to-back curvature where the crotch seam meets it. It is a hypothesis, not tested.
- **The global p95 is barely affected by tip shape** (11.5–11.9% for tips at a constant width). The tips hold only a few dozen edges; the 95th percentile is set by the wider band of 10–13% stretch along the crotch seams and in the front and back panels near the gusset. This was in the measurements of section 3, but the tip hypothesis did not account for it.
- **The shortened, wider diamond (control) reached 11.16%,** the lowest fitted p95 measured on this construction. It still fails the 10% gate. It came from a control run, not a search, and was not adopted.
- **Fitting, coverage and seam quality were not damaged by any variant:** seams closed, nothing inside the body, stand-off and hem within the existing criteria. The hexagon was rejected on stretch alone.

**Status of the hexagon:** implemented (behind `gussetTipWidth`, default off), unit-tested (construction), fit-tested (fails, worse than the diamond). Not fit-approved, not motion-tested. No visual review: the desktop app builds only the default style, and no launch option was added for a rejected variant.

## 7. Crotch-curve reshaping experiment (2026-11-12, later)

**Result: stopped; the gate cannot be reached this way.** No crotch-curve change moved the fitted p95 by more than 0.2 points. The over-limit edges that set the 95th percentile lie mostly outside the crotch region. The diamond gusset (12.6 × 8.9 cm) and the default curves stay. The shorter, wider diamond of section 6 stays a diagnostic comparison only.

**What was varied:** the front and back crotch-curve depths, one at a time.

- **Parameters:** `BoxerBriefsStyle::crotchCurveHeightFront` and `crotchCurveHeightBack`, default 0.08 / 0.10 m. These are the `TrouserBlock` defaults, so the default build is unchanged (fingerprint `c47af73500963583`).
- **Where they are set:** on this garment's block only. `TrouserPatternGenerator` and `TrouserGarments` are not changed. The shared placement reads the depth through `innerWidth`, so the pattern and its placement stay consistent.
- **The gusset follows by construction:**
  - the cuts stay 5 / 6 cm of crotch-curve arc, and the inseam cut 5 cm;
  - the gusset edge lengths change with the curve;
  - the diamond is recomputed from them, at the same length (12.6 cm);
  - topology is unchanged (23 seams), and seams match within 1 mm.
- **Everything else identical:** body, fabric, fitting pose, solver, fit settings, metrics.

**Regional diagnostics added** (`test_boxer_briefs_garment`, not gated):

- front and back leg-panel edges within 50 mm of the gusset or the crotch seams;
- the count of edges above 10%, garment-wide and in those regions.

Junction values (25 mm windows, 6–15 edges) remain **indicative only**.

| Variant | Gusset W | Fitted p95 | Max | Gusset | Crotch seams | Front panels near crotch | Back panels near crotch | Edges > 10% (adjacent) | Front tip* | Back tip* |
|---|---|---|---|---|---|---|---|---|---|---|
| **Baseline** (front 8 / back 10 cm) | 8.9 cm | **11.54%** | 36.1% | 10.4% | 18.1% | 12.5% | 16.9% | 193 (39) | 14% | 19% |
| Front 6 cm | 8.3 cm | 11.63% | 41.2% | 25.4% | 27.9% | 17.8% | 17.9% | 198 (46) | 19% | 32% |
| Front 10 cm | 9.3 cm | 11.66% | 36.1% | 9.7% | 21.4% | 12.7% | 17.4% | 186 (46) | 14% | 23% |
| Back 8 cm | 8.4 cm | 11.38% | 38.2% | 17.0% | 19.1% | 11.9% | 17.4% | 184 (41) | 10% | 33% |
| Back 12 cm | 9.2 cm | 11.74% | 35.0% | 10.1% | 22.0% | 17.0% | 17.2% | 190 (40) | 11% | 17% |

\* indicative, low sample.

| Variant | Panels FL / FR / BL / BR p95 | Leg p90 / worst | Hem p90 | Seam gap | Inside body | Hem level |
|---|---|---|---|---|---|---|
| Baseline | 11.2 / 8.6 / 11.8 / 11.9% | 23.7 / 41.8 mm | 19.3 mm | 0.07 mm | 0 | 3.7 cm |
| Front 6 cm | 12.5 / 9.4 / 12.0 / 11.4% | 23.5 / 40.5 mm | 20.1 mm | 0.14 mm | 0 | 4.1 cm |
| Front 10 cm | 10.8 / 8.7 / 12.5 / 11.5% | 21.8 / 38.4 mm | 19.0 mm | 0.09 mm | 0 | 3.7 cm |
| Back 8 cm | 12.0 / 8.5 / 11.7 / 11.6% | 24.8 / 40.7 mm | 19.6 mm | 0.67 mm | 0 | 3.8 cm |
| Back 12 cm | 12.0 / 8.7 / 12.8 / 11.7% | 24.4 / 40.6 mm | 19.4 mm | 0.07 mm | 0 | 3.9 cm |

All variants keep the other fit properties (stand-off, hem, seams, penetration, gusset contact, waistband).

**Not adopted:**

- **Back 8 cm** has the lowest p95 (11.38%), but its back-tip junction and gusset stretch roughly double (17% gusset against 10%). It improves the overall number by moving stretch into the gusset.
- **Front 10 cm** lowers the stand-off (21.8 / 38.4 mm) and keeps local strain near the baseline, but its p95 is slightly higher.

**Why the crotch curve cannot reach 10%:** where the over-limit edges of the baseline fit are (edge dump, 192 of 2,847 edges above 10%; the gate needs at most about 142, i.e. 5%):

| Region | Edges > 10% |
|---|---|
| Leg panels, crotch band (y 0.74–0.85 m) | 54 |
| Gusset | 3 |
| Leg panels, thigh below the crotch (y < 0.74 m), mostly around the girth | 52 |
| Leg panels, hip and waist (y > 0.85 m) | 45 |
| Waistband | 21 |
| Hem bands | 17 |

- Even removing every over-limit edge in the crotch region (57) would only just reach the gate.
- The crotch-curve variants changed that count by at most ±9.
- The stretch above the limit is spread over the thigh girth, the waist and hip, the waistband and the right hem band. These are body-sizing (ease) regions, not crotch shaping.
- Ease was explored in section 3: thigh ease 6% gave 11.3% but raised the gusset to 18%.

## 8. Left/right asymmetry audit and controlled sizing (2026-11-12)

**Result:**

- The left/right hem-band asymmetry is **not a construction or placement defect.** It is caused by the solver's processing order (section 8.1). Nothing was fixed, because nothing in the garment code is wrong.
- No sizing setting changed on its own passes the 10% gate.
- One limited combination (waist ease 8% with hem ease 8%) brings the fitted p95 under 10%, but it moves the stretch into the crotch seams. It is **not adopted** (section 8.3).
- The defaults are unchanged. The fit test still fails at 11.5%, and motion was not started.

### 8.1 Asymmetry audit

**Diagnostics added** to `test_boxer_briefs_garment` (command-line keys only; the registered test uses none, and its output and fingerprint `c47af73500963583` are unchanged):

- `mirrorAudit=1`: matches each left vertex to the right vertex at the mirrored pattern position, and each left edge to the right edge between the matched vertices. It never compares unrelated indices. For each pair it compares:
  - rest length;
  - placed and fitted stretch, by pattern row;
  - placement and fitted positions, mirrored;
  - body distance, and the body's own asymmetry at the fitted points (distance at p minus distance at the mirrored point).

  It also reports triangle orientation against the body normal, the hem-band edge lengths, and exact leg cross-sections of the body in the bind and the fitting pose.
- `swapSides=1`: mirrors the placed garment across x = 0 before the fit, so each pattern side sits on the other leg.
- `symMesh=1`: meshes the right leg panels and the right hem band as exact mirror copies of the left ones.
- `reverseOrder=1`: numbers the vertices and triangles in reverse, so the solver processes them in the reverse order. The geometry is identical.
- `fitSteps=N`: runs a longer fit.

| Candidate cause | Measurement | Finding |
|---|---|---|
| 1. Pattern geometry | Rest lengths of mirrored edges | Identical (difference ≤ 1.3e-7 m); hem bands identical, 113 of 113 edges |
| 2. Mirroring, orientation | Triangles facing the body, placed / fitted | 0 on every panel except 2 of 414 placed back-panel triangles per side (0 fitted) |
| 3. Placement transforms | Mirrored placed positions | **0.00 mm** difference for every matched vertex |
| 4. Avatar | Exact leg sections (`L.crotchY` − 0.17 to − 0.02 m) | Right leg girth larger by 0.2–1.7 mm (≤ 0.3%), bind and fitting pose; leg centres within 4 mm. At the garment, body distance asymmetry mean ≤ 1.3 mm (5th–95th percentile ±4–5 mm). `TrouserGarments::block` sizes both legs from `L.leftLeg`; at ≤ 1.7 mm this does not matter |
| 5. Seams, hem attachment | Seam pairing, hem lengths | Seam pairing is chosen from placed distance (consistent on both sides). Both hem bands: lower edge rest 0.5753 m, fitted 0.5801 / 0.5800 m (+0.8%) |
| 6. Material direction | Fabric preset | Isotropic: no direction to differ |
| 7. Initialisation, numerics | Swap, mirrored mesh, reversed order, longer fit | **The cause** (below) |
| 8. Aggregation, indexing | Panel assignment of constraints, mirrored correspondence | Consistent; the per-panel values reproduce from the mirrored correspondence |

**Discretisation (found, not the cause).** `SewnGarmentBuilder` anchors each panel's interior lattice at its pattern box corner, so a mirrored panel gets a different interior mesh. The boundary samples are symmetric. Only 60 of 200 front-panel and 68 of 242 back-panel vertices have a mirror partner (front 338 / 330 triangles). This is shared builder behaviour, affecting every garment with mirrored panels. It was not changed.

Hem-band fitted stretch p95, left / right (overall fitted p95):

| Run (identical geometry unless stated) | Left band | Right band | Overall p95 |
|---|---|---|---|
| Default (registered) | 7.2% | **14.2%** | 11.54% |
| Fit 400 / 630 / 840 / 1680 steps | 7.2–8.0% | 13.9–14.2% | 11.37–11.55% |
| Garment swapped onto the other legs (`swapSides`), 420 / 840 steps | 6.1 / 6.4% | 8.8 / **14.0%** | 11.17 / 11.59% |
| Right panels meshed as mirror copies (`symMesh`), 420 / 840 steps | 5.8 / 7.7% | 10.6 / 11.6% | 11.44 / 11.95% |
| `symMesh` + `swapSides` | 7.2% | 9.4% | 12.01% |
| Reversed processing order (`reverseOrder`) | **11.3%** | 9.6% | 10.82% |
| `symMesh` + `reverseOrder`, 840 steps | **9.5%** | 7.4% | 11.54% |

**Conclusions:**

- **The fitted state is stationary.** p95 stays within 11.4–11.6% from 400 to 1,680 steps. It never meets the speed convergence criterion (`converged=0`), but it is not still settling.
- **The asymmetry follows the processing order, not the body side.**
  - It follows the pattern side when the garment is swapped onto the other legs.
  - It persists with mirror-identical meshes.
  - It reverses when the processing order is reversed.
- The cause is the solver's Gauss-Seidel order bias. The fitted state is over-constrained: seams, the elastic band, body contact and edge lengths cannot all be met. The residual stretch collects on the side processed later.
- **Classification: fitting / numerical.** It is not the pattern, not the placement and not the avatar. The solver was not changed: the brief forbids changing global solver defaults without strong evidence, and a fix would affect every garment.
- **Consequence for the measurements:** equivalent formulations (same pattern, body and settings) give a fitted p95 of **10.8–12.0%**. Differences below about 0.5 points between candidates are not meaningful. Every sizing candidate below was therefore run in both orders. **The gate is evaluated on the default order only**, as registered.

### 8.2 Controlled sizing, one variable at a time

Body, fabric, pose, solver, gusset (12.6 cm diamond, cuts 5 / 6 / 5 cm), crotch curves and the gate are unchanged. Each run is in the default (D) and reversed (R) processing order. The default sizing is thigh ease 4%, hip 8%, waist 4% and hem (opening) 4%.

**Columns:**

- Panels are front left / front right / back left / back right.
- Crotch is the crotch-seam p95; near F / B is the front and back panels within 50 mm of the gusset or crotch seams.
- Tip* is the front-tip junction: indicative, low sample.
- Stand-off is leg p90 / worst, then hem p90.
- Regions are over-10% edge counts: crotch band / gusset / thigh (around the girth) / hip and waist / waistband / hem left / hem right.

| Variant | Order | p95 | Max | > 10% | Panels | Hem L / R | Band | Gusset | Crotch | Near F / B | Tip* | Stand-off (mm) | Regions |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| **Baseline** | D | **11.54** | 36.1 | 193 | 11.2/8.6/11.8/11.9 | 7.2/14.2 | 13.2 | 10.4 | 18.1 | 12.5/16.9 | 14 | 23.7/41.8, 19.3 | 56/3/51(35)/45/21/5/12 |
| | R | 10.82 | 36.3 | 177 | 11.3/7.6/12.0/10.5 | 11.3/9.6 | 14.1 | 10.8 | 17.8 | 12.4/17.4 | 8 | 23.1/40.9, 20.6 | 56/3/52(40)/32/22/7/5 |
| Thigh 2% | D | 12.17 | 45.0 | 200 | 10.9/9.5/14.2/13.5 | 9.3/13.7 | 13.2 | 11.4 | 23.8 | 13.9/20.0 | 15 | 22.2/39.5, 19.0 | 66/6/40(31)/52/22/6/8 |
| | R | 11.17 | 35.5 | 178 | | 6.0/7.4 | 13.9 | 11.2 | 28.1 | | | 23.6/37.7, 16.0 | |
| Thigh 6% | D | 11.32 | 32.7 | 183 | 12.6/9.1/11.5/10.6 | 11.1/9.1 | 10.9 | **18.0** | 25.3 | 19.3/14.9 | 29 | 24.7/41.9, 19.5 | 63/9/44(34)/39/15/7/6 |
| | R | 10.11 | 33.3 | 146 | | 3.2/3.7 | 13.1 | 16.2 | 25.0 | | | 22.9/39.7, 17.2 | |
| Thigh 8% | D | 10.66 | 31.4 | 163 | 10.7/9.2/11.3/10.1 | 9.7/3.4 | 12.2 | **26.2** | 26.2 | 16.1/17.9 | 28 | 28.3/46.7, 23.9 | 50/9/43(32)/37/15/6/3 |
| | R | 10.56 | 32.4 | 160 | | 9.2/8.8 | 13.5 | 18.7 | 28.5 | | | 24.0/42.0, 21.0 | |
| Hip 6% | D | 11.33 | 46.6 | 176 | 11.1/8.1/12.6/11.0 | 5.2/14.3 | 11.6 | 13.9 | 30.5 | 10.8/17.7 | 32 | 24.0/40.0, 19.5 | 60/4/42(30)/40/19/3/8 |
| | R | 11.18 | 44.5 | 181 | | 10.6/13.8 | 13.9 | 10.4 | 19.5 | | | 23.6/38.6, 20.0 | |
| Hip 10% | D | 11.87 | 42.4 | 193 | 12.4/9.2/12.7/11.0 | 10.3/7.9 | 13.2 | 12.2 | 24.1 | 16.7/18.9 | 13 | 23.3/40.3, 18.4 | 64/4/43(28)/46/24/8/4 |
| | R | 11.61 | 47.1 | 205 | | 3.9/2.5 | 12.4 | 22.7 | 37.3 | | | 24.4/40.0, 19.1 | |
| Waist 2% | D | 11.72 | 39.3 | 190 | 11.1/9.3/13.4/12.1 | 4.4/15.1 | 11.9 | 11.4 | 18.1 | 12.3/17.6 | 31 | 23.9/41.6, 19.8 | 59/4/48(33)/49/18/2/10 |
| | R | 11.32 | 36.9 | 179 | | 5.2/11.9 | 14.0 | 9.2 | 15.8 | | | 23.2/40.7, 20.6 | |
| Waist 6% | D | 11.11 | 31.7 | 181 | 11.2/9.2/12.0/11.0 | 9.5/13.3 | 9.7 | 11.7 | 21.5 | 14.3/17.4 | 29 | 24.5/41.6, 18.9 | 59/4/56(38)/35/10/6/11 |
| | R | 10.98 | 31.9 | 164 | | 9.5/7.1 | 11.6 | 11.2 | 20.0 | | | 23.4/39.6, 19.7 | |
| Waist 8% | D | 10.70 | 29.2 | 161 | 11.7/8.6/11.3/10.3 | 7.7/11.6 | 9.1 | 12.4 | 23.2 | 15.4/17.9 | 27 | 24.8/41.7, 19.8 | 54/4/54(35)/28/8/5/8 |
| | R | 9.90 | 32.1 | 141 | | 10.1/7.0 | 10.0 | 11.7 | 23.8 | | | 23.2/39.1, 19.7 | |
| Waist 10% | D | 10.51 | 28.6 | 160 | 12.2/8.6/12.2/9.7 | 6.0/8.6 | 8.0 | 14.6 | 24.9 | 15.8/20.9 | 25 | 24.2/41.1, 20.3 | 51/4/54(35)/34/8/3/6 |
| | R | 10.05 | 28.1 | 150 | | 10.1/6.7 | 8.4 | 12.0 | 26.3 | | | 24.5/38.6, 19.5 | |
| Hem 2% | D | 12.24 | 37.6 | 210 | 12.6/9.3/12.4/12.9 | 13.2/11.5 | 13.2 | 11.2 | 16.1 | 12.5/16.1 | 19 | 23.7/40.2, 18.0 | 55/4/61(41)/53/23/7/7 |
| | R | 12.13 | 36.8 | 208 | | 12.1/9.5 | 14.1 | 14.1 | 19.3 | | | 21.4/39.1, 18.0 | |
| Hem 6% | D | 10.97 | 33.4 | 170 | 11.4/8.4/12.1/10.1 | 8.9/8.4 | 12.3 | 14.7 | 21.6 | 14.5/17.4 | 33 | 27.9/45.3, 22.4 | 49/3/47(35)/39/20/6/6 |
| | R | 10.39 | 29.6 | 156 | | 10.1/1.6 | 13.9 | 10.3 | 17.6 | | | 26.3/41.2, 20.4 | |
| Hem 8% | D | 10.48 | 36.0 | 161 | 10.8/7.8/11.5/10.4 | 7.9/1.1 | 12.0 | 10.7 | 23.1 | 14.6/16.6 | 36 | 27.1/45.1, 23.5 | 60/3/33(23)/40/19/6/0 |
| | R | 10.78 | 33.0 | 170 | | 11.1/1.5 | 14.4 | 14.2 | 24.9 | | | 28.8/47.5, 26.1 | |

All of these keep the other fit properties:

- seam gap ≤ 0.35 mm;
- 0 particles inside the body;
- waistband attachments 3 mm above the target;
- gusset in contact;
- hem level 3.5–4.2 cm.

Every one fails the gate in the default order.

**Why thigh ease moved the load into the gusset** (the 6% setting was rerun deliberately to investigate this):

- The leg width at the inseam cut point grows with thigh ease.
- That changes the panels' straight gusset edges.
- The diamond, recomputed from them at the same 12.6 cm length, **narrows**: 8.9 cm at 4%, 7.9 cm at 6%, 6.9 cm at 8%.
- The narrower gusset is stretched across the crotch: gusset p95 10% at 4%, 18% at 6%, 26% at 8%.
- Thigh ease is therefore coupled to the gusset width in this construction. It cannot be raised on its own.

**Individual effects:**

- **Waist ease** is the only parameter that lowers the fitted p95 monotonically in both orders (D 11.72 / 11.54 / 11.11 / 10.70 / 10.51% at 2 / 4 / 6 / 8 / 10%).
  - It removes the waistband and hip/waist over-limit edges (band 21 → 8; hip and waist 45 → 28–34).
  - But it raises the crotch seams (18% → 23–25%) and the front tip.
- **Hem ease** removes the thigh-girth over-limit edges (51 → 33 at 8%), but raises the leg stand-off towards the 30 mm limit (27–29 mm p90) and also raises the crotch seams (→ 23–25%).
- **Hip ease** does not help in either direction.

### 8.3 Limited combined candidate

The two parameters with useful individual effects (waist and hem ease), both at 8%. The waist 8% plus hem 6% combination was also measured.

| Variant | Order | p95 | Max | > 10% | Panels | Hem L / R | Band | Gusset | Crotch | Near F / B | Tip* | Stand-off (mm) | Regions | Checks |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Waist 8% + hem 6% | D | 10.28 | 32.4 | 152 | 10.9/7.7/11.3/9.3 | 10.7/6.3 | 9.6 | 16.4 | 21.9 | 13.1/18.7 | 17 | 26.5/43.8, 22.6 | 55/7/44(32)/24/11/8/3 | fails 10% |
| | R | 10.11 | 31.6 | 145 | | 10.5/6.4 | 10.0 | 12.5 | 25.2 | | | 26.8/43.7, 22.3 | | fails 10% |
| **Waist 8% + hem 8%** | D | **9.51** | 32.8 | 116 | 9.9/7.9/9.8/9.5 | 9.6/3.9 | 9.2 | 11.2 | **28.9** | 15.1/19.6 | 32 | **27.4**/44.0, 22.2 | 47/3/27(20)/24/9/6/0 | all pass |
| | R | 9.88 | 34.7 | 140 | | 8.9/3.3 | 9.4 | 15.2 | **28.3** | 15.3/22.7 | 16 | **28.7**/46.9, 25.7 | 56/4/41(29)/25/8/4/2 | all pass |

**Not adopted.** It passes every registered check in both orders: fitted p95 9.51% (D) / 9.88% (R), seam gap 0.08 mm, nothing inside the body, hem level 4.0 cm. But it fails the brief's acceptance rule ("a candidate cannot pass merely by reducing the global p95 while creating a new local concentration"):

- **The crotch seams take the load:**
  - crotch-seam p95 rises from 18% to **28–29%** in both orders;
  - the front-tip junction from 14% to 16–32% (indicative);
  - the panels near the crotch rise from 12.5 / 16.9% to 15 / 20–23%.

  The global p95 falls because the waist, band and thigh relax, not because the crotch improves.
- **The leg stand-off is close to its limit:** p90 27.4 / 28.7 mm against 30 mm (baseline 23.7 mm); the hem-band stand-off is 22–26 mm.
- **The margin is within the order and mesh spread of section 8.1:** 0.5 / 0.1 points below the gate.
- **The sizing is not a sensible boxer brief.**
  - The elastic waistband is sized at waist girth × 1.08 + allowance, and the leg openings at leg girth × 1.08.
  - A real boxer brief's waistband and leg openings are smaller than the body and worn stretched.
  - The waistband is bound to the body here, so loosening it removes stretch the garment is designed to carry.
  - That is a question of acceptance policy for elastic bands, not of fit.
- No visual review was possible: the desktop app builds only the default style.

**Decision:** stop and report. No sizing setting meets the fit requirements without moving the stretch into the crotch seams. The construction stays **implemented, unit-tested and fit-tested, not fit-approved**. Motion testing is **not permitted**: the default fit fails, so it was not run.

## 9. Gusset width decoupled from thigh ease (2026-11-12)

**Result:**

- Holding the gusset width **removes the gusset overload** that thigh ease caused (at 6%: gusset p95 18.0 → 11.2%, crotch seams 25.3 → 19.2%).
- But it **does not lower the overall stretch**. No candidate reaches 10% in either solver order (best: 10.26% reversed, 10.94–10.98% default).
- At 8% thigh ease the leg stand-off reaches its limit (p90 28.4–29.7 mm against 30 mm), and the gusset stretch becomes order-dependent (9–25%).
- Nothing was adopted. The defaults and the default pattern are unchanged (fingerprint `c47af73500963583`). The garment stays not fit-approved, and motion was not run.

### 9.1 Construction

**Background.** In the default construction the gusset width is not a parameter:

- The gusset sides are the leg panels' straight cut edges, from Pc (on the crotch curve, `frontCut` / `backCut` before the crotch point) to Pi (on the inseam, `inseamCut` below the crotch point).
- The diamond is the triangle pair with those sides and the centre length (`frontCut + backCut`) × `gussetLengthScale` = 12.65 cm. Its width follows from the three lengths.
- Thigh ease widens the leg at the crotch point and moves the crotch curve's end. That shortens both cut edges (front 8.0 → 7.4 cm, back 7.5 → 7.0 cm at 4 → 8%). At a fixed centre length the diamond therefore narrows: 8.9 → 7.9 → 6.9 cm.

**New, garment-scoped control: `BoxerBriefsStyle::gussetWidth`.**

- 0, the default, keeps the existing behaviour: the width follows the cuts.
- A value above 0 makes `BoxerBriefsGarments::block` solve the inseam cut depth for that width. It uses `BoxerBriefsPatternGenerator::inseamCutForGussetWidth`, a bisection over the valid range from 1 cm to 3.5 cm above the hem.
- **What changes:** only Pi moves, along the unchanged inseam. Pc, the crotch curves, the centre length, and the trouser block widths are all unchanged. The panel cut edge and the gusset side are the same segment length by construction, so all 23 seams stay matched. No mesh is stretched in place.
- **Placement:** the gusset corners are still the leg panels' own placed cut points, so the placement stays consistent. Shared trouser placement and the block code are unchanged.
- **Unreachable widths:** these give NaN and are reported by `validate()`, not clamped. 30 cm is rejected in the test.
- **Default reproduced exactly:** the default width at the default ease solves to the default cut (5.00 cm, to within 0.1 mm).
- **Test checks:** the registered test checks 4%, 6% and 8% thigh ease at the default width. Each must give 8 panels, 23 seams, 3 openings and no non-manifold or unintended open edges. The solved width must be within 0.2 mm of the target, at an unchanged centre length.

**Geometry of every candidate.** Centre length is 12.65 cm and the side corner sits 6.5–6.6 cm behind the front tip in all of them.

| Variant | Thigh ease | Gusset width (cm) | Inseam cut (cm) | Cut edges front / back (cm) | Hem girth (m) |
|---|---|---|---|---|---|
| Baseline (default) | 4% | 8.9 | 5.00 | 8.0 / 7.5 | 0.575 |
| Thigh 6%, width follows (section 8.2) | 6% | 7.9 | 5.00 | 7.7 / 7.2 | 0.583 |
| **A**: thigh 6%, width held | 6% | 8.9 | 5.32 | 8.0 / 7.5 | 0.583 |
| A, 9.5 cm (robustness) | 6% | 9.5 | 5.52 | 8.2 / 7.7 | 0.583 |
| Thigh 8%, width follows (section 8.2) | 8% | 6.9 | 5.00 | 7.4 / 7.0 | 0.593 |
| **B**: thigh 8%, width held | 8% | 8.9 | 5.61 | 8.0 / 7.5 | 0.593 |
| B, 9.5 cm (robustness) | 8% | 9.5 | 5.80 | 8.2 / 7.7 | 0.593 |

The side corners move 3–8 mm further down the inseam; nothing else in the pattern moves. The 9.5 cm runs are the only nearby widths tested (a bounded check, not a search).

### 9.2 Measurements

**Run conditions:**

- Everything else is the default: waist, hip and hem ease, fabric, pose, solver, and the gate.
- Each candidate was run in the default (D) and reversed (R) processing order.
- The p95 is the same fitted-state stretch p95 that the test gates on, aggregated in the same way.

**Columns** as in section 8.2, plus:

- **Corners\***: the gusset side-corner junctions, left / right. Indicative, low sample.
- **Gap**: the largest seam gap, in mm.
- **Hem level**: the spread of the fitted hem height, in cm.

| Variant | Order | p95 | Max | > 10% | Panels | Hem L / R | Band | Gusset | Crotch | Near F / B | Tip F / B* | Corners* | Stand-off (mm) | Gap | Hem level | Regions |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Baseline | D | **11.54** | 36.1 | 193 | 11.2/8.6/11.8/11.9 | 7.2/14.2 | 13.2 | 10.4 | 18.1 | 12.5/16.9 | 14/19 | 25/10 | 23.7/41.8, 19.3 | 0.07 | 3.7 | 56/3/51(35)/45/21/5/12 |
| | R | 10.82 | 36.3 | 177 | 11.3/7.6/12.0/10.5 | 11.3/9.6 | 14.1 | 10.8 | 17.8 | 12.4/17.4 | 8/17 | 8/13 | 23.1/40.9, 20.6 | 0.13 | 3.8 | 56/3/52(40)/32/22/7/5 |
| Thigh 6%, 7.9 cm | D | 11.32 | 32.7 | 183 | 12.6/9.1/11.5/10.6 | 11.1/9.1 | 10.9 | **18.0** | 25.3 | 19.3/14.9 | 29/18 | 10/18 | 24.7/41.9, 19.5 | 0.08 | 4.1 | 63/9/44(34)/39/15/7/6 |
| | R | 10.11 | 33.3 | 146 | 10.1/7.8/11.1/10.2 | 3.2/3.7 | 13.1 | 16.2 | 25.0 | 16.2/15.5 | 26/10 | 7/7 | 22.9/39.7, 17.2 | 0.09 | 4.1 | 57/4/29(23)/31/23/0/2 |
| **A** thigh 6%, 8.9 cm | D | **11.33** | 36.7 | 191 | 12.5/8.8/11.3/10.6 | 9.7/14.7 | 12.5 | 11.2 | 19.2 | 16.0/14.2 | 18/20 | 4/11 | 27.8/44.6, 22.0 | 0.05 | 3.8 | 56/5/51(37)/44/19/6/10 |
| | R | 10.58 | 34.7 | 161 | 10.8/8.1/11.1/10.0 | 8.4/4.5 | 14.0 | 10.8 | 21.1 | 12.8/15.1 | 23/11 | 13/7 | 26.2/41.8, 20.1 | 0.13 | 3.7 | 52/3/45(29)/30/24/6/1 |
| A, 9.5 cm | D | 11.31 | 36.0 | 179 | 11.6/9.0/12.0/11.2 | 8.9/4.7 | 12.2 | 11.2 | 20.2 | 13.6/14.7 | 22/13 | 11/9 | 25.6/43.0, 20.1 | 0.11 | 3.8 | 56/4/47(34)/45/18/6/3 |
| | R | 10.68 | 41.5 | 161 | 9.9/9.5/10.8/11.7 | 6.4/2.1 | 11.6 | **26.1** | 25.3 | 17.8/17.3 | 25/21 | 20/20 | 22.8/38.9, 17.9 | 0.18 | 4.2 | 69/6/32(25)/30/18/3/3 |
| Thigh 8%, 6.9 cm | D | 10.66 | 31.4 | 163 | 10.7/9.2/11.3/10.1 | 9.7/3.4 | 12.2 | **26.2** | 26.2 | 16.1/17.9 | 28/29 | 13/25 | 28.3/46.7, 23.9 | 0.12 | 4.2 | 50/9/43(32)/37/15/6/3 |
| | R | 10.56 | 32.4 | 160 | 8.8/8.6/11.7/10.9 | 9.2/8.8 | 13.5 | 18.7 | 28.5 | 18.1/17.1 | 18/16 | 31/31 | 24.0/42.0, 21.0 | 0.35 | 4.1 | 60/6/32(28)/34/20/3/5 |
| **B** thigh 8%, 8.9 cm | D | **10.98** | 34.4 | 167 | 12.4/7.7/12.0/10.9 | 12.4/2.4 | 12.5 | **20.7** | 22.2 | 14.2/15.1 | 14/31 | 6/11 | **29.0**/46.9, 22.8 | 0.06 | 4.1 | 52/9/38(25)/40/18/9/1 |
| | R | 10.26 | 34.2 | 153 | 11.3/6.7/11.0/10.2 | 11.3/4.4 | 14.1 | 9.3 | 18.2 | 11.8/12.7 | 20/4 | 15/15 | **29.7**/48.2, 25.2 | 0.12 | 4.1 | 47/2/43(29)/31/23/7/0 |
| B, 9.5 cm | D | 10.94 | 39.1 | 167 | 11.9/8.2/11.7/11.2 | 9.0/2.5 | 12.2 | **25.4** | 20.0 | 13.9/16.3 | 20/25 | 10/10 | **28.9**/46.4, 22.7 | 0.07 | 3.9 | 53/9/39(26)/41/18/5/2 |
| | R | 10.31 | 34.0 | 150 | 11.2/7.3/10.9/9.4 | 11.4/1.4 | 14.2 | 12.5 | 19.1 | 13.7/13.3 | 19/24 | 11/11 | **28.4**/46.5, 22.5 | 0.89 | 4.1 | 51/5/40(31)/23/23/8/0 |

**Unchanged across all runs:**

- 0 particles inside the body;
- seam gap ≤ 0.9 mm;
- waistband attachments 3 mm above the target;
- gusset in contact (median body distance 8–12 mm);
- hem level 3.7–4.2 cm.

Every run fails the 10% gate in both orders.

### 9.3 Findings

1. **The coupling hypothesis is confirmed for the gusset.** At 6% thigh ease, holding the 8.9 cm width brings the gusset back to the baseline level in both orders: 18.0 / 16.2% falls to 11.2 / 10.8%. The crotch seams fall too, from 25.3 / 25.0% to 19.2 / 21.1%. So the narrowing, not the thigh room itself, is what loaded the gusset.
2. **The overall stretch does not improve.**
   - Candidate A gives 11.33 / 10.58% against the baseline 11.54 / 10.82%. That is within the ±0.6-point order and mesh spread of section 8.1, and the over-10% edge count is almost unchanged (191 against 193 in default order).
   - The over-limit edges that remain are where thigh room does not reach: the crotch band (47–69), the thigh girth (32–51), hip and waist (23–45) and the waistband (15–24).
   - Part of the earlier thigh-8% reduction (10.66%) came from the gusset being stretched narrow, not from a better fit. Width held, the same ease gives 10.98% in default order.
3. **8% thigh ease is not usable.**
   - The leg stand-off reaches 28.4–29.7 mm p90 against the 30 mm limit, with hem-band stand-off 22–25 mm.
   - The gusset stretch depends on processing order: 20.7% (D) against 9.3% (R) at 8.9 cm, and 25.4 / 12.5% at 9.5 cm. That is a new local concentration in one order.
   - The best overall value of the study, 10.26% (B reversed), is still above the gate, and only in the non-registered order.
4. **A wider gusset (9.5 cm) does not help.** It gives no gain in overall p95 (11.31 / 10.68% at 6%, 10.94 / 10.31% at 8%), and the gusset reaches 25–26% in one order at both eases. Widening further was not tried, per the brief.

**Elastic-band diagnostic (reported, policy unchanged).**

- **Waistband:** p95 is 11.6–14.2% in every candidate, and the waistband has 15–24 over-limit edges.
- **Hem bands:** 1.4–14.7%, with the high side following the processing order (section 8.1).
- **Main panels:** in every default-order run, at least three of the four panels exceed 10% (9.0–12.6% per panel).

The bands are therefore not the only source of the tail, and an elastic-band policy alone would not certify the fit. No band was excluded from any measurement. The jersey is an estimated preset, so no material conclusion is drawn.

**Decision:** stop and report.

- The width control makes thigh ease and gusset width independent, which was the hypothesis. No configuration passes the existing requirements.
- `gussetWidth` stays as a non-default, garment-scoped experimental parameter (0 = the existing construction). The default build is byte-identical.
- The garment remains implemented, unit-tested and fit-tested, **not fit-approved**. Motion testing is not permitted and was not run.

## 10. Waist, hip and waistband investigation; centre waist extension (2026-11-12, latest)

**Result:**

- **Root cause.** The trouser-derived block gives the garment too little **centre length**: the path from the waist down the centre front, under the crotch and up the centre back. Girth is not short. With the waistband pinned at the waist, the centre seams and crotch curves carried 8–14% stretch.
- **Fix.** A boxer-briefs-only rise-distribution change raises the panels' waist line toward the centre front (+1.5 cm) and centre back (+2.5 cm). Combined with the existing gusset, the centre path becomes slightly longer than the body's crotch length at the cloth offset.
- **Effect.** The fitted p95 falls from 11.5% to **9.29–9.40% in all six runs**: both processing orders, mirrored meshes, and a doubled fit length. The crotch seams stay within the baseline's own range, and every other fit check passes.
- **Adopted as the default** (decision of 2026-11-12). The registered fit test now passes. The new fingerprint is `40462b5dfd4e413a`. The previous construction is still built by the test and keeps its fingerprint `c47af73500963583`.
- Motion testing followed (section 10.6).

### 10.1 What the waistband and the waist actually do

Diagnostic `waistAudit=1` in `test_boxer_briefs_garment` (not used by the registered run). It reports:

- posed-body sections (convex hull of the plane section) at the band and hip heights;
- rest, placed and fitted lengths of the band edges, the panel waists and every vertical seam line;
- attachment and per-seam residuals;
- edge strain by panel, pattern depth below the waist (3 cm rows) and direction: girth, vertical or diagonal in the pattern.

A second diagnostic key, `gravityScale=s`, scales gravity during the fit. A third, `mesh=PREFIX`, writes the fitted garment and the posed body as OBJ files for an offline render.

**Constraint model, from the code** (`GarmentSimulation::bindBand`, `FitSettings`):

- The waistband's top edge (`"Waistband Top"`) is bound **before sewing starts** (`bindBandAtStart`). Each of its vertices is moved to the closest body point plus the cloth offset (`bandMaxOffset` = thickness, 8 mm) and becomes **kinematic**: inverse mass 0, carried by the body triangle.
- Nothing else is attached. The band's lower edge is sewn to the four panel waists.
- The band is a rectangle (`waistband`) whose length is the panel waist girth. It has the same fabric as the panels (CottonJersey, estimated) and no elastic material.

**Measured, previous default (normal order; the reversed order agrees to within 0.3 points):**

| Quantity | Value |
|---|---|
| Band rest length (top = bottom) | 1.080 m (pattern waist girth: body 0.987 m × 1.04 + 5 cm allowance) |
| Band placed (ring at the waist section + clearance) | 1.157 m (+7.1%) |
| Band top, fitted (bound) | 1.001 m (**−7.3%**): the body hull at the band top (y 1.000) is 0.947 m, 0.997 m with the offset ring |
| Band bottom / panel waists, fitted | 1.073 m (−0.6%); the body ring there is 1.034 m |
| Attachments | 52, all on the band top, kinematic; largest offset error 0.08 mm |
| Seam gaps | ≤ 0.065 mm on all 23 seams |

So the waistband is **not an elastic band in tension**. Its rest length is about 8% *larger* than the body ring where it is bound. It is held up by the kinematic binding, not by grip, and its top edge is compressed. Making it pull like an elastic would need a smaller band, an elastic material and a validated pre-tension. That is a separate materials and constraint question: it was not attempted, and no material was invented.

**Girth is not short anywhere between the waist and the crotch.**

- The pattern girth is 3.9–7.7% above the posed body hull plus the offset ring (waist +3.9%, hip rows +5.0–6.6%).
- The fitted girth-direction edges have negative medians in every row (−0.5% to −3.7%).

**The excess is vertical, and concentrated on the centre lines** (fitted length against rest):

| Seam line | Normal order | Reversed order |
|---|---|---|
| Outseams (side) | +0.1 to +0.7% | +0.4 to +0.6% |
| Inseams | +3.5% | |
| Centre front / front crotch curve | +7.9% / +11.2% | +7.5% / +8.8% |
| Centre back / back crotch curve | +8.9% / +13.9% | +9.9% / +13.7% |

By row:

- **Front top row (0–3 cm below the waist):** vertical median +6.8%, p95 12.7%.
- **Back centre-back raise wedge:** vertical median +12.0%, p95 31.4%.
- **Band middle third:** vertical median +4.3%.

The worst edges sat at the band closure at centre front (36%) and the centre-back waist (31%).

**Not hanging load.**

| Gravity during the fit | p95, normal / reversed |
|---|---|
| × 1 | 11.54 / 10.82% |
| × 0.5 | 11.20 / 10.77% |
| × 0 | 11.27 / 10.93% |

The stretch is geometric, set by sewing and binding, not by the garment's weight.

**Body crotch length.**

- The posed body's mid-sagittal section (plane x = 0), as a convex hull from the front waist under the crotch to the back waist at the pattern waist height, is **0.521 m**, about 0.547 m at the cloth offset.
- The pattern's centre path (centre front 0.133 + front crotch 0.052 + gusset 0.127 + back crotch 0.091 + centre back 0.143 − the 3 cm centre-back raise, which lies above that height) is **0.516 m: 5.5% short**.
- The side length is at length. The trouser block sets the rise at the side (waist-to-crotch depth + 5 cm room) and gives the centre no additional length, which a close-fitting garment needs.

**Cause, classified:**

- **Construction:** the rise distribution between centre and side. This is the cause.
- **Material:** the band is not an elastic, so its top is compressed and it is held only by the binding. A limitation, but not what drove the 11.5%.
- **Solver order:** the ±0.6-point spread of section 8.1. Not the cause.
- **Gravity:** not the cause.
- **Limit policy:** not involved.

### 10.2 Construction change: centre waist extension

`BoxerBriefsStyle::centreFrontExtension` / `centreBackExtension`, in the block as `BoxerBriefsBlock::waistRaise(front)`:

- **What changes:** each leg panel's waist edge rises toward the centre by the extension. At the back this is on top of the trouser block's 3 cm centre-back raise. The centre seam line starts that much higher.
- **What doesn't:** the side (outseam) length, the hem, the crotch curves, the gusset, the waist girth and all ease.
- **Seams:** the waistband's four lower segments take the slanted panel waist lengths (`BoxerBriefsBlock::waistEdgeLength`), so all 23 seams stay matched. The band's rest length grows by 0.8% (1.080 → 1.088 m) from the slant alone.
- **Placement:** the shared trouser placement is used unchanged. It maps the raised pattern region above the waist line, and the waistband is placed and bound exactly as before. Because the band, the anchor, does not move, the added panel length becomes centre-path length instead of moving the waist up the body. That is the mechanism.
- **Validation:** `validate()` rejects extensions that are negative, non-finite or above 6 cm.

The centre path at the adopted 1.5 / 2.5 cm is 0.556 m: +1.8% against the body at the cloth offset.

Hip ease, waist ease, front/back share and the hip-to-waist transition were **not** changed. Section 10.1 shows girth is not the problem, and the brief excluded another ease sweep.

### 10.3 Candidates and robustness

Two magnitudes, each in six runs:

- normal (D) and reversed (R) processing order;
- right panels meshed as mirror copies (`symMesh`), in both orders;
- a doubled fit (840 steps), in both orders.

Columns as in section 8.2.

| Variant | Run | p95 | Max | > 10% | Panels | Hem L / R | Band | Gusset | Crotch | Tip F / B* | Stand-off leg / hem (mm) | Hem level (cm) | Regions |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Previous default | D | 11.54 | 36.1 | 193 | 11.2/8.6/11.8/11.9 | 7.2/14.2 | 13.2 | 10.4 | 18.1 | 14/19 | 23.7, 19.3 | 3.7 | 56/3/51(35)/45/21/5/12 |
| | R | 10.82 | 36.3 | 177 | 11.3/7.6/12.0/10.5 | 11.3/9.6 | 14.1 | 10.8 | 17.8 | 8/17 | 23.1, 20.6 | 3.8 | 56/3/52(40)/32/22/7/5 |
| | sym D / R | 11.44 / 11.55 | 39.4 / 46.6 | 186 / 212 | | | 12.1 / 14.4 | 10.5 / 13.0 | 25.2 / 25.6 | 31/20, 34/26 | 22.4–25.9, 19.3–22.5 | 3.8 / 4.1 | |
| Extension 1.0 / 1.5 cm | D | 9.46 | 24.6 | 126 | 9.8/6.8/10.3/9.6 | 9.7/9.5 | 8.7 | 9.6 | 16.1 | 10/16 | 23.5, 20.1 | 3.8 | 46/2/32(22)/27/8/6/5 |
| | R | 9.44 | 40.3 | 126 | 10.0/6.8/10.0/9.3 | 6.6/8.8 | 9.8 | 11.0 | **28.3** | 28/20 | 24.2, 20.8 | 4.2 | 48/3/24(18)/31/11/4/5 |
| | sym D / R | 9.21 / **9.92** | 32.1 / 30.3 | 123 / 144 | | | 8.9 / 9.6 | 9.0 / 9.4 | 26.1 / 23.5 | | 24.3–24.8, 20.1–20.5 | 3.9 | |
| | 840 steps D / R | 9.47 / 9.40 | 31.9 / 40.5 | 121 / 128 | | | 8.7 / 9.6 | 9.3 / 11.0 | 23.1 / **28.3** | | 23.6–24.2, 20.2–20.6 | 3.8 / 4.1 | |
| **Extension 1.5 / 2.5 cm (adopted)** | D | **9.29** | 39.4 | 131 | 9.3/6.3/10.1/9.0 | 6.4/11.5 | 8.1 | 9.6 | 18.9 | 11/11 | 25.8, 25.3 | 3.6 | 44/2/25(19)/38/10/5/7 |
| | R | **9.38** | 35.7 | 125 | 8.1/7.5/9.6/9.8 | 9.7/11.4 | 9.2 | 14.8 | 17.2 | 36/16 | 24.1, 20.9 | 4.3 | 47/6/23(17)/27/8/6/8 |
| | sym D / R | 9.39 / 9.38 | 25.2 / 30.0 | 127 / 129 | 8.2/7.8/10.2/9.7, 8.3/6.7/9.7/10.2 | 5.6/8.2, 12.2/12.5 | 7.7 / 9.0 | 14.1 / 11.1 | 20.5 / 26.1 | 20/20, 26/16 | 24.3–25.3, 20.6–21.1 | 4.0 | 50/3/27(21)/31/8/2/6, 53/3/20(16)/27/9/9/8 |
| | 840 steps D / R | 9.40 / 9.38 | 39.5 / 37.7 | 133 / 125 | 9.2/7.6/10.1/9.9, 8.0/7.3/9.7/10.3 | 5.2/8.8, 10.1/11.5 | 8.3 / 9.2 | 9.9 / 14.5 | 20.3 / 17.1 | 11/12, 38/16 | 24.1–26.0, 21.2–23.8 | 3.6 / 4.3 | 47/2/24(18)/40/9/5/6, 45/6/25(19)/27/8/7/7 |

All 18 runs:

- 0 particles inside the body;
- seam gap ≤ 0.12 mm;
- waistband attachments 3 mm above the target;
- gusset median body distance 8–12 mm.

**Assessment against the acceptance requirements** (adopted 1.5 / 2.5 cm, all six runs):

- **Fitted stretch p95:** 9.29–9.40%. That is 0.6–0.7 points below the gate in every run, against a previous-default range of 10.82–11.55%. Over-10% edges fall from 177–212 to 125–133.
- **No transfer:**
  - the crotch seams stay at 17.1–26.1%, within the previous default's own 17.8–25.6% range;
  - the gusset is 9.6–14.8% (previously 10.4–13.0%);
  - the main panels are 6.3–10.3% (previously 7.6–12.7%);
  - the over-10% edges fall in every region: the thigh by half, the waistband by half, hip and waist from 32–46 to 27–40.
- **Maximum stretch:** 25.2–39.5% (previously 36.1–46.6%). The worst edges moved from the band closure and centre-back waist to the front crotch seam just above the gusset tip (35–39%, a few edges).
- **The front-tip junction is the one local value that rises in some runs** (indicative, 9 edges): up to 36–38% in the reversed order, against up to 34% in the previous default's mirrored-mesh runs. It is reported, not hidden.
- **Waistband not loosened:** its rest length is +0.8% (slant only). Its top is bound to the same body ring as before. Band p95 falls from 12.1–14.4% to 7.7–9.2% because the centre no longer pulls it down.
- **Leg openings unchanged:** hem girth 0.575 m.
- **Stand-off:** leg p90 24.1–26.0 mm (limit 30), hem p90 20.6–25.3 mm (limit 30).
- **Hem level:** 3.6–4.3 cm (limit 6).

The 1.0 / 1.5 cm extension also passes 10%, but by only 0.08 points in one run (9.92%), and its crotch seams reach 28.3% in two runs. It was **not chosen**. No other magnitudes were run.

### 10.4 Visual review (offline)

The desktop app builds only the default style. The fitted meshes of the previous default and the 1.5 / 2.5 cm candidate were exported (`mesh=`) and rendered offline: shaded geometry and per-vertex stretch, front, back and both sides.

- **No new pucker, pleat or fold** appears at the centre front or centre back, where the extension sits.
- The front's diagonal drag lines from the crotch are fewer.
- The back is visibly less stretched.
- The remaining hot spots are the front crotch seam near the gusset tip and parts of the band top row.

These are low-resolution offline renders, not a desktop visual review. Now that the extension is the default, the desktop app shows it.

### 10.5 Regression

- **`test_boxer_briefs_garment`: passes.**
  - Fitted p95 0.0929; every check passes.
  - New default fingerprint `40462b5dfd4e413a`. The previous construction (extension 0) is still built and checked: fingerprint `c47af73500963583`, unchanged.
  - Side length and waist girth equal to the previous construction; centre raise larger.
- **Other focused tests pass:** `test_trouser_garments` (jeans `04db991ff4072682`, shorts `22c24e1fcb6feab2`, boxer shorts `bcd8dbe822ed2361`, unchanged), `test_briefs_garment` (`e6f4518c261e93ce`, unchanged) and `desktop_smoke`.
- **`test_boxer_shorts_motion_cloth`** was re-run, because its harness file gained the boxer briefs branch. It passes.
- **The full suite has not been run on this state.**

### 10.6 Motion

**Setup.** The fit gate passes, so motion testing was permitted.

- Boxer briefs were added to the existing harness `test_new_garment_motion_cloth`, registered as **`test_boxer_briefs_motion_cloth`**. It uses the production configuration: SMPL pose correctives, the overlap-aware collider and the desktop settings.
- All 11 ZD_ECN clips, crossfaded from the trouser fitting pose.
- **Accurate (8 substeps) is gated.** Interactive (4 substeps) is reported.
- The unchanged `Limits{}`: stretch p95 ≤ 20%, seam gap ≤ 15 mm, penetration depth ≤ 15 mm, penetrating fraction ≤ 2%.
- **No known limitations listed and no waivers.**

**Result: the registered motion test fails** (`boxer_briefs_failures=11`): every Accurate clip exceeds the stretch limit, and Spin also exceeds the penetrating fraction.

In the table:

- **Prev.** is the previous construction (extension 0), run with the diagnostic key `skipFitStretchGate=1` because its fit fails. It is a comparison, not a validation.
- **Fit-relative** is stretch relative to the fitted state (reported, not gated).
- **Step** is the slowest frame. Step times are single runs on the development machine.

| Clip | Accurate: stretch p95 (prev.) | Max | Fit-relative p95 | Seam gap (mm) | Inside body (of 1090) / depth (mm) | Step (ms) | Interactive: stretch p95 (prev.) | Seam gap (mm) | Inside / depth (mm) | Step (ms) |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 23.0 (25.8) | 83 | 22.5 | 3.0 | 0 / 0.0 | 71 | 25.6 (28.0) | 2.1 | 2 / 0.9 | 34 |
| Jump | 26.4 (28.9) | 98 | 24.8 | 1.2 | 1 / 3.9 | 69 | 34.1 (36.5) | 1.6 | 12 / 7.1 | 36 |
| Squat | 24.8 (28.2) | 81 | 23.9 | 1.1 | 8 / 3.0 | 72 | 25.6 (28.4) | 1.1 | 5 / 3.7 | 36 |
| Spin | 28.0 (29.5) | 149 | 27.7 | 9.9 | **39 (3.6%)** / 7.9 | 74 | 34.3 (38.9) | 13.5 | 42 / 7.9 | 37 |
| Dance step | 26.4 (28.9) | 101 | 27.2 | 1.2 | 1 / 1.3 | 72 | 32.6 (36.0) | 2.0 | 0 / 0.0 | 36 |
| Dance mandiya | 26.2 (28.3) | 265 | 26.3 | 2.2 | 4 / 6.5 | 68 | 34.0 (35.9) | 1.7 | 6 / 4.8 | 35 |
| Dance turn | 25.7 (27.8) | 96 | 25.7 | 1.2 | 0 / 0.0 | 67 | 34.7 (33.9) | 0.7 | 0 / 0.0 | 35 |
| Moonwalk | 23.0 (25.8) | 84 | 23.3 | 1.3 | 7 / 7.0 | 68 | 24.8 (28.8) | 3.0 | 9 / 7.3 | 34 |
| Pop hits | 21.6 (24.9) | 66 | 20.4 | 2.4 | 0 / 0.0 | 66 | 22.1 (25.6) | 3.3 | 1 / 0.9 | 33 |
| Pose point | 21.6 (24.1) | 63 | 20.7 | 0.9 | 1 / 0.6 | 67 | 23.1 (26.5) | 5.3 | 1 / 0.4 | 33 |
| Toe stand | 23.2 (25.1) | 62 | 21.3 | 0.9 | 1 / 0.6 | 66 | 23.2 (25.8) | 1.0 | 1 / 0.3 | 34 |

**Within the limits:**

- every run is finite, with no non-finite particles;
- seam gaps are ≤ 9.9 mm Accurate and ≤ 13.5 mm Interactive;
- penetration depth is ≤ 8 mm;
- the penetrating fraction is ≤ 0.7% except Spin.

The harness measures self-crossings only for garments that request them; boxer briefs do not.

**Where and when** (`strain-panels`, Accurate):

- **When:** the worst frames are at t = 0.8–1.5 s in the near-static clips (Pop hits, Pose point, Toe stand), during or just after the crossfade from the legs-apart fitting pose. In the dance clips they come at t = 3.1–3.6 s.
- **Where:** the stretch is broad.
  - Main panels: p95 13–39% at the worst frame.
  - Gusset: 20–57%.
  - Hem bands: 22–53% Accurate, up to 101% Interactive in the dance clips.
  - Waistband: 16–34%.
- **The worst edges** sit at the front panels' inseam, a few centimetres below the gusset corner, at the hem bands' lower edge, and (Toe stand) at the raised back waist.

**The extension is not the cause.** The previous construction fails every Accurate clip as well, by more: 24.1–29.5% against 21.6–28.0%. The adopted construction is better in every Accurate clip and in 10 of 11 Interactive clips.

**Classification:**

- **Construction or pose:** the close-fit garment is fitted with the legs apart, and closing and moving the legs stretches the inner thigh, the gusset and the leg openings.
- **Material:** the estimated jersey is isotropic at 1,500 N/m. A real jersey's large-strain behaviour, and an elastic hem binding, are not represented.
- **Limit policy:** the 20% motion stretch limit was set for woven and loose garments. The briefs carry a provisional, documented 15% fit limit for intended tension, and no motion stretch policy exists for close-fit knits.
- **Not solver order:** the Accurate and Interactive results agree in kind.

None of these was changed. No waiver was added.

**Status:**

- **motion-tested:** yes;
- **strictly motion-validated:** no;
- **motion-validated:** no. The registered motion test fails.

## 11. Limitations

- **Fit:** the fitted stretch gate is met since the centre waist extension (2026-11-12, section 10): 9.29% registered, 9.29–9.40% across processing orders, meshes and fit length. The margin is 0.6–0.7 points, about the size of the order and mesh spread. The front crotch seam near the gusset tip carries the largest local stretch (35–39%, a few edges). Before the extension, the gate was not met (11.5%):
  - The blunt-tipped gusset did not help (section 6).
  - Crotch-curve reshaping did not help either (section 7). The over-limit stretch is spread over the garment, not concentrated at the crotch.
  - Sizing alone does not reach the gate. The waist 8% + hem 8% combination does, by loading the crotch seams (28–29%), and it was not adopted (section 8).
  - Holding the gusset width under more thigh ease fixes the gusset overload. It does not lower the overall stretch, and at 8% the leg stand-off reaches its limit (section 9).
- **Measurement:** the fitted p95 depends on the solver's processing order and the mesh by about ±0.6 points (10.8–12.0% for the same garment; section 8.1). Mirrored panels are meshed differently by `SewnGarmentBuilder`. Neither was changed.
- **Waistband:** not an elastic. It is a jersey rectangle about 8% longer than the body ring where it is bound, held up by kinematic binding (section 10.1). Representing a real elastic waistband needs a validated elastic material and pre-tension: a separate investigation.
- **Motion:** tested on 2026-11-12 (section 10.6), and the registered motion test fails. Every Accurate clip exceeds the 20% stretch limit (21.6–28.0%), and Spin exceeds the penetrating fraction (3.6%). No waiver was added. Next steps are a separate decision: a motion stretch policy for close-fit knits backed by material evidence, an elastic hem binding, or a fitting pose closer to standing.
- **Scope:** no grading (one body only), no persistence, no calibrated fabric (estimated jersey).
- **Construction:** no fly and no pouch (neutral design).
