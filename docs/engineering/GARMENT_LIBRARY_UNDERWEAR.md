# Garment Library: Underwear (Boxer Shorts)

Status on 2026-11-10. **One product is implemented: boxer shorts.** Briefs, boxer briefs, women's briefs and the camisole or undershirt are not started (GARMENT_LIBRARY_IMPLEMENTATION_PLAN.md).

## Boxer shorts

| | |
|---|---|
| Factory | `TrouserGarments::boxerShorts(L)` (`TrouserStyle::boxerShorts()`), `GarmentKind::BoxerShorts` |
| Pattern panels | 5, from the existing trouser block (`TrouserPatternGenerator`): front-left, front-right, back-left, back-right, waistband |
| Seams | As the trouser block: outseams, inseams, front and back crotch, panels to waistband, waistband closure |
| Sizing | Body-measured (`BodyLandmarks` trunk and leg girth profiles), as the jeans: see JEANS_PATTERN_AND_FITTING.md |
| Ease | Waist 4% (`waistEase`); seat 12% (`hipEase`); thigh 30% (`thighEase`); leg opening 34% over the leg girth at the hem (`openingEase`) |
| Lengths | Inseam 9 cm below the crotch point; waist 3 cm below the measured waistband level; 3.5 cm waistband |
| Fabric | `WovenBlouse` preset, lightweight woven, **estimated, not calibrated**: 0.10 kg/m², 3000 N/m, bending 2e-6 |
| Fit | Elastic waistband (band edge "Waistband Top", bound at the start), trouser fitting pose (`kTrouserFitClip`), one post-collision seam pass |
| Collision | Garment defaults (8 mm thickness); body friction reference off (not evaluated) |
| Rendering | Render-only seam lines, twin-needle hem and two elastic-casing rows on the waistband (`addPlainDetails`). No denim details |
| Desktop | Garment tab radio button; `--garment boxer_shorts` |
| Persistence | **None**: single garments are not persisted (GARMENT_LIBRARY_ARCHITECTURE.md) |
| Not modelled | Fly opening, gusset, yoke, a separate elastic band material, the elastic's own stretch, anisotropy |

This is a simplified block from body measurements, not a graded underwear pattern.

The jeans and shorts are unchanged. The two new `TrouserStyle` fields have defaults that reproduce them: `fabric = Denim` and `jeansDetails = true`.

## Tests

- `test_trouser_garments` passes; it covers the trouser block and the jeans and shorts details.
- `test_boxer_shorts_motion_cloth` (`test_new_garment_motion_cloth boxer_shorts`) runs all 11 clips. Accurate is gated with the unchanged `Limits{}`; Interactive is reported.

**Fit:** 420 steps, seam gap 0.127 mm, stretch p95 9.8%, 0 of 983 particles inside the body.

## Motion results (Accurate, gated)

Fabric choice and seat ease were each measured, then the values were chosen:

| Variant | Failing clips (stretch p95 > 20%) |
|---|---|
| Cotton jersey (1500 N/m) | Jump 21.1%, Dance mandiya 23.7% |
| **Woven (chosen)** | **Dance mandiya 22.8%** |
| Woven, seat ease 18% and 6 cm crotch room | Dance mandiya 27.7%: the extra cloth bunches (rejected) |

Final configuration, Accurate:

| Clip | Penetrating | Depth mm | Seam gap mm | Stretch p95 | Step ms | Limits |
|---|---|---|---|---|---|---|
| Walk | 0/983 | 0.00 | 0.45 | 15.5% | 60.7 | within |
| Jump | 0/983 | 0.00 | 0.64 | 19.3% | 59.3 | within |
| Squat | 7/983 | 4.40 | 0.69 | 17.4% | 62.4 | within |
| Spin | 17/983 | 5.15 | 0.62 | 17.3% | 61.7 | within |
| Dance step | 0/983 | 0.00 | 0.71 | 15.6% | 63.1 | within |
| Dance mandiya | 3/983 | 4.18 | 0.49 | **22.8%** | 65.1 | **exceeds (stretch only; waived)** |
| Dance turn | 0/983 | 0.00 | 0.52 | 16.7% | 64.7 | within |
| Moonwalk | 6/983 | 7.07 | 2.11 | 15.4% | 63.5 | within |
| Pop hits | 4/983 | 0.30 | 0.44 | 14.8% | 60.9 | within |
| Pose point | 0/983 | 0.00 | 0.41 | 14.2% | 61.0 | within |
| Toe stand | 0/983 | 0.00 | 0.40 | 14.9% | 60.7 | within |

**Waiver:** Dance mandiya, stretch only. It is measured, at the deep plié, like the denim shorts' 26.0%. **It is not a strict pass.** Every other metric of that clip, and every metric of the other 10 clips, is gated.

**Interactive** (4 substeps, reported): stretch p95 exceeds 20% in Walk (20.3%), Jump (28.6%), Spin (24.2%), Dance step (22.6%), Dance mandiya (25.4%) and Dance turn (22.1%). Depth and seam gaps are within there.

**Visual review:** fitted state only, front and back (`images/garment_library/boxer_shorts_front.png`, `_back.png`, `manifest.csv`): a loose leg, the waistband visible, seams closed, no visible penetration. Motion frames were not captured.

**Full CTest** (`build-garment-expansion`): `test_boxer_shorts_motion_cloth` passed with the named Dance mandiya stretch waiver (380 s).

## 2026-11-10 (later): boxer shorts stretch investigation (Milestone C)

**Result: not fixed. The Dance mandiya stretch waiver stays, and Interactive is unchanged.** Findings:

**1. Where the stretch is.** Per-panel stretch p95 at the worst frame, from `test_new_garment_motion_cloth boxer_shorts strain-panels "Dance mandiya"` (a diagnostic, not registered):

| Mode | t | Whole garment | Front left | Front right | Back left | Back right | Waistband |
|---|---|---|---|---|---|---|---|
| Accurate | 1.600 s | 22.8% | 30.3% | 34.0% | 13.9% | 14.9% | 33.5% |
| Interactive | 1.583 s | 25.4% | 32.5% | 51.8% | 16.1% | 16.1% | 37.5% |

The worst edges, 120–217% elongation, are at the centre-front waist corner (front panels and waistband) and along the inner front near the crotch curve, in the deep plié. The back panels stay within 15–16%.

**2. Pattern variants** (Accurate / Interactive Dance mandiya, stretch p95). None helps:

| Variant | Accurate | Interactive |
|---|---|---|
| Chosen (front share 0.47, back-leg offset 0.08, waist ease 4%, seat ease 12%) | 22.8% | 25.4% |
| Front share 0.50 | 22.9% | 24.8% |
| Front share 0.53 | 25.8% | 25.5% |
| Back-leg offset 0.04 (wider front leg) | 23.5% | 23.6% |
| Waist ease 8% | 27.3% | 24.8% |
| Seat ease 18% and 6 cm crotch room (earlier) | 27.7% | |

More front width, front leg width or waist ease does not reduce the front stretch, so it is not an ease deficit.

**3. It is deformation added by the motion, not intended tension.** A new reported metric, `stretch_fit_p95_worst` in `MotionClothHarness`, measures elongation relative to the fitted state rather than the flat pattern. It is never gated.

| Garment | Accurate Mandiya: flat-pattern / fitted-state stretch p95 | Other Accurate clips, fitted-state |
|---|---|---|
| Boxer shorts | 22.8% / 22.8% | 12.6–16.9% |
| Denim shorts | 26.0% / 23.5% | 14.1–18.5% |

The two metrics differ by only 0–2 points in the other clips: the fit holds little tension, and the deformation comes from the motion.

**4. It is shared with the existing trouser block.** The denim shorts fail the same clip on the same block (26.0%, waived), so it is a block-level behaviour in the deep plié. The front cloth is pulled across the hip crease and front crotch as the thighs spread and flex.

**5. Interactive** (4 substeps): both garments are much worse than in Accurate in the same clips.

| Garment | Interactive clips within limits | Worst Interactive stretch p95 |
|---|---|---|
| Boxer shorts | 5 / 11 | 28.6% |
| Denim shorts | 6 / 11 | 25.8% |

That points to the solver's stiffness budget at fewer substeps, which global defaults set and which is not changed here, rather than to the boxer pattern.

**Smallest justified next steps** (not implemented):

1. A crotch gusset or a separate front-crotch panel, so that front width is added where the plié pulls it: a block change, measured clip by clip.
2. Crease-aware cloth handling at the hip crease, if the trapped-cloth hypothesis is confirmed by a body-crease measurement. That measurement was not made.

## 2026-11-10 (briefs, Milestone D)

**Briefs are implemented** on a dedicated block with a crotch gusset and leg bindings, in cotton jersey (estimated). Full report: BRIEFS_IMPLEMENTATION_AND_VALIDATION.md.

| | |
|---|---|
| Accurate | 10 / 11 strict, plus Spin, penetration fraction waived (2.19%). **Not strictly motion-validated** |
| Interactive | 6 / 11 within |
| Fit | Stretch p95 11.7% (provisional fit gate 15%) |

**The boxer shorts are unchanged.** Their Dance mandiya waiver and Interactive 5 / 11 stand.

The briefs do not show that a gusset would fix the boxer shorts. They are a different block, and the gusset was not tried on the trouser block.

Shared finding: in both garments the deformation is in the front panel and at the leg crease, and Interactive is markedly worse at 4 substeps.

## 2026-11-11: boxer briefs

**Boxer briefs** use a trouser-style construction with a diamond crotch gusset and hem bands. The fit test fails one check: fitted stretch p95 11.5% against 10%. Motion is not tested. Details: BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md.

The briefs are unchanged. The boxer shorts are unchanged; no gusset comparison has been made for them yet.

## 2026-11-12: boxer briefs gusset shape

A blunt-tipped hexagonal gusset was tried in place of the diamond, with the same corners, body, fabric and fit. It was worse: fitted p95 11.7–13.4% against 11.5%, with more stretch at the crotch-seam junctions, not less. The diamond remains the construction, and the fit gate is still not met. Details: BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 6. Briefs, boxer shorts and denim shorts are unchanged.

Crotch-curve reshaping (2026-11-12, later) did not help either: 11.4–11.7%. Most of the stretch above 10% is in the thigh, waist and band regions, not at the crotch (BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 7).

The left/right asymmetry audit and the controlled sizing study (2026-11-12) found no construction defect: the hem-band asymmetry comes from the solver's processing order. The only passing combination (waist and hem ease 8%) moves the stretch into the crotch seams (29%) and loosens the elastic bands, so it was not adopted (BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 8).

Separating the gusset width from the thigh ease (2026-11-12; a garment-scoped `gussetWidth`, default off) removes the gusset overload that extra thigh ease caused. It does not bring the fitted p95 under 10% in either solver order (best 10.26%, reversed order only). At 8% thigh ease the leg stand-off reaches its 30 mm limit. Nothing was adopted (BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 9).

The waist/hip investigation (2026-11-12) found the actual cause of the boxer briefs' fit failure: the centre path was 5.5% short of the body's crotch length while the girth and the side length were sufficient. A boxer-briefs-only centre waist extension (1.5 / 2.5 cm, now the default) brings the fitted p95 to 9.29% (9.29–9.40% across processing orders, meshes and fit length), without moving stretch into the crotch seams. The boxer briefs are now fit-approved. The first motion run fails: every Accurate clip exceeds the 20% stretch limit (21.6–28.0%), and Spin exceeds the penetrating fraction. Motion policy for close-fit knits and elastic bindings remains open (BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 10).

The motion failure investigation (2026-11-12, latest) found that the motion stretch comes from the stance every ZD_ECN clip starts in (about 29 degrees of hip flexion, bent knees): holding it statically already gives 18.9-20.3%. The crossfade and the legs-apart fitting pose are not the cause, and narrower fitting poses fail the fit gate. Nothing was adopted; the boxer briefs are not motion-validated, and a material-model investigation is proposed (BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 11).
