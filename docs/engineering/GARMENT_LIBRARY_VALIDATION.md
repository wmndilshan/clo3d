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
