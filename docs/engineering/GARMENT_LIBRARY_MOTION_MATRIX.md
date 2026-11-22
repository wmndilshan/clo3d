# Garment Library: Motion Matrix

Status on 2026-11-10. These are new library garments under the 11 ZD_ECN clips. Accurate (8 substeps) is gated with the unchanged `Limits{}`; Interactive (4 substeps) is reported.

| Garment | Accurate strict | Accurate named exceptions | Interactive within | Source |
|---|---|---|---|---|
| Boxer shorts | 10 / 11 | Dance mandiya: stretch p95 22.8% | 5 / 11 (stretch p95 up to 28.6%) | GARMENT_LIBRARY_UNDERWEAR.md, CTest `test_boxer_shorts_motion_cloth` |

Per-clip values: GARMENT_LIBRARY_UNDERWEAR.md.

**No other new garment exists yet.** Briefs, boxer briefs, the camisole, swimwear, casual tops and dresses, the traditional families and the uniform family were not implemented, so they have no motion results (GARMENT_LIBRARY_IMPLEMENTATION_PLAN.md).

**Idle** was not run separately. The test's clips are the 11 ZD_ECN motions, and each starts with a crossfade from the fitting pose.

## 2026-11-10 (later): fitted-state stretch (reported, not gated)

Stretch p95 over the flat pattern (gated) and over the fitted state (reported):

| Garment | Mode | Clips within all limits | Worst stretch p95, flat-pattern / fitted-state |
|---|---|---|---|
| Boxer shorts | Accurate | 10 / 11 (Dance mandiya waived, stretch) | 22.8% / 22.8% (Dance mandiya) |
| Boxer shorts | Interactive | 5 / 11 | 28.6% / 27.1% (Jump) |
| Denim shorts (existing, for comparison) | Accurate | 9 / 11 | 26.0% / 23.5% (Dance mandiya) |
| Denim shorts | Interactive | 6 / 11 | 26.0% / 23.3% (Dance mandiya) |

Analysis: GARMENT_LIBRARY_UNDERWEAR.md (dated section).

**Denim shorts Accurate:** 9 of 11 clips are within all limits. The two exceptions are both named waivers:

- Dance mandiya: stretch;
- Spin: penetration fraction.

So the gated test passes.

## 2026-11-10 (briefs)

| Garment | Mode | Clips within all limits | Named exceptions | Worst stretch p95, flat / fitted-state |
|---|---|---|---|---|
| Briefs | Accurate (gated) | 10 / 11 strict | Spin: penetration fraction 2.19% (waived; not strict) | 19.6% / 19.1% (Jump), 19.6% / 19.3% (Dance turn) |
| Briefs | Interactive (reported) | 6 / 11 | — | 34.5% / 34.2% (Jump) |

Per-clip values: BRIEFS_IMPLEMENTATION_AND_VALIDATION.md, section 6.

## 2026-11-11: boxer briefs

**Not motion-tested.** The fit stretch gate is not met (BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md). No row.

## 2026-11-12: boxer briefs

**Still not motion-tested.** The blunt-tipped gusset experiment did not bring the fit under the 10% gate (BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 6), so the 11-clip matrix was not run. No row.

## 2026-11-12 (later): boxer briefs

Still not motion-tested: crotch-curve reshaping did not bring the fit under the 10% gate.

## 2026-11-12: boxer briefs

Still not motion-tested. The asymmetry audit found no construction defect, and no adopted sizing change meets the fit gate, so motion was not permitted.

## 2026-11-12: boxer briefs, gusset-width experiment

Still not motion-tested. No gusset-width candidate meets the fit gate, so motion was not permitted.

## 2026-11-12: boxer briefs, first motion run

The boxer briefs fit passes since the centre waist extension (BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 10), so motion was run. CTest: `test_boxer_briefs_motion_cloth`.

| Garment | Mode | Clips within all limits | Worst stretch p95, flat-pattern / fitted-state | Other limits |
|---|---|---|---|---|
| Boxer briefs | Accurate (gated) | **0 / 11**: stretch above 20% in every clip, no waiver | 21.6–28.0% (Pop hits / Spin) / 20.4–27.7% | Spin penetrating 39 / 1090 (3.6%, limit 2%), depth ≤ 7.9 mm, seam gap ≤ 9.9 mm |
| Boxer briefs | Interactive (reported) | 0 / 11 | 22.1–34.7% / 21.5–34.7% | Spin 42 / 1090 penetrating, seam gap ≤ 13.5 mm |

- **Comparison:** the previous construction (extension 0, fit failing, compared with `skipFitStretchGate`) is worse in every Accurate clip: 24.1–29.5%.
- **Status:** motion-tested, **not motion-validated**.

## 2026-11-12 (latest): boxer briefs, motion failure investigation

- **Root cause (per-frame diagnostics):** in every clip the stretch p95 rises from 8.7% (fitted) to 19.3-20.1% during the 0.5 s crossfade and stays there; the peaks (21.6-28.0% Accurate) come later, during the clip motion. Crossfading into static targets separates the causes: the fitting pose itself 10.0%, the A-pose 13.3%, **the ZD_ECN clips' common first frame 18.9-20.3%** (0.5 s or 3 s crossfade alike). That stance has about 29 degrees of hip flexion, bent knees (pelvis 10 cm lower) and 11-17 degrees of abduction. The destination stance, not the transition or the legs-apart fitting pose, accounts for 19-20 points; motion adds 2-8.
- **Fitting-pose candidates** (hip abduction 0.20 / 0.15 / 0.10 rad instead of 0.25, nothing else changed): all **fail the fit test** (p95 10.43 / 11.06 / 12.07% in normal order; hem-band stand-off above 30 mm at 0.15 and 0.10), because the shared trouser placement assumes 0.25 rad. Rejected. A diagnostic motion screen of the 0.20 pose with the fit gate skipped changed the representative clips by only -1.6 to +0.8 points.
- **Spin penetration** (39 / 1090, 3.6%, depth <= 7.9 mm): a sustained cluster at t = 1.18-2.32 s, peak 1.62 s, on the front-left panel near centre front, the gusset's front tip and the inner left hem band, against the pelvis and left thigh (left groin crease) while the hip flexes during the turn. A taut panel spans the concave crease. Not the transition, not suppressed, not waived.
- **Decision:** stop. No limit, waiver, solver, material, crossfade or construction change. The boxer briefs remain fit-approved, motion-tested and **not motion-validated**. A separate material-model investigation (measured cotton/elastane knit, motion-stretch policy for close-fit knits, elastic bindings) is proposed, not started.
- **Code:** diagnostic options only. `MotionClothHarness.h` gains `RunOptions::fitPose` and `RunOptions::crossfadeSeconds` (defaults unchanged), `legsApartPose`, `holdFitPose` and a `poseCollider` overload. `test_new_garment_motion_cloth` and `test_boxer_briefs_garment` gain diagnostic keys; the registered runs use none.
- **Regression:** after a full rebuild, focused CTest: test_trouser_garments, test_boxer_briefs_garment, test_briefs_garment, test_motion_metrics, test_boxer_shorts_motion_cloth, test_briefs_motion_cloth and desktop_smoke pass; test_boxer_briefs_motion_cloth fails as before (11 / 11 Accurate, identical numbers). Fingerprints unchanged. The full suite has not been run on this state.

BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 11.
