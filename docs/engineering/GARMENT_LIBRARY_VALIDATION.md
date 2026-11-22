# Garment Library: Validation

Status on 2026-11-10.

## Build and full test run

| | |
|---|---|
| Source | HEAD `b71701f` plus the uncommitted working tree; nothing committed |
| Build directory | `build-garment-expansion`, new and clean, inside the repository, a real directory |
| Configure | `cmake -S . -B build-garment-expansion -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_COMPILER=D:/mingw64/bin/c++.exe -DCMAKE_C_COMPILER=D:/mingw64/bin/gcc.exe -DCMAKE_MAKE_PROGRAM=D:/mingw64/bin/mingw32-make.exe`: rc 0 |
| Build | `cmake --build build-garment-expansion -j 6`: rc 0. Incremental rebuilds after each change: rc 0 |
| Tests registered | 60 (58 before this phase; added `test_boxer_shorts_motion_cloth` and `test_school_uniform_tie_clip_jump`) |
| CTest | `ctest --test-dir build-garment-expansion -E test_backend_client_live_server --timeout 14400 -j 3 --output-on-failure -V` |
| Result | **rc 0: 59 of 59 passed, 0 failed, 0 not run; 6,265 s.** `test_backend_client_live_server` is excluded, as registered `DISABLED` |
| Python | Not run: no Python code was changed in this phase. `python/providers/parametric_provider.py` shows a whitespace-only change that predates this phase and is not part of it |

Tests of particular interest, all passed:

| Test | Time |
|---|---|
| `test_layered_outfit` (a historical failure, checked on the current source) | 234 s |
| `test_school_uniform_motion_cloth` (22 runs, 0 failures, **no waivers**) | 2,538 s |
| `test_school_uniform_tie_clip_jump` | 236 s |
| `test_school_uniform_rollup` | 1,144 s |
| `test_school_uniform_pattern`, `_fitting`, `_tie`, `_rendering` | |
| `test_layer_penetration_classifier` | |
| `test_boxer_shorts_motion_cloth` | 380 s |
| `desktop_smoke` | 31 s |

The jeans, shorts, blouse, set-in tee, revised skirt, saree, draped textile and footwear-independent garment tests all passed, so there is no regression in the existing garments.

## School uniform (from the CTest run)

- **Accurate, 11 of 11 clips within every limit (strict):**
  - depth at most 7.86 mm, seam gap at most 2.55 mm, stretch p95 at most 14.8%;
  - confirmed tie crossings 0 in every clip, with no waiver;
  - knot × neck and blade × face 0;
  - knot drift at most 8.79 mm;
  - step time 457–560 ms (the run was parallel, `-j 3`).
- **Jump:** the standard tie still rises above the neck in 13 of 231 frames (swing 165.4°). Visual limitation, reported.
- **Tie clip option, Accurate Jump:** 0 frames above the neck, 0 crossings, swing 56.2°.
- **Interactive** (reported, not gated): within the general limits on 10 of 11 clips.
  - **Pose point:** a one-frame seam gap of **18.40 mm** (left sleeve cap to back armscye, t = 0.667 s, end of the crossfade). With the previous detect margin it was 1.07 mm, so this is a regression from the tie change (SCHOOL_UNIFORM_RELIABILITY_FINAL.md).
  - **Jump:** 1 tie crossing (2.4%), with the blade over the shoulder.
- **Hand/arm–skirt intersection frames** (contacts off, reported), Accurate:

| Clip | Frames |
|---|---|
| Walk | 92 |
| Jump | 14 |
| Squat | 51 |
| Spin | 106 |
| Dance step | 56 |
| Dance mandiya | 130 |
| Dance turn | 30 |
| Moonwalk | 168 |
| Pop hits | 31 |
| Pose point | 7 |
| Toe stand | 20 |

## Boxer shorts (from the CTest run)

- **Accurate:** within every limit on 10 of 11 clips. Dance mandiya fails stretch p95 only (22.8%), **waived and named; not a strict pass**.
  - depth at most 7.07 mm, seam gap at most 2.11 mm;
  - step time 63–100 ms.
- **Interactive** (reported): within limits on 5 of 11 clips, with stretch p95 up to 28.6%.
- **Visual:** fitted state front and back (`images/garment_library/boxer_shorts_front.png`, `_back.png`, `manifest.csv`). Loose leg, waistband visible, no visible penetration. Motion frames were not captured.

## 2026-11-10 (later): reliability follow-up

| | |
|---|---|
| Source | HEAD `b71701f` plus the working tree. New in this follow-up: `MotionClothHarness.h` (the reported `stretch_fit_p95_worst`), and `test_new_garment_motion_cloth.cpp` (diagnostic `strain-panels` and style overrides; the registered test is unchanged in behaviour) |
| Build | `cmake --build build-garment-expansion -j 6`: rc 0. The same clean directory and configure command as above |
| CTest | `ctest --test-dir build-garment-expansion -E test_backend_client_live_server --timeout 14400 -j 3 --output-on-failure -V` |
| Result | **rc 0: 59 of 59 passed, 0 failed, 0 not run; 6,513 s.** The live-server test is excluded by the established convention (registered `DISABLED`) |
| Python | Not run: no Python source changed. The pre-existing whitespace change is untouched |
| Desktop smoke | `desktop_smoke` passed (32 s) |

Every motion test reports 0 gated failures: school uniform (22 runs), the tie-clip Jump test, boxer shorts (Dance mandiya stretch waiver), shorts, jeans, blouse, set-in tee, revised skirt, both sarees, draped textiles. `test_layered_outfit` passed (247 s).

The added metric is reported only. No limit, waiver or gate changed.

## 2026-11-10 (briefs)

The briefs: BRIEFS_IMPLEMENTATION_AND_VALIDATION.md.

| Test | Result |
|---|---|
| `test_briefs_garment` (new) | Passes: construction, 5 variants, fit |
| `test_motion_metrics` (new) | Passes: fitted-state metric semantics |
| `test_briefs_motion_cloth` (new) | Accurate gated with `Limits{}` plus one named waiver (Spin, penetration fraction 2.19%); Interactive reported |

**Accurate:** 10 / 11 strict. **Interactive:** 6 / 11 within (Jump 34.5%, Spin 21.0%, Dance step 22.2%, Dance mandiya 20.2%, Dance turn 21.6% stretch).

**Shared harness changes:**

- `fitStateStretchP95` was factored out of `run()`, with identical arithmetic.
- `test_new_garment_motion_cloth`'s clip filter now applies only after `strain-panels`, and never to a `key=value` argument. Before, a second override was silently taken as a clip filter.
- The fit-stage stretch gate is 15% for `briefs` only; the other garments keep 10%.

The registered behaviour of the jeans, shorts, blouse and boxer shorts is unchanged.

Full CTest: see the final dated row in PROJECT_STATE.md.

## 2026-11-11: boxer briefs and regression fingerprints

| Test | Result |
|---|---|
| `test_boxer_briefs_garment` | **Fails**: fitted stretch p95 0.1154 ≥ 0.10. Every construction check and every other fit check passes |
| `test_briefs_garment` | Passes; fingerprint `e6f4518c261e93ce` unchanged |
| `test_trouser_garments` | Passes; fingerprints jeans `04db991ff4072682`, shorts `22c24e1fcb6feab2`, boxer shorts `bcd8dbe822ed2361`, unchanged |

These were built incrementally in `build-main-post-merge`.

**The full suite has not been run on this state.** The last full result, 96/96, is on the integrated baseline before the boxer briefs work (POST_MERGE_BASELINE_2026-11-11.md).

## 2026-11-12: blunt-tipped gusset experiment

Incremental build of everything in `build-main-post-merge` (rc 0), then CTest on the focused set:

| Test | Result |
|---|---|
| `test_boxer_briefs_garment` | **Fails**, unchanged reason: fitted stretch p95 0.1154 ≥ 0.10. Default diamond fingerprint `c47af73500963583` unchanged. New construction checks pass: blunt tips at 2, 3 and 4 cm (27 seams), and the tip-width validation |
| `test_briefs_garment` | Passes; `e6f4518c261e93ce` unchanged |
| `test_trouser_garments` | Passes; jeans, shorts and boxer-shorts fingerprints unchanged |
| `desktop_smoke`, `desktop_footwear_smoke` | Pass |

- The hexagon fit measurements are in BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 6. All were measured worse than the diamond.
- Boxer-shorts motion was not re-run: the boxer-shorts build is bit-identical (fingerprint above), and `TrouserGarments` was not touched this round.
- **The full suite has not been run on this state.**

## 2026-11-12 (later): crotch-curve experiment

- `test_boxer_briefs_garment` was rebuilt with the crotch-curve style keys and regional diagnostics. The default build is unchanged (fingerprint `c47af73500963583`), and the test still fails only on fitted stretch p95 0.1154.
- Variant measurements: BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 7.
- No shared code was changed: `TrouserPatternGenerator` and `TrouserGarments` are untouched this round.
- The full suite has not been run on this state.

## 2026-11-12: boxer briefs asymmetry audit and sizing

- `test_boxer_briefs_garment` gained diagnostic keys and a region count of the edges above 10%:
  - `mirrorAudit`, `swapSides`, `symMesh`, `reverseOrder`, `fitSteps`;
  - `METRIC fit_tail_regions`.

  The registered run uses none of the keys. The default build is unchanged (fingerprint `c47af73500963583`), and the test still fails only on fitted stretch p95 0.1154.
- **Measurement finding:** the fitted p95 of the same garment ranges from 10.8% to 12.0% with the solver's processing order and the mesh of mirrored panels. `SewnGarmentBuilder` anchors each panel's interior lattice at its box corner, so mirrored panels are meshed differently. Neither the solver nor the builder was changed. Candidate comparisons should be run in both orders; the gate is evaluated on the default order only.
- **Fit gate:** no sizing candidate was adopted. The gate is still not met. BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 8.
- **Regression:** `test_briefs_garment` and `test_trouser_garments` fingerprints unchanged; the full suite has not been run on this state.

## 2026-11-12: boxer briefs gusset-width experiment

- **Test additions to `test_boxer_briefs_garment`:**
  - Three construction variants at the default gusset width, with thigh ease at the default, +2% and +4%. Each must give 8 panels, 23 seams, 3 openings and no unintended or non-manifold edges, and solve to the requested width (±0.2 mm) at an unchanged centre length.
  - The default width at the default ease must reproduce the default inseam cut (±0.1 mm).
  - An unreachable width (30 cm) must be rejected by `validate()`.
  - The `gussetWidth` key is accepted on the command line (diagnostic only).
  - The existing `wider_gusset` variant now clears `gussetWidth` so that its inseam cut is not overridden.
- **Registered run:** unchanged. It still fails only on fitted stretch p95 0.1154, fingerprint `c47af73500963583`.
- **Fit gate:** six candidates (thigh 6% and 8%; gusset width following the cuts, held at 8.9 cm, or 9.5 cm), each run in both processing orders. None is below 10% in either order. BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 9.

## 2026-11-12: boxer briefs waist/hip investigation

**`test_boxer_briefs_garment`:**

- New diagnostic keys `waistAudit`, `gravityScale` and `mesh`. The registered run uses none of them.
- New checks on the registered run:
  - the previous construction (extension 0) still builds cleanly, with fingerprint `c47af73500963583`;
  - its side length and waist girth equal the new default's;
  - the centre raises are larger.
- The test **passes**: fitted p95 0.0929, new default fingerprint `40462b5dfd4e413a`.

**`test_new_garment_motion_cloth`:**

- New garment `boxer_briefs`, registered as `test_boxer_briefs_motion_cloth`, with no known limitations.
- Diagnostic keys `centreFrontExtension`, `centreBackExtension` and `skipFitStretchGate`. The last is used only to compare the previous construction, whose fit fails.
- The registered test **fails**, on stretch in every Accurate clip and the penetrating fraction in Spin.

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
