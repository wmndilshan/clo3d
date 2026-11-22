# Garment Library: Implementation Plan

Status on 2026-11-10. This is the plan for the garment library expansion. The table records what exists today; everything not marked as built is planned.

## Order and status

| Phase | Item | Base (GARMENT_LIBRARY_ARCHITECTURE.md) | Status |
|---|---|---|---|
| 1 | School uniform reliability | — | Done for this phase: SCHOOL_UNIFORM_RELIABILITY_FINAL.md |
| 2 | Architecture assessment | — | Done: GARMENT_LIBRARY_ARCHITECTURE.md |
| 3 | Boxer shorts | Trouser block, `TrouserStyle::boxerShorts` | **Built, desktop-selectable, motion-tested** (GARMENT_LIBRARY_UNDERWEAR.md) |
| 3 | Briefs, simple women's briefs | New briefs block (leg opening along the crotch curve, gusset) | Not started |
| 3 | Boxer briefs | Trouser block, negative ease | Not started: needs the close-fit stretch acceptance |
| 3 | Camisole / undershirt | Tee or bodice block | Not started |
| 3 | Swim briefs, swim shorts, one-piece, two-piece | Briefs block, trouser block, bodice | Not started: needs anisotropic stretch and close-fit acceptance |
| 3 | Tank top, long-sleeve shirt, tunic, straight long dress | Tee, blouse and skirt blocks | Not started |
| 4 | Lungi | Draped textile (wrap, tuck) | Not started |
| 4 | Kameez, salwar, salwar kameez, dupatta integration | Bodice + skirt blocks, trouser block (gathered leg), existing dupatta | Not started |
| 4 | Long frocks (A-line, gathered, empire) | Uniform bodice + gathered skirt | Not started |
| 4 | Abaya, burqa-style outer garment, hijab | Large bodice/skirt panels, draped textile | Not started: head draping not evaluated |
| 5 | Military shirt, trousers, cargo pockets, belt, jacket, camouflage | Blouse block, trouser block, attachments | Not started |
| 6 | Desktop family controls, single-garment persistence, layered outfits | `AppShell`, `SareeOutfit` JSON | Not started; the construction tree now shows the actual garment name |

## Rules for every item

These follow AGENTS.md and the mission brief.

1. **Use the real pipeline.** Pattern → sewing → fit → XPBD → render. No meshes made outside it.
2. **Garment-scoped settings only.** Global solver defaults and existing garment defaults stay unchanged.
3. **Validate before moving on.** Each garment passes `test_new_garment_motion_cloth <garment>` (11 clips, Accurate gated, Interactive reported) before the next one starts. A waiver names one metric for one clip, with evidence.
4. **Report one implementation document per family:** panels, seams, sizing, fabric (estimated), fit, attachments, collision, rendering, persistence, tests, motion results and limitations.
5. **Make no claims of pattern accuracy, cultural authenticity or calibrated fabric** without independent references.

## Design questions to settle first

- **Close-fit stretch limit:** how to separate intended pre-tension from strain in motion (for example, strain relative to the fitted rest state).
- **Anisotropic materials:** whether XPBD stretch gets per-direction stiffness, garment-scoped and measured.
- **Single-garment persistence format:** extend the outfit JSON, or add a garment JSON.

## 2026-11-10 (later): status after the reliability follow-up

| Milestone | Status |
|---|---|
| A. Audit and baseline | Done. HEAD `b71701f`; no source change since the 59/59 run; the pre-existing whitespace change in `python/providers/parametric_provider.py` is preserved |
| B. School uniform follow-up | Root causes recorded, no further fix (SCHOOL_UNIFORM_RELIABILITY_FINAL.md, dated section). The Interactive Pose point seam gap is a one-frame armpit pinch; no defensible mode-specific margin exists |
| C. Boxer shorts | **Not fixed.** The stretch is motion-induced (the fitted-state metric agrees), front-panel and waistband, block-level (the denim shorts show it too), and insensitive to four pattern variants. The waiver stays (GARMENT_LIBRARY_UNDERWEAR.md, dated section) |
| Close-fit prerequisites | The fitted-state stretch metric is added (reported). The directional-stretch extension is designed, not built (GARMENT_LIBRARY_ARCHITECTURE.md) |
| D. Briefs | **Not started.** It needs a new briefs block (leg opening along the crotch curve, front, back, gusset and waistband panels, leg bindings), a stretch material decision, and a documented close-fit gate based on the fitted-state metric |
| E, F | Not started |

**Next action:** the briefs block as a single vertical slice. In order: pattern and seam unit tests, the fit, the 11-clip motion test in both modes, desktop selection, then the documentation.

## 2026-11-10 (briefs): Milestone D

| Item | Status |
|---|---|
| Briefs | **Implemented, unit-tested, fit-tested, motion-tested. Not strictly motion-validated** (Accurate 10 / 11 strict plus Spin, penetration fraction waived; Interactive 6 / 11). Visually reviewed in the fitted state only. Not physically calibrated. Desktop-selectable (`--garment briefs`). Not persisted. BRIEFS_IMPLEMENTATION_AND_VALIDATION.md |
| Close-fit stretch limit | Decided: the motion gate stays the general flat-pattern limit (20%). The fit stage has a provisional 15% gate for the briefs. The fitted-state metric is reported, not gated |
| Directional stretch | Not needed for this slice (measured insensitivity); not implemented |
| Boxer briefs, camisole, swimwear, other phases | Not started |

**Next action:** before swimwear, which depends on stretch, the missing ingredient is a representation of elastane stretch reserve. Today's presets saturate. That calls for a measured material, and possibly a deliberately compliant preset with its own validation. It is a materials task, not a pattern task.

## 2026-11-11: boxer briefs, in development (not validated)

**Built:**

- `BoxerBriefsPatternGenerator` and `BoxerBriefsGarments`: the briefs body plus a leg panel and a hem band per leg. 8 panels, 19 seams.
- `test_boxer_briefs_garment`.
- Desktop selection and `--garment boxer_briefs`.

The briefs placement was factored into `BriefsGarments::Placement` for reuse. The briefs build is **bit-identical** (`test_briefs_garment` fingerprint `e6f4518c261e93ce`, before and after).

**Construction passes:**

- 19 seams with matched lengths;
- 3 open boundary loops, no non-manifold edges;
- deterministic.

**The fit does not pass the test's own checks**, so `test_boxer_briefs_garment` currently fails. That is honest, not weakened:

- the leg panels stand 25–33 mm off the thigh (p90), and a flap at the front of the inner thigh at the hem stands 6–9 cm off;
- fitted stretch p95 is 12–15%, against the general 10% fit gate.

Variants measured, none sufficient:

| Variant | Range |
|---|---|
| Back rise ease | 0–0.20 |
| Thigh ease | 0–6% |
| Leg taper power | 1–3 |
| Side seam | 5–12 cm |
| Leg rotation | follows the thigh in the fitting pose (a placement fix that helped) |

**Diagnosis:** a straight-topped leg tube hung from the briefs' diagonal leg opening (0.72–0.78 m around the thigh root, against a horizontal thigh girth of about 0.6 m plus allowance) cannot have the thigh's girth at every height. Below the front crotch its columns hang vertically from points in front of the thighs.

**Next:** a trouser-style construction. The front and back panels extend into the legs (outseam and inseam, as the trouser block), with a separate crotch gusset strip between the legs. This is also the boxer-shorts follow-up experiment. Motion is not tested, and no other garment is started.

## 2026-11-11 (later): boxer briefs reconstructed (trouser-style with a gusset)

The straight leg-tube construction above is **superseded**. It is kept only as a comparison baseline (`BoxerBriefsTube*`, `diagnostic_boxer_briefs_tube`).

| Item | Status |
|---|---|
| Boxer briefs | **Implemented, unit-tested, fit-tested. The fit test fails one check:** fitted stretch p95 11.5% against the general 10% gate. Not motion-tested (fit not accepted). Not strictly motion-validated. Visually reviewed in the fitted state only. Not calibrated. Not persisted. Desktop-selectable |
| Construction | Trouser-block front and back panels from the waist to the hem, a diamond crotch gusset and hem bands: 8 panels, 23 seams. BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md |
| Fixed by the reconstruction | Leg stand-off p90 25–33 → 23.7 mm; inner-thigh flap 60–90 mm → hem region p90 19.3 mm, worst 41.8 mm |
| Shared code | `TrouserGarments::arrangements` extracted; jeans, shorts and boxer shorts are bit-identical. Briefs unchanged (`e6f4518c261e93ce`) |

**Next:** a blunt-tipped (hexagonal) gusset to relieve the three-seam junctions where the remaining stretch is. Then the 11-clip motion test. Camisole, swimwear and other garments are not started.

## 2026-11-12: boxer briefs, blunt-tipped gusset experiment (rejected)

| Item | Status |
|---|---|
| Hexagonal gusset | Implemented behind `BoxerBriefsStyle::gussetTipWidth` (default 0 = the diamond), unit-tested (27 seams, construction checks pass at 2/3/4 cm), fit-tested: **worse than the diamond** (fitted p95 11.7–13.4% against 11.5%; tip-junction stretch 14% → 30–39%). Not adopted |
| Boxer briefs (diamond) | Unchanged: fit test still **fails** at 11.5% against 10%. Not fit-approved, not motion-tested |

Details and the controlled comparison: BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 6. **Next:** see that document's limitations. The tip hypothesis is refuted; the 95th percentile is set by the band of 10–13% stretch along the crotch seams and in the panels next to the gusset, not by the tips. Camisole, swimwear and other garments remain not started.

## 2026-11-12 (later): boxer briefs, crotch-curve reshaping (stopped)

The front and back crotch-curve depths were varied one at a time (front 6 / 10 cm, back 8 / 12 cm; default 8 / 10 cm), with the diamond gusset, fabric, pose, solver and the 10% gate unchanged. The fitted p95 stayed between 11.4% and 11.7%, against 11.5% for the baseline. **The experiment was stopped:** most of the over-limit edges are outside the crotch region (thigh girth, waist and hip, waistband, hem bands). Even removing every over-limit edge in the crotch region would only just reach the gate. The defaults are unchanged; still not fit-approved, not motion-tested. BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 7.

## 2026-11-12: boxer briefs, asymmetry audit and controlled sizing (stopped)

- **Asymmetry:** the right hem band's 14% (left 7%) is not a pattern, mirroring, placement, seam, avatar or aggregation defect.
  - Mirrored edges and placement are identical.
  - The legs differ by at most 1.7 mm in girth.
  - It follows the solver's processing order: reversing the vertex order moves it to the left band.
  - Nothing was fixed. The solver is unchanged.
- **Sizing:** waist, hip, thigh and hem ease were varied one at a time. None passes the gate alone.
  - Thigh ease narrows the diamond gusset (8.9 → 6.9 cm at 4 → 8%), which is why it loads the gusset.
  - Waist 8% + hem 8% passes (9.51%) but raises the crotch-seam stretch from 18% to 29% and the leg stand-off to 27–29 mm. Not adopted.
- **Status:** defaults unchanged; not fit-approved; motion not permitted. BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 8.

## 2026-11-12: boxer briefs, gusset width decoupled from thigh ease (stopped)

- **Change:** new garment-scoped `BoxerBriefsStyle::gussetWidth`.
  - Default 0 keeps the existing construction; the default build is unchanged (fingerprint `c47af73500963583`).
  - A value above 0 solves the inseam cut depth for that diamond width, keeping the 12.65 cm centre length. Seams stay matched by construction.
  - The trouser block and the shared placement are unchanged.
- **Result:** holding the width at 8.9 cm under 6% thigh ease restores the gusset (p95 18.0 → 11.2%) and lowers the crotch seams (25.3 → 19.2%). The overall p95 does not improve:
  - thigh 6%: 11.33% default order, 10.58% reversed;
  - thigh 8%: 10.98 / 10.26%, with leg stand-off p90 29.0–29.7 mm against the 30 mm limit and an order-dependent gusset of 9–21%;
  - 9.5 cm width: no better.
- **Status:** nothing adopted; not fit-approved; motion not permitted. BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 9.

## 2026-11-12: boxer briefs, waist/hip investigation (fit-approved; motion fails)

- **Cause of the fit failure:** the trouser-derived block's centre path (centre seams + crotch curves + gusset) was 5.5% shorter than the body's mid-sagittal crotch length at the cloth offset, while the side seams sat at length. The centre lines carried 8–14%.
  - Girth was not short.
  - Gravity was not the cause: p95 11.27% without gravity, 11.54% with it.
  - The waistband is not an elastic in tension: its rest length is about 8% above the body ring where it is bound, and it is held up by kinematic binding.
- **Change:** a boxer-briefs-only centre waist extension (`centreFrontExtension` / `centreBackExtension`, 1.5 / 2.5 cm, now the default).
  - The panels' waist line rises toward the centre while the waistband is placed and bound as before.
  - The side length, hem, gusset, waist girth and all ease are unchanged.
  - The trouser block and shared placement are unchanged.
- **Fit:** p95 9.29% registered; 9.29–9.40% in both processing orders, with mirrored meshes and a doubled fit. Over-10% edges fall from 177–212 to 125–133, and the crotch seams stay within the previous range. **Fit-approved** under the 10% gate, no waiver.
- **Fingerprints:** new default `40462b5dfd4e413a`. The previous construction is still built by the test: `c47af73500963583`, unchanged.
- **Motion:** `test_boxer_briefs_motion_cloth` registered; **fails**.
  - Every Accurate clip exceeds the 20% stretch limit (21.6–28.0%; the previous construction 24.1–29.5%).
  - Spin exceeds the penetrating fraction (3.6%).
  - No waiver.
- **Regression:** Focused CTest on this state: test_trouser_garments, test_boxer_briefs_garment, test_briefs_garment and desktop_smoke pass; briefs (e6f4518c261e93ce), jeans, shorts and boxer shorts fingerprints unchanged. The full suite has not been run on this state.

BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 10.

## 2026-11-12 (latest): boxer briefs, motion failure investigation

- **Root cause (per-frame diagnostics):** in every clip the stretch p95 rises from 8.7% (fitted) to 19.3-20.1% during the 0.5 s crossfade and stays there; the peaks (21.6-28.0% Accurate) come later, during the clip motion. Crossfading into static targets separates the causes: the fitting pose itself 10.0%, the A-pose 13.3%, **the ZD_ECN clips' common first frame 18.9-20.3%** (0.5 s or 3 s crossfade alike). That stance has about 29 degrees of hip flexion, bent knees (pelvis 10 cm lower) and 11-17 degrees of abduction. The destination stance, not the transition or the legs-apart fitting pose, accounts for 19-20 points; motion adds 2-8.
- **Fitting-pose candidates** (hip abduction 0.20 / 0.15 / 0.10 rad instead of 0.25, nothing else changed): all **fail the fit test** (p95 10.43 / 11.06 / 12.07% in normal order; hem-band stand-off above 30 mm at 0.15 and 0.10), because the shared trouser placement assumes 0.25 rad. Rejected. A diagnostic motion screen of the 0.20 pose with the fit gate skipped changed the representative clips by only -1.6 to +0.8 points.
- **Spin penetration** (39 / 1090, 3.6%, depth <= 7.9 mm): a sustained cluster at t = 1.18-2.32 s, peak 1.62 s, on the front-left panel near centre front, the gusset's front tip and the inner left hem band, against the pelvis and left thigh (left groin crease) while the hip flexes during the turn. A taut panel spans the concave crease. Not the transition, not suppressed, not waived.
- **Decision:** stop. No limit, waiver, solver, material, crossfade or construction change. The boxer briefs remain fit-approved, motion-tested and **not motion-validated**. A separate material-model investigation (measured cotton/elastane knit, motion-stretch policy for close-fit knits, elastic bindings) is proposed, not started.
- **Code:** diagnostic options only. `MotionClothHarness.h` gains `RunOptions::fitPose` and `RunOptions::crossfadeSeconds` (defaults unchanged), `legsApartPose`, `holdFitPose` and a `poseCollider` overload. `test_new_garment_motion_cloth` and `test_boxer_briefs_garment` gain diagnostic keys; the registered runs use none.
- **Regression:** after a full rebuild, focused CTest: test_trouser_garments, test_boxer_briefs_garment, test_briefs_garment, test_motion_metrics, test_boxer_shorts_motion_cloth, test_briefs_motion_cloth and desktop_smoke pass; test_boxer_briefs_motion_cloth fails as before (11 / 11 Accurate, identical numbers). Fingerprints unchanged. The full suite has not been run on this state.

BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 11.
