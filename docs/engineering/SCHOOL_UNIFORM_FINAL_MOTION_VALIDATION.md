# School Uniform: Final Motion Validation

Current results: the 2026-11-10 (fourth phase) section below; earlier sections are kept as recorded. Status of the original text: 2026-11-08, second phase. Configuration: **exterior collision** (`SchoolUniformConfig::Collision::Exterior`, the default) with tie/head triangle contacts on and hand contacts off. Everything else is unchanged: closed placket, 32 cm tie, 12 iterations, 8 (Accurate) and 4 (Interactive) substeps, every limit, the known list and the 10% crossing ceiling.

Sources:

- **Matrix**: `diagnostic_school_uniform_motion` on the final binary, Accurate, all 11 ZD_ECN clips, in each of the three collision modes (33 runs, `--collision legacy|arm-side|exterior`). Same fit, clip and initialisation.
- **Test**: `test_school_uniform_motion_cloth` in the full CTest run on the final source (Accurate and Interactive, section 3).
- **Captures**: `images/school_uniform_motion_review_v2/` (83, `manifest.csv`).

## 2026-11-10 (fourth phase): final reliability pass, clean build

Changes on top of the third phase (`SCHOOL_UNIFORM_FINAL_TIE_RELIABILITY.md`):

- **Crossing confirmation.** A tie crossing must also be covered by the frock: an odd number of frock layers on the outward ray (`TieMonitor::confirmCovered`). Most of the earlier "real" crossings were a tie beside the garment or in front of the collar. The definition change is covered by a controlled test (`test_layer_penetration_classifier`, "covered vs beside").
- **Knot follower contact.** The knot follower's head/neck contact is no longer capped at 2 mm per application (`followerMaxStep = 0`). Interactive Spin knot × neck went from 11 to 0.
- **Waiver list narrowed** from 10 clips to 3 (Jump, Spin, Dance mandiya). Limits and the 10% ceiling are unchanged. Hand contacts stay off.

**Clean verification build.** `build-school-uniform-final` inside the repository, a real directory (not a link).

- Configure: `cmake -S . -B build-school-uniform-final -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_COMPILER=D:/mingw64/bin/c++.exe -DCMAKE_C_COMPILER=D:/mingw64/bin/gcc.exe -DCMAKE_MAKE_PROGRAM=D:/mingw64/bin/mingw32-make.exe`
- Full build rc = 0. 250 binaries (`.exe`, `.dll`, `.a`, `.obj`) were scanned; none is zero-filled.

**Full CTest** (`ctest -E test_backend_client_live_server`): **57 of 57 passed**, 15,106 s, sequential.

- `test_school_uniform_motion_cloth`: 22 runs, 0 failures.
- `test_school_uniform_rollup`: Mandiya 34.6 mm, Jump 46.1 mm, Spin 34.7 mm; yaw at most 9.8°; legacy control 224.2 mm.
- `desktop_smoke` passed.
- The desktop smoke test was also run alone, rc = 0 for the default garment and for `--garment school_uniform` (seam gap 0.002 mm, 0/3796 inside the body).

**Strict passes against waivers (Accurate):**

- Every general limit holds on all 11 clips: depth at most 7.52 mm, seam gap at most 2.76 mm, stretch p95 at most 14.7%, knot drift at most 8.66 mm.
- The 2% tie crossing limit is met strictly on 8 clips: Walk, Squat, Dance step, Dance turn, Moonwalk, Pop hits, Pose point and Toe stand.
- **Jump (1 of 42), Spin (1 of 42) and Dance mandiya (2 of 42) exceed it.** They are within only under their waiver, up to the 10% ceiling, and are not strict passes. Jump and Mandiya are genuine one-frame crossings, 1.3 and 3.6 mm deep. Spin's is a parity artifact at the open hem, still counted.
- Knot × neck and blade × face: 0 in all 11 clips, gated.

**Interactive** (reported): within every general and tie limit on all 11 clips. Crossings 0, knot × neck 0, blade × face 0.

In the tables, "All limits" is the test's combined verdict, general and tie. Where it says "exceeds", only the tie crossing limit fails.

#### Test, Accurate

| Clip | Penetrating | Depth mm | Worst gap mm | Stretch p95 | Arm-skirt frames | Crossing (confirmed / classifier / uncovered) | Knot x neck | Blade x face | Knot drift mm | Swing deg | Step ms | All limits | Tie limits |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 4/3796 | 2.78 | 1.70 | 11.7% | 74/292 | 0(0.0%) / 4 / 0 | 0 | 0 | 8.37 | 40.2 | 463.0 | within | within |
| Jump | 0/3796 | 0.00 | 1.44 | 12.8% | 2/231 | 1(2.4%) / 4 / 0 | 0 | 0 | 8.64 | 164.6 | 446.7 | **exceeds** | **exceeds** |
| Squat | 5/3796 | 4.69 | 1.72 | 12.6% | 52/255 | 0(0.0%) / 4 / 0 | 0 | 0 | 8.25 | 72.8 | 465.6 | within | within |
| Spin | 13/3796 | 3.67 | 1.79 | 12.9% | 84/231 | 1(2.4%) / 8 / 8 | 0 | 0 | 7.60 | 75.4 | 443.4 | **exceeds** | **exceeds** |
| Dance step | 0/3796 | 0.00 | 2.20 | 11.7% | 38/292 | 0(0.0%) / 1 / 0 | 0 | 0 | 7.80 | 46.7 | 410.4 | within | within |
| Dance mandiya | 2/3796 | 3.21 | 1.87 | 14.7% | 82/292 | 2(4.8%) / 7 / 0 | 0 | 0 | 8.54 | 61.0 | 429.5 | **exceeds** | **exceeds** |
| Dance turn | 0/3796 | 0.00 | 1.75 | 11.9% | 7/262 | 0(0.0%) / 1 / 0 | 0 | 0 | 7.94 | 44.6 | 415.2 | within | within |
| Moonwalk | 3/3796 | 7.52 | 2.76 | 11.9% | 162/292 | 0(0.0%) / 1 / 0 | 0 | 0 | 8.66 | 27.7 | 465.4 | within | within |
| Pop hits | 0/3796 | 0.00 | 1.47 | 11.9% | 6/292 | 0(0.0%) / 3 / 0 | 0 | 0 | 7.47 | 40.6 | 426.2 | within | within |
| Pose point | 0/3796 | 0.00 | 1.36 | 10.4% | 10/231 | 0(0.0%) / 2 / 0 | 0 | 0 | 7.80 | 26.7 | 419.8 | within | within |
| Toe stand | 0/3796 | 0.00 | 1.86 | 10.7% | 28/231 | 0(0.0%) / 1 / 0 | 0 | 0 | 7.37 | 26.9 | 444.1 | within | within |

#### Test, Interactive

| Clip | Penetrating | Depth mm | Worst gap mm | Stretch p95 | Arm-skirt frames | Crossing (confirmed / classifier / uncovered) | Knot x neck | Blade x face | Knot drift mm | Swing deg | Step ms | All limits | Tie limits |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 2/3796 | 1.43 | 1.57 | 14.5% | 77/292 | 0(0.0%) / 1 / 0 | 0 | 0 | 9.02 | 39.2 | 223.0 | within | within |
| Jump | 0/3796 | 0.00 | 1.87 | 18.9% | 1/231 | 0(0.0%) / 2 / 0 | 0 | 0 | 7.48 | 157.2 | 216.0 | within | within |
| Squat | 3/3796 | 3.65 | 3.05 | 14.2% | 55/255 | 0(0.0%) / 1 / 0 | 0 | 0 | 7.80 | 26.7 | 224.4 | within | within |
| Spin | 18/3796 | 5.02 | 1.80 | 18.7% | 105/231 | 0(0.0%) / 4 / 4 | 0 | 0 | 8.62 | 69.3 | 216.6 | within | within |
| Dance step | 0/3796 | 0.00 | 2.21 | 18.5% | 43/292 | 0(0.0%) / 3 / 0 | 0 | 0 | 8.39 | 53.3 | 200.3 | within | within |
| Dance mandiya | 2/3796 | 2.42 | 1.71 | 17.7% | 122/292 | 0(0.0%) / 9 / 0 | 0 | 0 | 8.06 | 46.1 | 207.9 | within | within |
| Dance turn | 0/3796 | 0.00 | 1.59 | 15.8% | 9/262 | 0(0.0%) / 9 / 0 | 0 | 0 | 8.18 | 44.9 | 200.0 | within | within |
| Moonwalk | 4/3796 | 6.28 | 1.88 | 14.6% | 155/292 | 0(0.0%) / 1 / 0 | 0 | 0 | 6.91 | 25.5 | 222.6 | within | within |
| Pop hits | 0/3796 | 0.00 | 1.86 | 15.5% | 1/292 | 0(0.0%) / 5 / 0 | 0 | 0 | 6.02 | 24.8 | 209.7 | within | within |
| Pose point | 0/3796 | 0.00 | 1.07 | 12.8% | 1/231 | 0(0.0%) / 0 / 0 | 0 | 0 | 3.45 | 21.5 | 209.7 | within | within |
| Toe stand | 0/3796 | 0.00 | 1.56 | 13.3% | 11/231 | 0(0.0%) / 0 / 0 | 0 | 0 | 3.39 | 22.9 | 213.5 | within | within |

Hand–skirt intersections remain with hand contacts off (Accurate 2–162 frames per clip): `SCHOOL_UNIFORM_HAND_SKIRT_FINAL_ANALYSIS.md`. The Jump blade swings up to 164.6° in front of the collar with no head or neck intersection. It is reported as a visual limitation.

#### Captures

`images/school_uniform_motion_review_v4/`: all 11 clips, from the `build-school-uniform-final` desktop binary, front camera, Accurate, with `manifest.csv`.

- Frame choice as in v3, plus the tie events of the final matrix: Jump simulated frames 59–61, 66 and 72 (crossing and swing), Spin 116–118, Dance mandiya 244–246.
- v2 and v3 are kept unchanged.
- **Event frames do not line up with the measured events.** The app's clip clock is offset from the diagnostic's, and in Jump and Spin it loops. The added frames (e.g. `jump_a322-324`, `spin_a379-381`, `dance_mandiya_a507-509`) show the tie hanging normally, so the measured one-frame crossings are not confirmed visually.
- **The Jump swing is visible:** `jump_a275_t1.20` and `jump_a467_t1.03`. The blade flies up and covers the face from the front camera. It is measured in front of the face, with head clearance at least 7.7 mm and 0 blade × face pairs. **It is a prominent visual defect**, not an intersection.

## 2026-11-09 (third phase): tie fixes, historical

Configuration: as below, plus three changes.

- The tie knot takes part in body contact (`kinematicFollowersInContacts`).
- Tie/frock layer contacts are solved in the iterations (`collision.layerInIterations`).
- Tie crossings are confirmed by layer parity (`SCHOOL_UNIFORM_TIE_REMAINING_FAILURES.md`).

Hand contacts are off. Limits, ceiling and known list are unchanged.

**Full CTest on the final source** (`b71701f`; the documents of this phase are uncommitted), `-E test_backend_client_live_server -j 3`: exit code 8, 56 of 57 passed, 5,996 s.

- **`test_school_uniform_motion_cloth` passes:** 22 runs, 0 failures. This is the first time it passes.
- **`test_school_uniform_rollup` passes:** Mandiya 34.6 mm, Jump 46.5 mm, Spin 34.7 mm; yaw at most 10.2°. The legacy control is 224.2 mm, and the repeat is bitwise identical.
- **The one failure was `test_school_uniform_rendering`, `BAD_COMMAND`.** Its executable was zero-filled by an interrupted build. Rebuilt from its object and rerun alone (`ctest -R ^test_school_uniform_rendering$`), it passed in 4.4 s. No other artifact in the build tree was corrupt (scanned).

**Strict passes against waivers (Accurate):** every general limit holds on all 11 clips. The tie crossing limit (2%) is met on 9 of 11 clips. Jump (1 of 42, 2.4%) and Spin (3 of 42, 7.1%) are within only under their unchanged waivers, up to the 10% ceiling, and both are real crossings. Knot × neck and blade × face: 0 in all 11 clips, gated.

**Interactive** (reported, not gated): within every general limit on all 11 clips. Spin's crossing is 5 of 42 (11.9%) and its knot × neck is 11 pairs. These are not met in Interactive.

#### Diagnostic matrix, Accurate (the same configuration; reference depth by winding number)

| Clip | Waist rise mm | Bodice yaw deg | Penetrating (metric) | Depth mm (metric) | Inside (reference) | Depth mm (reference) | Worst gap mm | Stretch p95 | Arm-skirt frames | Tie crossing (confirmed / classifier) | Knot x neck | Blade x face | Knot drift mm | Step ms |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 34.6 | 17 | 4/3796 | 2.78 | 4 | 2.78 | 1.70 | 11.5% | 69/292 | 0(0.0%) / 4 | 0 | 0 | 8.38 | 587.2 |
| Jump | 46.5 | 4 | 0/3796 | 0.00 | 0 | 0.00 | 1.88 | 13.5% | 1/231 | 1(2.4%) / 2 | 0 | 0 | 9.03 | 572.7 |
| Squat | 34.7 | 4 | 4/3796 | 4.69 | 4 | 4.69 | 1.72 | 12.0% | 55/255 | 0(0.0%) / 5 | 0 | 0 | 8.19 | 597.9 |
| Spin | 34.7 | 12 | 13/3796 | 4.56 | 13 | 4.56 | 1.93 | 13.5% | 75/231 | 3(7.1%) / 3 | 0 | 0 | 7.72 | 570.8 |
| Dance step | 38.1 | 8 | 0/3796 | 0.00 | 0 | 0.00 | 2.27 | 12.0% | 51/292 | 0(0.0%) / 2 | 0 | 0 | 7.63 | 479.0 |
| Dance mandiya | 34.6 | 4 | 1/3796 | 3.21 | 1 | 3.21 | 1.87 | 14.7% | 134/292 | 0(0.0%) / 7 | 0 | 0 | 8.57 | 503.4 |
| Dance turn | 34.6 | 15 | 0/3796 | 0.00 | 0 | 0.00 | 1.48 | 11.9% | 52/262 | 0(0.0%) / 1 | 0 | 0 | 7.68 | 488.2 |
| Moonwalk | 34.7 | 17 | 6/3796 | 6.04 | 6 | 7.99 | 9.51 | 12.3% | 177/292 | 0(0.0%) / 1 | 0 | 0 | 8.45 | 542.2 |
| Pop hits | 37.7 | 25 | 0/3796 | 0.00 | 0 | 0.00 | 1.92 | 11.7% | 55/292 | 0(0.0%) / 3 | 0 | 0 | 7.52 | 479.0 |
| Pose point | 36.4 | 15 | 0/3796 | 0.00 | 0 | 0.00 | 1.38 | 10.5% | 15/231 | 0(0.0%) / 2 | 0 | 0 | 8.14 | 472.9 |
| Toe stand | 34.7 | 29 | 0/3796 | 0.00 | 0 | 0.00 | 1.86 | 10.7% | 28/231 | 0(0.0%) / 1 | 0 | 0 | 7.37 | 499.7 |

Moonwalk's seam gap rose with the knot contacts and layer iterations (1.57 to 9.51 mm). It is within 15 mm. Hand-skirt intersections remain (1-177 frames per clip): `SCHOOL_UNIFORM_HAND_SKIRT_CONTACT_FEASIBILITY.md`.

#### Test, Accurate (8 substeps, 12 iterations)

| Clip | Frames | Penetrating | Depth mm | Max gap mm | Waist | Sleeve | Collar | Other | Waist rise mm | Stretch p95 | Max stretch | Max speed m/s | Step ms | General limits |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 292 | 4/3796 | 2.78 | 1.70 | 1.44 | 1.70 | 0.03 | 1.70 | 34.6@0.12s | 11.5% | 444% | 26.17 | 760.4 | within |
| Jump | 231 | 0/3796 | 0.00 | 1.88 | 1.19 | 1.80 | 0.03 | 1.88 | 46.5@1.38s | 13.5% | 381% | 17.89 | 677.2 | within |
| Squat | 255 | 4/3796 | 4.69 | 1.72 | 0.99 | 1.67 | 0.00 | 1.72 | 34.7@0.12s | 12.0% | 478% | 35.19 | 572.5 | within |
| Spin | 231 | 13/3796 | 4.56 | 1.93 | 1.46 | 1.93 | 0.00 | 1.48 | 34.7@0.12s | 13.5% | 783% | 37.05 | 520.6 | within |
| Dance step | 292 | 0/3796 | 0.00 | 2.27 | 0.96 | 1.43 | 0.01 | 2.27 | 38.2@1.02s | 12.0% | 264% | 11.66 | 459.5 | within |
| Dance mandiya | 292 | 1/3796 | 3.21 | 1.87 | 1.39 | 1.64 | 0.02 | 1.87 | 34.6@0.12s | 14.7% | 761% | 52.37 | 474.8 | within |
| Dance turn | 262 | 0/3796 | 0.00 | 1.48 | 0.88 | 1.48 | 0.03 | 0.92 | 34.6@0.12s | 11.9% | 203% | 17.60 | 481.3 | within |
| Moonwalk | 292 | 6/3796 | 6.04 | 9.51 | 1.24 | 7.15 | 0.01 | 9.51 | 34.7@0.12s | 12.3% | 476% | 38.28 | 513.7 | within |
| Pop hits | 292 | 0/3796 | 0.00 | 1.92 | 1.10 | 1.56 | 0.02 | 1.92 | 37.7@1.88s | 11.7% | 440% | 48.38 | 486.5 | within |
| Pose point | 231 | 0/3796 | 0.00 | 1.38 | 1.20 | 1.38 | 0.00 | 1.38 | 36.4@2.37s | 10.5% | 406% | 31.07 | 509.4 | within |
| Toe stand | 231 | 0/3796 | 0.00 | 1.86 | 1.49 | 1.65 | 0.01 | 1.86 | 34.7@0.12s | 10.7% | 367% | 27.77 | 539.4 | within |

| Clip | Knot drift mm | Crossing (worst frame) | Frames with crossing | Final frame | Crossing depth mm | On panel (bodice/sleeve/skirt/collar) | Opening | Ambiguous | Inside body | Tie speed m/s | Swing deg | Tie limits |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 8.38@2.78s | 0(0.0%)@0.00s | 0/292 | 0 | 0.0 | 0/0/0/0 | 0 | 5 | 0 | 2.13 | 40.2 | within |
| Jump | 9.03@1.40s | 1(2.4%)@1.15s | 1/231 | 0 | 6.1 | 1/0/0/0 | 32 | 5 | 0 | 10.51 | 163.7 | **exceeds** |
| Squat | 8.19@2.50s | 0(0.0%)@0.00s | 0/255 | 0 | 0.0 | 0/0/0/0 | 0 | 5 | 0 | 4.79 | 33.7 | within |
| Spin | 7.72@2.32s | 3(7.1%)@2.13s | 13/231 | 0 | 57.0 | 2/0/1/0 | 0 | 5 | 0 | 5.48 | 78.7 | **exceeds** |
| Dance step | 7.63@1.73s | 0(0.0%)@0.00s | 0/292 | 0 | 0.0 | 0/0/0/0 | 0 | 5 | 0 | 8.00 | 46.6 | within |
| Dance mandiya | 8.57@1.25s | 0(0.0%)@0.00s | 0/292 | 0 | 0.0 | 0/0/0/0 | 0 | 23 | 0 | 4.74 | 26.5 | within |
| Dance turn | 7.68@2.13s | 0(0.0%)@0.00s | 0/262 | 0 | 0.0 | 0/0/0/0 | 0 | 5 | 0 | 1.99 | 35.1 | within |
| Moonwalk | 8.45@3.63s | 0(0.0%)@0.00s | 0/292 | 0 | 0.0 | 0/0/0/0 | 0 | 5 | 0 | 3.27 | 28.0 | within |
| Pop hits | 7.52@3.20s | 0(0.0%)@0.00s | 0/292 | 0 | 0.0 | 0/0/0/0 | 0 | 5 | 0 | 2.20 | 33.9 | within |
| Pose point | 8.14@0.87s | 0(0.0%)@0.00s | 0/231 | 0 | 0.0 | 0/0/0/0 | 0 | 5 | 0 | 2.17 | 26.9 | within |
| Toe stand | 7.37@0.57s | 0(0.0%)@0.00s | 0/231 | 0 | 0.0 | 0/0/0/0 | 0 | 5 | 0 | 0.86 | 26.9 | within |

#### Test, Interactive (4 substeps, 12 iterations)

| Clip | Frames | Penetrating | Depth mm | Max gap mm | Waist | Sleeve | Collar | Other | Waist rise mm | Stretch p95 | Max stretch | Max speed m/s | Step ms | General limits |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 292 | 2/3796 | 1.43 | 7.79 | 1.02 | 7.79 | 0.00 | 7.76 | 5.9@0.18s | 14.5% | 404% | 17.85 | 280.6 | within |
| Jump | 231 | 0/3796 | 0.00 | 1.52 | 1.52 | 1.24 | 0.01 | 1.52 | 38.7@1.32s | 18.8% | 397% | 13.18 | 237.9 | within |
| Squat | 255 | 4/3796 | 3.65 | 1.21 | 1.18 | 1.21 | 0.00 | 1.21 | 5.9@0.18s | 14.2% | 410% | 18.19 | 246.8 | within |
| Spin | 231 | 14/3796 | 4.39 | 1.45 | 1.31 | 1.45 | 0.00 | 1.42 | 37.4@1.88s | 17.8% | 1019% | 28.94 | 234.9 | within |
| Dance step | 292 | 0/3796 | 0.00 | 2.21 | 0.88 | 1.22 | 0.01 | 2.21 | 30.0@0.67s | 18.5% | 236% | 11.76 | 216.4 | within |
| Dance mandiya | 292 | 2/3796 | 2.42 | 1.71 | 1.21 | 1.56 | 0.04 | 1.71 | 25.6@3.90s | 17.7% | 734% | 22.07 | 227.1 | within |
| Dance turn | 262 | 0/3796 | 0.00 | 1.26 | 0.01 | 1.26 | 0.02 | 1.24 | 21.5@0.67s | 16.1% | 212% | 10.37 | 221.2 | within |
| Moonwalk | 292 | 4/3796 | 6.28 | 1.88 | 0.98 | 1.88 | 0.00 | 1.36 | 5.9@0.18s | 14.6% | 432% | 16.77 | 242.8 | within |
| Pop hits | 292 | 0/3796 | 0.00 | 1.86 | 0.46 | 1.86 | 0.00 | 1.40 | 20.1@1.95s | 15.5% | 495% | 19.35 | 227.1 | within |
| Pose point | 231 | 0/3796 | 0.00 | 1.07 | 0.04 | 0.75 | 0.00 | 1.07 | 15.3@1.03s | 12.8% | 473% | 24.39 | 223.3 | within |
| Toe stand | 231 | 0/3796 | 0.00 | 1.56 | 0.00 | 1.54 | 0.03 | 1.56 | 9.7@1.17s | 13.3% | 355% | 18.33 | 231.6 | within |

| Clip | Knot drift mm | Crossing (worst frame) | Frames with crossing | Final frame | Crossing depth mm | On panel (bodice/sleeve/skirt/collar) | Opening | Ambiguous | Inside body | Tie speed m/s | Swing deg | Tie limits |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 9.21@2.17s | 0(0.0%)@0.00s | 0/292 | 0 | 0.0 | 0/0/0/0 | 0 | 3 | 0 | 3.07 | 37.8 | within |
| Jump | 7.47@0.87s | 1(2.4%)@1.08s | 7/231 | 0 | 12.8 | 0/0/0/1 | 33 | 7 | 0 | 7.96 | 158.7 | **exceeds** |
| Squat | 7.97@2.52s | 0(0.0%)@0.00s | 0/255 | 0 | 0.0 | 0/0/0/0 | 0 | 2 | 0 | 3.07 | 25.0 | within |
| Spin | 8.36@2.33s | 5(11.9%)@1.85s | 31/231 | 0 | 121.3 | 0/0/5/0 | 0 | 7 | 0 | 3.51 | 65.5 | **exceeds** |
| Dance step | 8.39@1.32s | 0(0.0%)@0.00s | 0/292 | 0 | 0.0 | 0/0/0/0 | 0 | 5 | 0 | 2.90 | 53.3 | within |
| Dance mandiya | 8.04@3.97s | 0(0.0%)@0.00s | 0/292 | 0 | 0.0 | 0/0/0/0 | 0 | 7 | 0 | 3.19 | 45.9 | within |
| Dance turn | 8.24@2.17s | 0(0.0%)@0.00s | 0/262 | 0 | 0.0 | 0/0/0/0 | 0 | 7 | 0 | 3.88 | 48.7 | within |
| Moonwalk | 6.91@1.02s | 0(0.0%)@0.00s | 0/292 | 0 | 0.0 | 0/0/0/0 | 0 | 2 | 0 | 3.07 | 25.5 | within |
| Pop hits | 6.02@3.52s | 0(0.0%)@0.00s | 0/292 | 0 | 0.0 | 0/0/0/0 | 0 | 3 | 0 | 3.07 | 24.8 | within |
| Pose point | 3.45@0.77s | 0(0.0%)@0.00s | 0/231 | 0 | 0.0 | 0/0/0/0 | 0 | 1 | 0 | 3.07 | 21.5 | within |
| Toe stand | 3.39@0.63s | 0(0.0%)@0.00s | 0/231 | 0 | 0.0 | 0/0/0/0 | 0 | 1 | 0 | 3.07 | 22.9 | within |

The Interactive Toe stand tie row was read from its own log line; the table generator picked up another test's line.

#### Captures

`images/school_uniform_motion_review_v3/`: 83 frames, the same frame choice as the second phase, from the final desktop binary, with `manifest.csv`. Also there:

- `closeup_toe_stand_tie_a270/271/272`: the former crossing frame. The tie hangs in front of the skirt gathers.
- `closeup_squat_knot_neck_a342`: the knot in the collar V, clear of the chin and neck.

The earlier sets (`_review/`, `_review_v2/`) are kept unchanged.

## 2026-11-08 (second phase), historical

## 1. Result

**`test_school_uniform_motion_cloth` fails on 1 of 22 runs: Accurate Toe stand, tie crossing 1 of 42 (2.4%) against the 2% limit.** Toe stand is not on the known list, and the list was not extended. Everything else is within:

- Every general limit (penetration fraction and depth, seam gap, stretch p95) on all 11 Accurate clips and all 11 Interactive clips. The earlier configuration failed 9 Accurate clips on depth.
- The 10% crossing ceiling on every waived Accurate clip (worst 9.5%).
- `test_school_uniform_rollup` **passes**: Mandiya 34.4 mm, Jump 49.8 mm, Spin 43.0 mm against the 100 mm guard; bodice yaw at most 25.8° against the 45° guard. The legacy control still rolls up (224.2 mm). The repeat is bitwise identical (0 of 3,803 particles differ).
- No non-finite particle in any run.

**Status: improved, but not motion-ready.** Not motion-ready because of the Toe stand failure, no clip meeting the 2% tie limit, hands still passing into the skirt, the knot crossing the neck, and the tie flying over the face in Jump.

## 2. Before and after, Accurate (matrix)

Each cell reads **legacy / arm-side rule / exterior**: the original hull, the first workaround, and the new default. "Metric" is the test's penetration measure, against the collider the cloth uses. "Reference" is the winding-number measure against the exterior hull, the same for every mode (`SCHOOL_UNIFORM_UNIFIED_COLLISION_DESIGN.md`). Penetrating counts are of 3,796 particles. Arm-skirt is frames with any arm-skirt triangle intersection. Tie crossing is of 42 blade particles.

#### Waist rise, yaw, penetration (legacy / arm-side rule / exterior)

| Clip | Waist rise mm | Bodice yaw deg | Penetrating (metric) | Depth mm (metric) | Inside (reference) | Depth mm (reference) |
|---|---|---|---|---|---|---|
| Walk | 38.2 / 38.2 / 34.5 | 17 / 10 / 21 | 13 / 10 / 2 | 7.88 / 36.19 / 8.79 | 58 / 51 / 2 | 45.81 / 45.04 / 8.79 |
| Jump | 81.6 / 78.6 / 49.8 | 10 / 9 / 6 | 9 / 9 / 0 | 6.78 / 38.63 / 0.00 | 57 / 57 / 0 | 47.90 / 52.31 / 0.00 |
| Squat | 41.3 / 38.3 / 34.6 | 8 / 6 / 7 | 17 / 15 / 3 | 6.22 / 34.56 / 3.01 | 67 / 59 / 3 | 48.01 / 48.47 / 3.01 |
| Spin | 108.6 / 131.6 / 43.0 | 170 / 143 / 27 | 27 / 34 / 14 | 7.97 / 35.14 / 4.82 | 80 / 69 / 14 | 48.16 / 46.33 / 4.82 |
| Dance step | 76.5 / 71.3 / 35.8 | 10 / 9 / 8 | 18 / 11 / 0 | 5.62 / 7.90 / 0.00 | 38 / 32 / 0 | 40.19 / 42.47 / 0.00 |
| Dance mandiya | 224.2 / 38.5 / 34.4 | 9 / 6 / 6 | 14 / 29 / 2 | 7.51 / 36.85 / 2.86 | 73 / 80 / 2 | 45.97 / 45.67 / 2.86 |
| Dance turn | 57.8 / 58.3 / 34.5 | 30 / 32 / 15 | 8 / 10 / 0 | 7.44 / 5.20 / 0.00 | 37 / 39 / 0 | 36.16 / 37.95 / 0.00 |
| Moonwalk | 38.3 / 38.3 / 34.6 | 14 / 13 / 16 | 14 / 16 / 5 | 7.82 / 33.54 / 4.94 | 58 / 55 / 5 | 47.21 / 46.23 / 8.00 |
| Pop hits | 38.4 / 39.4 / 39.2 | 23 / 24 / 25 | 10 / 9 / 0 | 7.52 / 37.94 / 0.00 | 53 / 51 / 0 | 44.92 / 44.49 / 0.00 |
| Pose point | 42.6 / 41.2 / 35.8 | 18 / 19 / 13 | 9 / 20 / 0 | 7.97 / 33.44 / 0.00 | 51 / 48 / 0 | 44.93 / 46.74 / 0.00 |
| Toe stand | 38.3 / 38.3 / 34.6 | 17 / 16 / 29 | 9 / 9 / 0 | 6.63 / 35.57 / 0.00 | 48 / 42 / 0 | 43.77 / 43.61 / 0.00 |

#### Seams, stretch, arms, cost (legacy / arm-side rule / exterior)

| Clip | Worst gap mm | Stretch p95 | Arm-skirt frames | Arm-skirt max pairs | Arm-bodice max pairs | Step ms | Non-finite |
|---|---|---|---|---|---|---|---|
| Walk | 0.53 / 0.66 / 1.65 | 0.092 / 0.086 / 0.122 | 248/292 / 211/292 / 89/292 | 399 / 295 / 249 | 135 / 156 / 48 | 397.3 / 423.2 / 597.0 | 0 / 0 / 0 |
| Jump | 1.21 / 1.91 / 1.67 | 0.145 / 0.129 / 0.128 | 33/231 / 14/231 / 2/231 | 86 / 54 / 28 | 202 / 171 / 20 | 408.6 / 419.0 / 579.5 | 0 / 0 / 0 |
| Squat | 0.77 / 2.61 / 1.55 | 0.078 / 0.085 / 0.123 | 146/255 / 66/255 / 65/255 | 266 / 273 / 152 | 136 / 168 / 72 | 408.2 / 448.4 / 602.7 | 0 / 0 / 0 |
| Spin | 1.69 / 1.05 / 2.13 | 0.100 / 0.096 / 0.143 | 176/231 / 194/231 / 159/231 | 327 / 566 / 561 | 187 / 190 / 181 | 403.7 / 461.0 / 568.9 | 0 / 0 / 0 |
| Dance step | 1.43 / 2.00 / 2.21 | 0.111 / 0.103 / 0.130 | 59/292 / 57/292 / 7/292 | 121 / 152 / 81 | 133 / 124 / 9 | 404.3 / 449.6 / 526.3 | 0 / 0 / 0 |
| Dance mandiya | 1.26 / 5.50 / 1.76 | 0.106 / 0.109 / 0.151 | 245/292 / 68/292 / 109/292 | 309 / 451 / 365 | 141 / 146 / 112 | 401.3 / 463.4 / 553.7 | 0 / 0 / 0 |
| Dance turn | 1.07 / 0.66 / 1.25 | 0.101 / 0.095 / 0.122 | 28/262 / 4/262 / 2/262 | 58 / 96 / 65 | 99 / 123 / 0 | 398.5 / 455.8 / 503.6 | 0 / 0 / 0 |
| Moonwalk | 18.11 / 1.63 / 1.57 | 0.083 / 0.081 / 0.122 | 253/292 / 185/292 / 159/292 | 233 / 263 / 173 | 166 / 145 / 64 | 402.9 / 479.5 / 574.8 | 0 / 0 / 0 |
| Pop hits | 4.50 / 1.25 / 1.79 | 0.082 / 0.083 / 0.121 | 2/292 / 5/292 / 16/292 | 30 / 23 / 16 | 140 / 126 / 60 | 396.2 / 387.2 / 531.3 | 0 / 0 / 0 |
| Pose point | 0.77 / 0.77 / 1.21 | 0.096 / 0.085 / 0.106 | 8/231 / 44/231 / 4/231 | 215 / 206 / 192 | 131 / 118 / 58 | 399.2 / 390.0 / 525.5 | 0 / 0 / 0 |
| Toe stand | 0.77 / 1.45 / 1.75 | 0.079 / 0.077 / 0.107 | 16/231 / 17/231 / 9/231 | 65 / 25 / 85 | 131 / 139 / 36 | 388.6 / 381.8 / 552.4 | 0 / 0 / 0 |

#### Tie (legacy / arm-side rule / exterior)

| Clip | Crossing (worst) | Crossing frames | Opening | Knot drift mm | Swing deg | Blade x face | Knot x neck |
|---|---|---|---|---|---|---|---|
| Walk | 2(4.8%) / 1(2.4%) / 3(7.1%) | 18/292 / 2/292 / 37/292 | 0 / 0 / 0 | 7.72 / 8.48 / 8.45 | 37.9 / 39.7 / 39.1 | 0 / 0 / 0 | 8 / 9 / 11 |
| Jump | 6(14.3%) / 1(2.4%) / 2(4.8%) | 19/231 / 11/231 / 14/231 | 34 / 20 / 28 | 10.01 / 9.13 / 10.02 | 161.6 / 140.3 / 144.3 | 0 / 21 / 0 | 23 / 24 / 24 |
| Squat | 1(2.4%) / 1(2.4%) / 4(9.5%) | 10/255 / 6/255 / 49/255 | 0 / 0 / 0 | 7.30 / 7.20 / 8.27 | 36.8 / 27.7 / 34.8 | 0 / 0 / 0 | 17 / 13 / 26 |
| Spin | 5(11.9%) / 6(14.3%) / 4(9.5%) | 75/231 / 31/231 / 69/231 | 0 / 0 / 2 | 7.30 / 7.32 / 7.91 | 70.4 / 60.5 / 77.6 | 0 / 0 / 0 | 12 / 14 / 25 |
| Dance step | 1(2.4%) / 1(2.4%) / 3(7.1%) | 5/292 / 2/292 / 31/292 | 0 / 0 / 0 | 8.79 / 7.87 / 7.65 | 62.0 / 48.6 / 51.4 | 0 / 0 / 0 | 10 / 10 / 11 |
| Dance mandiya | 21(50.0%) / 2(4.8%) / 4(9.5%) | 97/292 / 7/292 / 24/292 | 0 / 0 / 0 | 9.19 / 7.84 / 8.13 | 73.9 / 46.7 / 34.8 | 0 / 0 / 0 | 0 / 28 / 14 |
| Dance turn | 2(4.8%) / 2(4.8%) / 1(2.4%) | 32/262 / 29/262 / 9/262 | 0 / 0 / 0 | 8.19 / 8.94 / 8.15 | 47.0 / 49.7 / 35.8 | 0 / 0 / 0 | 11 / 8 / 11 |
| Moonwalk | 1(2.4%) / 1(2.4%) / 3(7.1%) | 2/292 / 2/292 / 15/292 | 0 / 0 / 0 | 6.96 / 8.00 / 7.89 | 28.7 / 27.4 / 28.6 | 0 / 0 / 0 | 2 / 2 / 9 |
| Pop hits | 1(2.4%) / 2(4.8%) / 2(4.8%) | 4/292 / 10/292 / 21/292 | 0 / 0 / 0 | 7.82 / 7.46 / 7.68 | 31.1 / 30.8 / 48.0 | 0 / 0 / 0 | 4 / 6 / 9 |
| Pose point | 2(4.8%) / 1(2.4%) / 1(2.4%) | 4/231 / 2/231 / 11/231 | 0 / 0 / 0 | 6.75 / 6.75 / 8.75 | 25.7 / 25.3 / 27.3 | 0 / 0 / 0 | 0 / 0 / 9 |
| Toe stand | 0(0.0%) / 0(0.0%) / 1(2.4%) | 0/231 / 0/231 / 7/231 | 0 / 0 / 0 | 6.75 / 6.75 / 7.72 | 25.7 / 26.4 / 30.9 | 0 / 0 / 0 | 0 / 0 / 8 |

Legacy and arm-side rule reproduce the earlier matrix exactly (Walk legacy: 13 penetrating, 7.88 mm; arm-side: 36.19 mm), so the code paths of the old modes are unchanged.

### What changed, exterior against both baselines

- **Penetration** by the reference: at most **8.79 mm** and 14 particles on every clip, against 36-52 mm and 32-80 particles. The old metric hid most of the baseline depth.
- **Roll-up**: the worst waist rise is 49.8 mm (Jump). Mandiya 224.2 → 34.4 mm (the arm-side rule had 38.5 mm with 45.7 mm of cloth inside the arm). Spin 108.6 / 131.6 → **43.0 mm**.
- **Winding**: bodice yaw at most 29° (Toe stand), against 170° / 143° in Spin.
- **Seams**: the worst gap is 2.21 mm. Moonwalk's legacy 18.11 mm waist gap is gone (1.57 mm).
- **Stretch p95** rose: 10.6-15.1% (worst Mandiya), against 7.7-14.5% for the baselines (worst legacy Jump). Within the 20% limit.
- **Arm-skirt**: fewer frames than the arm-side rule in 9 of 11 clips. Pop hits (5 → 16) and Mandiya (68 → 109) rose; Walk is still in contact in 89 of 292 frames.
- **Tie**: the worst crossing is 4 of 42 (9.5%), under the 10% ceiling. **Frames with a crossing rose in most clips**, and Toe stand, which is not waived, has 1 crossing particle.
- **Head**: no blade-through-face intersection in any clip. The arm-side rule had 21 in Jump. Knot × neck intersections remain everywhere (8-26 pairs).
- **Cost**: Accurate step 504-603 ms, against 382-480 ms.

## 3. Test result (full CTest, final source)

Full CTest on the final source: `ctest --test-dir build -E test_backend_client_live_server --timeout 9000 -j 3`, exit code 8, **56 of 57 passed**, 5,620 s. The only failure is `test_school_uniform_motion_cloth`, `0xc0000409`: the toolchain's abort on a failed `CLO3D_CHECK` (`failures == 0`; school_uniform_runs=22, failures=1). Fit: gap 0.002 mm, p95 9.29%, 0 of 3,796 inside the body.

#### Accurate (8 substeps, 12 iterations)

| Clip | Frames | Penetrating | Depth mm | Max gap mm | Waist | Sleeve | Collar | Other | Waist rise mm | Stretch p95 | Max stretch | Max speed m/s | Step ms | General limits |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 292 | 2/3796 | 8.79 | 1.65 | 1.51 | 1.65 | 0.03 | 1.55 | 34.5@0.13s | 12.2% | 432% | 30.98 | 634.7 | within |
| Jump | 231 | 0/3796 | 0.00 | 1.67 | 0.95 | 1.64 | 0.00 | 1.67 | 49.8@1.38s | 12.8% | 380% | 30.91 | 559.1 | within |
| Squat | 255 | 3/3796 | 3.01 | 1.55 | 1.47 | 1.55 | 0.03 | 1.55 | 34.6@0.13s | 12.3% | 435% | 30.93 | 653.7 | within |
| Spin | 231 | 14/3796 | 4.82 | 2.13 | 1.60 | 2.13 | 0.03 | 1.69 | 43.0@1.85s | 14.3% | 1052% | 65.34 | 628.0 | within |
| Dance step | 292 | 0/3796 | 0.00 | 2.21 | 1.02 | 1.26 | 0.03 | 2.21 | 35.8@1.02s | 13.0% | 261% | 14.71 | 568.4 | within |
| Dance mandiya | 292 | 2/3796 | 2.86 | 1.76 | 1.73 | 1.72 | 0.02 | 1.76 | 34.4@0.13s | 15.1% | 802% | 46.48 | 571.3 | within |
| Dance turn | 262 | 0/3796 | 0.00 | 1.25 | 0.44 | 1.25 | 0.92 | 0.94 | 34.5@0.13s | 12.2% | 283% | 18.93 | 507.7 | within |
| Moonwalk | 292 | 5/3796 | 4.94 | 1.57 | 1.29 | 1.57 | 0.03 | 1.50 | 34.6@0.13s | 12.2% | 467% | 34.21 | 599.5 | within |
| Pop hits | 292 | 0/3796 | 0.00 | 1.79 | 1.44 | 1.79 | 0.03 | 1.79 | 39.2@1.90s | 12.1% | 432% | 33.67 | 567.9 | within |
| Pose point | 231 | 0/3796 | 0.00 | 1.21 | 0.47 | 1.14 | 0.03 | 1.21 | 35.8@1.00s | 10.6% | 500% | 25.26 | 568.3 | within |
| Toe stand | 231 | 0/3796 | 0.00 | 1.75 | 0.95 | 1.55 | 0.03 | 1.75 | 34.6@0.13s | 10.7% | 381% | 26.77 | 583.6 | within |

| Clip | Knot drift mm | Crossing (worst frame) | Frames with crossing | Final frame | Crossing depth mm | On panel (bodice/sleeve/skirt/collar) | Opening | Ambiguous | Inside body | Tie speed m/s | Swing deg | Tie limits |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 8.45@1.10s | 3(7.1%)@2.95s | 37/292 | 0 | 37.3 | 0/0/3/0 | 0 | 5 | 0 | 6.13 | 39.1 | **exceeds** |
| Jump | 10.02@1.43s | 2(4.8%)@1.32s | 14/231 | 0 | 73.8 | 2/0/0/0 | 28 | 15 | 0 | 9.69 | 144.3 | **exceeds** |
| Squat | 8.27@2.55s | 4(9.5%)@1.55s | 49/255 | 0 | 36.2 | 2/0/2/0 | 0 | 5 | 0 | 5.52 | 34.8 | **exceeds** |
| Spin | 7.91@0.72s | 4(9.5%)@1.78s | 69/231 | 0 | 124.6 | 4/0/0/0 | 2 | 17 | 0 | 5.66 | 77.6 | **exceeds** |
| Dance step | 7.65@4.25s | 3(7.1%)@3.82s | 31/292 | 0 | 52.2 | 0/0/3/0 | 0 | 5 | 0 | 6.40 | 51.4 | **exceeds** |
| Dance mandiya | 8.13@1.60s | 4(9.5%)@3.83s | 24/292 | 0 | 34.5 | 0/0/4/0 | 0 | 15 | 0 | 6.09 | 34.8 | **exceeds** |
| Dance turn | 8.15@1.48s | 1(2.4%)@0.13s | 9/262 | 0 | 31.5 | 0/0/1/0 | 0 | 4 | 0 | 5.90 | 35.8 | **exceeds** |
| Moonwalk | 7.89@3.63s | 3(7.1%)@3.23s | 15/292 | 0 | 58.1 | 0/0/3/0 | 0 | 5 | 0 | 5.96 | 28.6 | **exceeds** |
| Pop hits | 7.68@0.52s | 2(4.8%)@1.77s | 21/292 | 0 | 17.4 | 2/0/0/0 | 0 | 5 | 0 | 5.44 | 48.0 | **exceeds** |
| Pose point | 8.75@0.87s | 1(2.4%)@0.13s | 11/231 | 0 | 3.5 | 0/0/1/0 | 0 | 6 | 0 | 5.51 | 27.3 | **exceeds** |
| Toe stand | 7.72@3.23s | 1(2.4%)@0.13s | 7/231 | 0 | 18.2 | 0/0/1/0 | 0 | 5 | 0 | 5.62 | 30.9 | **exceeds** |

#### Interactive (4 substeps, 12 iterations)

| Clip | Frames | Penetrating | Depth mm | Max gap mm | Waist | Sleeve | Collar | Other | Waist rise mm | Stretch p95 | Max stretch | Max speed m/s | Step ms | General limits |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 292 | 1/3796 | 0.81 | 1.69 | 1.54 | 1.69 | 0.00 | 1.68 | 5.7@0.18s | 14.5% | 385% | 13.89 | 275.0 | within |
| Jump | 231 | 0/3796 | 0.00 | 1.37 | 0.05 | 1.14 | 0.02 | 1.37 | 41.3@1.28s | 18.6% | 412% | 8.55 | 271.4 | within |
| Squat | 255 | 6/3796 | 3.49 | 1.88 | 1.88 | 1.84 | 0.00 | 1.65 | 5.7@0.18s | 14.3% | 406% | 17.07 | 280.9 | within |
| Spin | 231 | 17/3796 | 5.75 | 1.88 | 1.16 | 1.83 | 0.01 | 1.88 | 39.9@1.87s | 17.8% | 1038% | 28.65 | 262.6 | within |
| Dance step | 292 | 0/3796 | 0.00 | 2.15 | 0.00 | 1.31 | 0.03 | 2.15 | 27.5@0.67s | 17.4% | 238% | 13.32 | 245.6 | within |
| Dance mandiya | 292 | 1/3796 | 3.27 | 1.76 | 1.43 | 1.56 | 0.02 | 1.76 | 29.1@3.90s | 18.3% | 686% | 24.37 | 255.4 | within |
| Dance turn | 262 | 0/3796 | 0.00 | 2.10 | 0.02 | 1.33 | 0.02 | 2.10 | 21.6@0.67s | 16.4% | 199% | 10.19 | 245.4 | within |
| Moonwalk | 292 | 5/3796 | 6.00 | 1.68 | 1.01 | 1.42 | 0.00 | 1.68 | 5.7@0.18s | 14.6% | 444% | 18.12 | 267.4 | within |
| Pop hits | 292 | 0/3796 | 0.00 | 1.28 | 0.75 | 1.13 | 0.03 | 1.28 | 25.0@1.95s | 15.8% | 485% | 22.03 | 248.4 | within |
| Pose point | 231 | 0/3796 | 0.00 | 1.37 | 0.95 | 1.02 | 0.00 | 1.37 | 16.1@1.05s | 12.7% | 316% | 17.66 | 238.1 | within |
| Toe stand | 231 | 0/3796 | 0.00 | 1.69 | 0.79 | 1.45 | 0.00 | 1.69 | 9.3@1.18s | 13.6% | 381% | 16.36 | 250.6 | within |

| Clip | Knot drift mm | Crossing (worst frame) | Frames with crossing | Final frame | Crossing depth mm | On panel (bodice/sleeve/skirt/collar) | Opening | Ambiguous | Inside body | Tie speed m/s | Swing deg | Tie limits |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 8.88@2.70s | 1(2.4%)@2.63s | 6/292 | 1 | 7.4 | 1/0/0/0 | 0 | 2 | 0 | 3.35 | 35.3 | **exceeds** |
| Jump | 7.68@0.90s | 4(9.5%)@1.40s | 16/231 | 0 | 50.5 | 4/0/0/0 | 29 | 11 | 0 | 8.55 | 158.3 | **exceeds** |
| Squat | 8.20@2.52s | 1(2.4%)@1.33s | 3/255 | 0 | 1.6 | 0/0/1/0 | 0 | 2 | 0 | 3.14 | 28.9 | **exceeds** |
| Spin | 12.15@2.07s | 5(11.9%)@1.43s | 27/231 | 0 | 120.7 | 4/0/1/0 | 0 | 10 | 0 | 3.80 | 62.3 | **exceeds** |
| Dance step | 8.30@1.65s | 2(4.8%)@4.03s | 8/292 | 0 | 15.3 | 0/0/2/0 | 0 | 2 | 0 | 3.82 | 32.3 | **exceeds** |
| Dance mandiya | 7.99@4.02s | 5(11.9%)@3.90s | 58/292 | 1 | 50.9 | 1/0/4/0 | 0 | 6 | 0 | 3.48 | 44.6 | **exceeds** |
| Dance turn | 8.66@2.17s | 2(4.8%)@3.33s | 11/262 | 0 | 31.7 | 0/0/2/0 | 0 | 7 | 0 | 3.59 | 38.6 | **exceeds** |
| Moonwalk | 6.84@2.22s | 1(2.4%)@2.83s | 1/292 | 0 | 1.2 | 0/0/1/0 | 0 | 3 | 0 | 2.90 | 24.5 | **exceeds** |
| Pop hits | 5.96@0.70s | 1(2.4%)@1.37s | 33/292 | 0 | 15.9 | 1/0/0/0 | 0 | 2 | 0 | 3.11 | 25.7 | **exceeds** |
| Pose point | 3.31@0.75s | 0(0.0%)@0.00s | 0/231 | 0 | 0.0 | 0/0/0/0 | 0 | 1 | 0 | 2.96 | 22.4 | within |
| Toe stand | 3.16@0.63s | 0(0.0%)@0.00s | 0/231 | 0 | 0.0 | 0/0/0/0 | 0 | 1 | 0 | 2.92 | 22.7 | within |

Interactive Toe stand's tie row was read from its own line in the log; the table generator had picked up another test's tie line. Interactive is reported, not gated: Spin and Dance mandiya reach 5 of 42 (11.9%), and Interactive Spin's knot drift is 12.15 mm (limit 15 mm).

Tie and head, Interactive: no blade-through-face pairs in any clip; knot × neck 0-27 pairs. Interactive Spin has 6 tie particles inside the head/neck, up to 11.6 mm deep. Arm-skirt, Interactive: 1-144 frames.

## 4. Visual review

All 11 clips, final desktop binary, Accurate, front camera, at the beginning, early, midpoint, peak (worst waist rise), recovery and final frames. Dance mandiya, Spin and Jump were captured every 24 frames: 83 captures. File names carry the app frame and the app's clip clock; Jump and Spin run about 1 s ahead of the harness clock, and clips loop.

| Clip | What the captures show |
|---|---|
| Dance mandiya | **The bodice stays at the waist in every frame**, and the tie hangs in front. The skirt is lumpy, and late in the clip the hands sink into its sides |
| Spin | **No winding**: the bodice stays aligned with the torso; the skirt flares and folds. At t = 2.00 s the skirt is lifted over the raised knee, and the tie folds at the collar |
| Jump | Bodice in place. **The tie flies up over the face** at t ≈ 1.03-1.20 s. The metric shows it in front of the face, not through it, but it is still a visible defect |
| Walk | Bodice in place. The skirt is lumpy, and the hands are partly hidden in the skirt sides (89 arm-skirt frames) |
| Pop hits | Clean; one sleeve flares out |
| Squat, Dance step, Dance turn, Moonwalk, Pose point, Toe stand | Bodice in place, tie in front, hands at or in the skirt sides |

The earlier set (`images/school_uniform_motion_review/`, arm-side rule) is kept unchanged as the record of the previous configuration.

## 5. Remaining failures and limits

- **Tie crossing**: no clip meets the 2% limit, and Toe stand fails it unwaived (1 of 42). The cause of the higher crossing frequency under the exterior collision is not established. Three controlled Toe stand runs (no head contacts, legacy friction reference, one seam pass) still crossed.
- **Hands in the skirt**: true triangle intersections remain in 2-159 frames per clip. The triangle-level response exists but is off (`SCHOOL_UNIFORM_TRIANGLE_CONTACT_IMPLEMENTATION.md`).
- **Knot × neck**: the kinematic knot crosses the neck surface in every clip.
- **Tie over the face** in Jump: in front, not through, but visible.
- **Cost**: about 1.4× the step time of the legacy collider.
- **Fit stretch**: p95 9.29% at rest (was 7.95%) because of the second seam pass.
- One body (SMPL neutral), generated clips, no comparison with a real garment.
