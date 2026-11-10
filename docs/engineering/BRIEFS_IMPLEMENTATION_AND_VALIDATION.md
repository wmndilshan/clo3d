# Briefs: Implementation and Validation

Status on 2026-11-10. **One garment is implemented: briefs.** Everything below is measured on HEAD `b71701f` plus the uncommitted working tree. Nothing is committed.

The briefs are built on their own pattern block with a crotch gusset, through the real pipeline: pattern → sewing → fit → XPBD → render.

| Label | Status |
|---|---|
| Implemented | yes |
| Unit-tested | yes (`test_briefs_garment`, `test_motion_metrics`) |
| Fit-tested | yes |
| Motion-tested | yes, all 11 clips, both modes |
| Strictly motion-validated | **no**. Accurate: 10 of 11 strict; Spin waives the penetration fraction only. Interactive: 6 of 11 within |
| Visually reviewed | fitted state only; visible defects listed in section 8 |
| Physically calibrated | **no** |

The simulated garment is a **fitted brief with small positive hip ease, not a negative-ease elastane knit** (section 5).

## 1. Pattern block

Source: `cpp/pattern/BriefsPatternGenerator.h` (`BriefsBlock`, `BriefsPatternGenerator`). It is a new block, not a renamed trouser block. The briefs have no leg tube: the leg openings run along the crotch, and a separate gusset joins the front and the back.

| Panel | Shape | Notes |
|---|---|---|
| 0 Front | One symmetric piece: waist, two side seams, two leg curves (cubic Bézier), crotch edge | Pattern +x is the wearer's left |
| 1 Back | As the front, wider (`backOffset`), longer (seat) | Pattern +x is the wearer's right, so the outline stays counter-clockwise seen from outside |
| 2 Gusset | Front edge, back edge, two concave long sides (quadratic through the mid width) | Single layer. Its long sides are part of the leg openings |
| 3 Waistband | Rectangle; lower edge split into the front and back waist lengths | The ends are sewn together at the left side seam |
| 4, 5 Leg bindings | Rectangles; lower edge split into front leg curve, gusset side, back leg curve | The ends are sewn together at the side seam |

The block has **15 seams**:

- 2 side seams;
- front and back panel to gusset;
- front and back waist to the waistband;
- the waistband closure;
- per leg: binding to the front leg curve, to the gusset side and to the back leg curve, plus the binding closure.

Seam lengths are compatible by construction:

- **Side seams:** back width = front width + `backOffset` at every depth, so the two side seams have the same shape.
- **Gusset edges:** each equals its panel's crotch width.
- **Waistband:** its two segments are the front and back waist lengths.
- **Leg bindings:** each binding segment is the length of its curved partner edge *as `SewnGarmentBuilder` resamples it* (`BriefsBlock::meshSpacing`, `resampledLength`).

The binding rule matters. Using the curve length instead left a 1.3 mm mismatch on sharper leg curves, because the builder's chords are shorter than the curve. That mismatch would gather the binding.

`BriefsPatternGenerator::validate(block)` lists unusable blocks rather than repairing them:

- an empty width profile;
- a crotch no narrower than the side;
- non-positive lengths.

## 2. Sizing, placement and fit

Source: `cpp/fitting/BriefsGarments.h` (`BriefsStyle`, `BriefsGarments`).

### Sizing

All sizing comes from `BodyLandmarks`:

- **Waist and hip:** the side-seam half width is W(d) = G′(d)/4 ∓ `backOffset`/2, where G′ = trunk girth × (1 + ease) + collision allowance (2π × 8 mm). The ease ramps from `waistEase` (0%) to `hipEase` (8%) along the side seam; the width is held below the fullest girth.
- **Rise:** the arc length of a centre path, offset by the collision allowance:
  - down the front midline;
  - under the crotch;
  - up the back of the trunk section, which bridges the seat.
- **Midline:** the front midline comes from a new, additive landmark: the exact section of the trunk by the plane x = 0 (`BodyLandmarks::midFrontZ` / `midBackZ`). Nothing else reads it.
- **Split of the rise:**
  - front: waist to `gussetFrontReach` (5 cm) in front of the crotch point;
  - gusset: `gussetLength` (13 cm);
  - back: the rest, × (1 + `riseEase` 5%) × (1 + `backRiseEase` 20%).
  - The pattern rise is 0.617 m against the 0.539 m path.

The back ease is needed because the midline path under the seat underestimates the wrap. Away from the midline the back panel goes around the buttocks, which reach lower (pelvis vertices at y 0.800 at |x| ≈ 0.06, against the crotch at 0.807).

The scan below was measured with the earlier settings (rise ease 0, waistband bound where placed, waist / hip ease −4% / 0%):

| `backRiseEase` | Fitted gusset lengthwise stretch, mean | Fitted p95 |
|---|---|---|
| 0 | 21.4% | 24.8% |
| 0.08 | 20.6% | 20.2% |
| 0.15 | 16.5% | 19.3% |
| 0.22 | 14.9% | 17.3% |
| 0.30 | 12.1% | 16.5% |

0.20 was then chosen with `riseEase` 0.05.

### Defaults on the SMPL body

| Dimension | Value |
|---|---|
| Waist girth | 1.047 m (body 0.997 m at the pattern waist, + 5.0 cm allowance) |
| Side seam | 5 cm (0.07 → fitted p95 15.0%; 0.05 → 14.0%, measured at −4% / 0%) |
| Front centre length | 0.142 m |
| Gusset (length; front / middle / back width) | 0.13 m; 7.6 / 6.6 / 9.6 cm |
| Back centre length | 0.345 m |
| Leg opening | 0.781 m |
| Waistband / bindings | 3 cm / 16 mm |

The mesh is 689 particles and 946 triangles, with a minimum angle of 26.7°.

**Configurable** (`BriefsStyle`):

- `waistDrop`, `waistEase`, `hipEase`;
- `sideSeam`, `backOffset`;
- `riseEase`, `backRiseEase`;
- the gusset length, three widths and front reach;
- `frontScoop`, `backFullness` (leg-curve handles);
- the waistband and binding heights;
- `clearance`, `fabric`.

One body only: **no multi-size grading has been demonstrated.**

### Placement

In the trouser fitting pose (`kTrouserFitClip`, legs 14° apart):

- along the centre path by arc length;
- across the front and back of the trunk section (a superellipse, as the trouser block), recessed at the centre to the measured midline;
- straight across under the crotch;
- points away from the midline below the hip joint turn with the thigh into the fitting pose;
- the waistband and bindings continue their panel's placement beyond the sewn edge.

Near the side seam, both ends of a binding are offset straight down. Before that fix, the 16 mm binding closure paired top to bottom (the builder pairs by 3D distance), which produced 4 non-manifold edges.

About 300 placed vertices start inside the body: the back panel under the seat and the bindings, up to 92 mm deep. The setup march resolves them. Under the crotch they are marched downward, as for the trousers.

### Fit

- The waistband top is an elastic band (`FitSettings::bandEdges`), bound at the start.
- It is bound **on the body**: `bandMaxOffset` = cloth thickness, a garment-scoped fit setting. Bound where it was placed (up to 3 cm, the trousers' setting), it stood off the body like a flange.
- Binding the band only after the seams close let the whole garment slide down: band at y 0.914 instead of 0.987, gusset 8 cm low. Rejected.
- Binding the leg openings to the body (the `bindLegOpenings` option) is not viable as implemented: they bind where they were placed, before the seams close, and the fit explodes (p95 214%).

### Fabric and settings

- **Fabric:** the existing `CottonJersey` preset, isotropic and **estimated, not measured** (section 4).
- **Sim settings:**
  - one post-collision seam pass, as the trousers;
  - body friction reference off (not evaluated);
  - everything else at the garment defaults (8 mm thickness).
- **Render:** render-only seam lines, waistband casing rows and binding cover stitches. Neutral, product-oriented; no anatomical detail.

## 3. Pattern and fit tests

`test_briefs_garment` (CTest, new) checks the following, at the defaults and at five variants (narrow gusset, wide-long gusset, higher rise, less coverage, more ease):

- 6 panels, counter-clockwise with positive area;
- simple outlines (0 self-intersections);
- edges chained;
- 15 seams built, 1:1 sample counts, seam lengths equal within 1 mm;
- 0 missing boundary segments, no builder warnings;
- minimum triangle angle > 10° (measured 24.6–28.8°);
- after merging sewn vertices: 0 non-manifold edges, open boundary only on the waistband top and the two binding tops, **exactly 3 boundary loops** (no holes);
- determinism (identical rebuild, 0 m difference);
- parameters reach the pattern;
- `validate()` rejects an empty block;
- the pattern waist equals body girth × (1 + ease) + allowance, within 5 mm.

**Fit at the defaults:** 420 steps, seam gap 0.12 mm, **fitted stretch p95 11.7%**, 0 of 638 particles inside the body.

| Panel | Fitted stretch p95 | Body distance, median / p90 |
|---|---|---|
| Front | 11.1% | 10.4 / 21.7 mm |
| Back | 8.3% | 8.9 / 26.0 mm |
| Gusset | 15.4% | 9.9 / 16.1 mm (in contact; cloth offset 8 mm) |
| Waistband | 9.1% | 8.0 / 10.9 mm (on the body) |
| Left binding | 17.0% | 10.6 / 22.1 mm |
| Right binding | 17.3% | 9.6 / 23.6 mm |

- **Loop lengths:** the bound waistband top runs 2.4% shorter than its rest length (slightly gathered), and the leg-binding tops 3.7–4.3% longer.
- **Height:** the band attachments sit at y 0.984, the pattern waist plus the band height.
- **Fit checks:**
  - seams < 4 mm;
  - 0 inside the body;
  - gusset median < 20 mm;
  - binding p90 < 25 mm;
  - band p90 < 20 mm;
  - band height within 2 cm;
  - fitted p95 < 15% (provisional; section 5).

The fitted stretch is **concentrated, not general**. In a dump of all edges (an earlier configuration), 82 of 1,596 edges exceed 15%, at the leg-opening edges, the binding seams and the top of the side seams. Front and back mean stretch is 2–3%.

`test_motion_metrics` (CTest, new) checks the fitted-state metric on constructed edge sets (section 5).

## 4. Fabric decision

**Chosen: the existing `CottonJersey` preset**, unchanged:

- density 0.16 kg/m²;
- stretch 1500 N/m;
- bending 4e-6 N·m;
- friction 0.3;
- collision thickness 8 mm (a garment default).

These are **estimated** values (FabricPresets.h: "estimated simulation preset (not calibrated)"). They are not textile measurements.

Alternatives considered:

- **The woven blouse preset (the boxer shorts' choice).** Briefs are a knit garment, so a woven fabric is the wrong class.
- **A new close-fit knit preset.** There are no measured values to set it from.
- **Direction-dependent (warp/weft) stretch:** assessed, **not implemented**, because it is not necessary for this slice.

**Why directional stretch is not necessary:**

- Materials reach the solver once per edge as compliance L²/(k·A) (GARMENT_LIBRARY_ARCHITECTURE.md).
- **Estimate from the solver's formulas:** at the Accurate substep (1/480 s), the mesh spacing and the jersey density, each projection removes 99.45% of an edge's violation at 1500 N/m, and 98.9% at 750 N/m. A warp/weft ratio of 2–4, typical of knits, would therefore hardly change the result.
- **Measured** (Accurate / Interactive Dance turn, stretch p95; diagnostic `stretchStiffness=`; measured at waist / hip ease 2% / 8%):

  | Stretch stiffness | Accurate | Interactive |
  |---|---|---|
  | 150 N/m | 14.5% | 21.1% |
  | 750 N/m | 18.7% | 23.1% |
  | 1500 N/m (preset) | 18.2% | 23.1% |
  | 3000 N/m | 16.9% | 20.2% |

  **The result is not monotonic** over a 20× range: it moves by a few points in no consistent direction. So stiffness, and with it a warp/weft ratio, is not a predictable lever in this solver.
- There is no measured anisotropy to justify directional values.

The isotropic model stays unchanged for every material.

**Limitation:** the cloth is close to inextensible per projection. A real elastane knit stretches 30–50% or more and recovers; this model cannot represent that reserve (section 5).

## 5. Stretch acceptance

### Metric semantics (verified)

**`stretch_p95_worst` (gated)** is the 95th percentile over all distance constraints (structural and shear) of max(0, (L − L_rest)/L_rest), measured every frame; the worst frame is reported. L_rest is the flat-pattern rest length.

**`stretch_fit_p95_worst` (reported)** is the same order statistic over the same constraints, with L_rest replaced by the constraint's length at the start of the run. That is the fitted state, in the fitting pose, after `copyStateFrom` and `setSubsteps`. It has no direction weighting.

It is now a function, `fitStateStretchP95` in `MotionClothHarness.h`, used by `run()` and unit-tested in `test_motion_metrics`:

- unchanged → 0;
- uniform +10% → 0.10;
- compression → 0;
- 5 of 100 edges at +50% are invisible to the p95 and 6 are not (local concentrations appear in `stretch_max_worst` and the per-panel diagnostic, not the p95);
- pre-tension composes: (1 + flat) = (1 + fitted pre-tension)(1 + fitted-state);
- slack fitted edges pulled back to rest count as fitted-state stretch.

**Measured consequence:** the fitted-state p95 can be *higher* than the flat-pattern p95 (at 2% / 8% ease, Accurate Dance turn: 22.3% against 18.2%; at the defaults, Squat 19.3% against 18.0%). The fitted state holds slack edges that the motion straightens.

So the fitted-state metric measures **change from the fit, not tension**. It is **not suitable as the motion gate**: it would fail a garment for relaxing its folds. It stays reported, beside the gated metric.

### Ease measurements (all 11 clips, Accurate, unchanged general limits)

| Waist / hip ease | Fit-stage p95 | Clips within | Notes |
|---|---|---|---|
| −4% / 0% (close fit) | 12.5% | 4 / 11 | Stretch p95 up to 23.8% (Dance turn) |
| 0% / 5% | 13.5% | 8 / 11 | Jump 20.5%, Dance turn 20.3% stretch; Spin fraction 2.08% |
| **0% / 8% (chosen)** | **11.7%** | **10 / 11** | Spin fraction 2.19% (14/638); stretch ≤ 19.6% |
| 2% / 8% | 11.4% | 11 / 11 | But the bound band is gathered 4.2% and the right binding's fit p90 is 26.2 mm (fit check: 25 mm) |
| −2% / 8% (Jump, Dance turn, Spin only) | 13.0% | 1 / 3 | Jump 20.3%, Dance turn 20.5% |

The chosen configuration was not the one with the most clips within limits. 2% / 8% fails the fit test's binding-distance check, and that check was **not** relaxed after the measurement. 0% / 8% passes every fit check and has one named motion exception.

Other single-change variants on Jump and Dance turn (Accurate, stretch p95, from −4% / 0%):

| Variant | Jump | Dance turn |
|---|---|---|
| Baseline | 23.4% | 23.8% |
| Deeper front scoop (0.6) | 23.0% | 25.3% |
| Bindings 26 mm | 22.8% | 25.4% |

Only ease reduces the motion stretch. Thin margins: small ease changes flip individual clips across the limits.

### Panel distribution at the worst frame (defaults, Accurate)

| Panel | Stretch p95 |
|---|---|
| Leg bindings | 18–33% |
| Gusset | 15–27% |
| Front | 13–26% |
| Waistband | 13–22% |
| Back | 8–13% |

In Accurate Spin, the worst single edges are on the left binding (42%, 41%) and the front near the gusset (41%, 38%).

### Decision

1. **Motion stretch gate: the existing general limit, unchanged.** Flat-pattern stretch p95 ≤ 20%, with depth, seam gap and penetration fraction as every other garment (`Limits{}`).
   - **No relaxed close-fit motion limit is adopted.** The measurements gave no defensible value for one.
   - The design was changed instead: the ease, measured as above.
   - **Consequence:** the simulated briefs are a fitted garment with small positive hip ease, not a negative-ease knit.
2. **Fit-stage gate: fitted stretch p95 < 15% — a PROVISIONAL engineering acceptance limit, not a calibrated material limit.** The other garments keep 10%.
   - The briefs' fit holds measured, concentrated tension at the leg openings and gusset: 11.7% p95.
   - The gate is sensitive to genuinely excessive stretch, measured on undersized stress variants:

     | Stress variant | Fit-stage p95 |
     |---|---|
     | Girth −15% | 22.9% |
     | Girth −25% | 39.0% |
     | Rise −15% | 30.6% |

3. **The fitted-state metric** is reported for every clip and never gated (the reason is above).
4. **One named exception:** Accurate Spin, penetration fraction only (14 of 638 = 2.19%, limit 2%; depth 4.2 mm, within the 15 mm limit). It follows the denim shorts' Spin waiver convention. **It is not a strict pass.**

## 6. Motion results

Source: `test_new_garment_motion_cloth briefs`, registered as CTest `test_briefs_motion_cloth`. All 11 ZD_ECN clips, every frame, production configuration (pose correctives, overlap-aware collider). Accurate (8 substeps) is gated with `Limits{}`; Interactive (4 substeps) is reported. Step time was measured with other runs in parallel.

### Accurate

| Clip | Inside body (of 638) | Depth mm | Seam gap mm | Stretch p95 | Fitted-state p95 | Stretch max | Step ms | Result |
|---|---|---|---|---|---|---|---|---|
| Walk | 0 | 0.00 | 1.41 | 15.9% | 16.2% | 0.56 | 35.2 | strict |
| Jump | 0 | 0.00 | 0.38 | 19.6% | 19.1% | 0.60 | 34.5 | strict |
| Squat | 3 | 1.29 | 0.28 | 18.0% | 19.3% | 0.55 | 34.0 | strict |
| Spin | **14 (2.19%)** | 4.16 | 1.43 | 18.5% | 19.9% | 0.65 | 35.8 | **fraction exceeded, waived** |
| Dance step | 0 | 0.00 | 1.15 | 17.4% | 17.4% | 0.64 | 36.4 | strict |
| Dance mandiya | 7 | 7.29 | 1.24 | 16.7% | 17.8% | 2.49 | 36.5 | strict |
| Dance turn | 0 | 0.00 | 1.09 | 19.6% | 19.3% | 0.59 | 36.7 | strict |
| Moonwalk | 10 | 5.11 | 0.91 | 18.5% | 18.1% | 1.12 | 34.9 | strict |
| Pop hits | 0 | 0.00 | 0.71 | 14.8% | 15.4% | 0.47 | 34.7 | strict |
| Pose point | 0 | 0.00 | 0.33 | 15.2% | 15.1% | 0.48 | 35.6 | strict |
| Toe stand | 0 | 0.00 | 0.80 | 14.6% | 15.2% | 0.47 | 35.4 | strict |

**10 of 11 strict, 1 waived (Spin, penetration fraction only), all finite.**

Margins are small: Jump and Dance turn are at 19.6% stretch against 20%.

`stretch_max_worst` exceeds 1.0 (single edges more than doubled) in Dance mandiya and Moonwalk. These are isolated edges at the leg opening, which the p95 does not see.

### Interactive (reported, not gated)

| Clip | Inside body | Depth mm | Seam gap mm | Stretch p95 | Fitted-state p95 | Step ms | Limits |
|---|---|---|---|---|---|---|---|
| Walk | 0 | 0.00 | 0.95 | 16.0% | 17.0% | 17.7 | within |
| Jump | 3 | 3.24 | 1.06 | **34.5%** | 34.2% | 17.4 | exceeds (stretch) |
| Squat | 4 | 1.27 | 0.68 | 17.4% | 17.6% | 17.9 | within |
| Spin | 14 (2.19%) | 7.89 | 1.22 | **21.0%** | 21.1% | 18.0 | exceeds (stretch, fraction) |
| Dance step | 0 | 0.00 | 8.32 | **22.2%** | 21.9% | 18.8 | exceeds (stretch) |
| Dance mandiya | 10 | 6.19 | 0.82 | **20.2%** | 20.2% | 18.9 | exceeds (stretch) |
| Dance turn | 0 | 0.00 | 0.44 | **21.6%** | 21.4% | 18.3 | exceeds (stretch) |
| Moonwalk | 9 | 6.98 | 0.62 | 18.0% | 18.2% | 18.2 | within |
| Pop hits | 0 | 0.00 | 0.76 | 15.9% | 15.9% | 17.6 | within |
| Pose point | 0 | 0.00 | 0.34 | 15.9% | 16.0% | 17.7 | within |
| Toe stand | 0 | 0.00 | 0.33 | 15.2% | 15.6% | 17.2 | within |

**6 of 11 within.** In Interactive Jump at t = 1.0 s, the waistband reaches 45.8% p95 and the left binding 41.2%.

This is the same Interactive weakness as the trouser-block garments (GARMENT_LIBRARY_UNDERWEAR.md): the solver's stiffness budget at 4 substeps, which is set globally and not changed here.

## 7. Integration

- **Desktop:**
  - `GarmentKind::Briefs` (appended last; existing enum values unchanged);
  - a Garment tab radio button;
  - the construction tree shows "Briefs (6 panels, crotch gusset, leg bindings, cotton jersey)";
  - `SimulationSession` uses the trouser fitting pose and the cotton-jersey default fabric;
  - `--garment briefs` on the CLI.
  - The desktop run fits in 420 steps, seam gap 0.12 mm, 0 of 638 particles inside the body.
- **Persistence: none.** Single garments are not persisted; only saree outfits serialise (GARMENT_LIBRARY_ARCHITECTURE.md). No serialisation was added and no persistence is claimed.
- **Layered outfit (briefs under trousers): not tested.** The architecture has no two-garment simulation path for trouser-block garments (GARMENT_LIBRARY_LAYERED_OUTFITS.md), and building one is outside this slice.

## 8. Visual review

Fitted state only, from the desktop app (`--garment briefs --wait-fit --view3d --collapse-studio --camera front|back|left|right --frame 0.88 1.0`). There is also a back close-up (`--frame 0.80 0.55`).

Images: `images/garment_library/briefs_front.png`, `briefs_back.png`, `briefs_left.png`, `briefs_right.png`, `briefs_back_gusset_closeup.png`, listed in `manifest.csv` (desktop binary hash `9097e076e6f3b0be`). The same lighting, material and camera presets were used as for the other garments.

**Acceptable:**

- the waistband lies on the body;
- the leg line rises from the gusset to the hip at the side;
- the back covers the seat;
- the gusset is in the crotch;
- seams are closed;
- no visible penetration.

**Visible defects** (not hidden by camera or lighting):

- the leg openings flare outward at the hip corners where they meet the side seams (front and side views);
- the front narrows into a pinched point at the gusset seam;
- the back lower edge ripples into small folds under the seat, and the light patches are the folds' inner side.

**Motion frames were not captured.** The desktop clip clock is not synchronised with the harness, so no frame-exact visual verification of motion is claimed.

## 9. Not modelled, and limitations

- **Fabric:**
  - a negative-ease elastane knit (section 5);
  - the elastic's own stretch;
  - a separate elastic material for the band and bindings;
  - anisotropy.
- **Construction:** a double-layer gusset, seam allowances.
- **Fit:** leg openings bound to the skin.
- **Validation scope:**
  - grading (one body only);
  - physical calibration;
  - Interactive validation (6 of 11);
  - layered outfits;
  - persistence.
- **Margins:** the Accurate margins to the limits are small (19.6% against 20% in two clips). Ease changes of 2 points flip clips.
