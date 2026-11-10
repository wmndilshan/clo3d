# School Uniform Motion Validation

> **Historical: superseded by `SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md`** (exterior collision, the current default). This document records the arm-side-rule configuration as it was validated earlier on 2026-11-08. It is unchanged except for this note. One correction applies to it: the depths in its tables were measured against the legacy hull, which under-reports. By the winding-number reference, both the rule-off and the rule-on configurations had 36-52 mm of cloth inside the body on every clip (`SCHOOL_UNIFORM_UNIFIED_COLLISION_DESIGN.md`, section 2).

Test: `test_school_uniform_motion_cloth` (`cpp/fitting/tests/`), shared measurements in `SchoolUniformHarness.h`. Final run on 2026-11-08, with the arm-side collision rule on (the default, `SCHOOL_UNIFORM_ROLLUP_ROOT_CAUSE.md`). The tables come from the matrix run, and the full CTest run on the same source reproduced every value except timing.

## Result: the test fails on 9 of 11 Accurate clips

| Accurate clip | Why it fails | Measured | Limit |
|---|---|---|---|
| Walk, Jump, Squat, Dance mandiya, Moonwalk, Pop hits, Pose point, Toe stand | **General limit:** penetration depth | 33.4-38.6 mm | 15 mm |
| Spin | Depth, and tie crossing over the regression ceiling | 35.14 mm; 6 of 42 (14.3%) | 15 mm; 10% |

Dance step and Dance turn pass, under the crossing waiver.

**This is more failures than before, and the change that caused them fixed the worst defect.** Before the roll-up fix the test failed on 4 clips (Mandiya, Jump and Spin crossing over the ceiling, and Moonwalk's waist gap), while Mandiya's bodice rolled up to the neck. The fix leaves trunk cloth inside the sunk arm at the side of the body, up to about 39 mm deep, and the depth limit counts it. That count is correct and was not changed. See "What the fix costs" in `SCHOOL_UNIFORM_ROLLUP_ROOT_CAUSE.md`.

Also:

- All 22 runs finish with no non-finite particle.
- The 2% tie crossing limit is met on 1 Accurate clip (Toe stand). The waiver, which holds crossing to a 10% ceiling, did not change. **The waiver does not mean the limit is met.**
- Waist rise is now measured and printed (`waist_rise_mm`), but not gated in this test. `test_school_uniform_rollup` guards it at 100 mm on Mandiya, Jump and Spin, and fails on Spin.
- Arm-cloth intersection is now measured (`METRIC arm_cloth`), but not gated (`SCHOOL_UNIFORM_ARM_SKIRT_COLLISION.md`).
- Interactive is reported, not gated. **Interactive Jump's crossing went from 5 to 19 of 42 (45.2%) with the fix,** and its knot drift is 38.45 mm against 15 mm. Interactive Dance step's sleeve gap is 15.77 mm against 15 mm.
- Stepping is far from real time: 363-413 ms per frame in Accurate and 167-649 ms in Interactive, under test load.

## Before and after, Accurate

Before is the same garment with the rule off (the earlier matrix, which `--arm-side 0` reproduces exactly). Arm-skirt is frames with any arm-skirt triangle intersection.

| Clip | Waist rise mm | Crossing of 42 | Crossing frames | Opening | Worst gap mm | p95 | Penetrating | Depth mm | Arm-skirt frames | Step ms after |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 38.2 → 38.2 | 2 → 1 | 18 → 2 | 0 → 0 | 0.53 → 0.66 | 9.2 → 8.6% | 13 → 10 | 7.88 → **36.19** | 248 → 211 | 377 |
| Jump | 81.6 → 78.6 | 6 → 1 | 19 → 11 | 34 → 20 | 1.21 → 1.91 | 14.5 → 12.9% | 9 → 9 | 6.78 → **38.63** | 33 → 14 | 380 |
| Squat | 41.3 → 38.3 | 1 → 1 | 10 → 6 | 0 → 0 | 0.77 → 2.61 | 7.8 → 8.5% | 17 → 15 | 6.22 → **34.56** | 146 → 66 | 405 |
| Spin | 108.6 → **131.6** | 5 → **6** | 75 → 31 | 0 → 0 | 1.69 → 1.05 | 10.0 → 9.6% | 27 → 34 | 7.97 → **35.14** | 176 → **194** | 413 |
| Dance step | 76.5 → 71.3 | 1 → 1 | 5 → 2 | 0 → 0 | 1.43 → 2.00 | 11.1 → 10.3% | 18 → 11 | 5.62 → 7.90 | 59 → 57 | 392 |
| Dance mandiya | **224.2 → 38.4** | **21 → 2** | 97 → 7 | 0 → 0 | 1.26 → 5.50 | 10.6 → 10.9% | 14 → 29 | 7.51 → **36.85** | 245 → 68 | 363 |
| Dance turn | 57.8 → 58.3 | 2 → 2 | 32 → 29 | 0 → 0 | 1.07 → 0.66 | 10.1 → 9.5% | 8 → 10 | 7.44 → 5.20 | 28 → 4 | 363 |
| Moonwalk | 38.3 → 38.3 | 1 → 1 | 2 → 2 | 0 → 0 | **18.11 → 1.63** | 8.3 → 8.1% | 14 → 16 | 7.82 → **33.54** | 253 → 185 | 376 |
| Pop hits | 38.4 → 39.4 | 1 → 2 | 4 → 10 | 0 → 0 | 4.50 → 1.25 | 8.2 → 8.3% | 10 → 9 | 7.52 → **37.94** | 2 → 5 | 369 |
| Pose point | 42.6 → 41.2 | 2 → 1 | 4 → 2 | 0 → 0 | 0.77 → 0.77 | 9.6 → 8.5% | 9 → 20 | 7.97 → **33.44** | 8 → **44** | 374 |
| Toe stand | 38.3 → 38.3 | 0 → 0 | 0 → 0 | 0 → 0 | 0.77 → 1.45 | 7.9 → 7.7% | 9 → 9 | 6.63 → **35.57** | 16 → 17 | 366 |

Penetrating is of 3,796 particles. No clip had a non-finite particle, before or after.

**Moonwalk's waist gap (17.76 mm on the waist seam, at 1.27 s) is gone with the rule (0.35 mm; worst seam 1.63 mm).** Why is not established. With the rule off, up to 27 skirt particles were on the far side of an arm during the clip, and none with the rule on. But in the frame of the worst gap, none were, on the skirt or the waist seam. So the gap is not shown to be the same capture. It went away with the change, and the mechanism was not found.

**Jump's Opening** fell from 34 to 20. All 20 are on the collar edge, at 1.05 s, while the blade flies up over the chest (swing 140°). They are the tie near the collar, not the tie through a gap. In the capture at t = 1.03 s the tie is over the face ([capture](images/school_uniform_motion_review/jump_a467_t1.03.png)). That is a visible defect the metrics do not gate.

## Visual review

All 11 clips were captured from the final desktop binary, Accurate, front camera, closed placket and the rule on, at the beginning, early, midpoint, peak, recovery and final frames. Dance mandiya, Jump and Spin were captured every 24 frames. That gives 83 captures in `images/school_uniform_motion_review/`, listed in `manifest.csv` with the binary and source hashes. The app's clock runs about 1 s ahead of the clip for Jump and Spin, and clips loop, so the file names give the app frame and the clip time read from the app.

| Clip | What the captures show |
|---|---|
| Dance mandiya | **The bodice stays at the waist throughout.** The skirt is bunched and lumpy, and one sleeve flares out in later frames ([t = 3.80 s](images/school_uniform_motion_review/dance_mandiya_a491_t3.80.png)). Before: rolled to the neck ([baseline](images/school_uniform_motion_review/baseline_dance_mandiya_t3.47.png)) |
| Spin | **Broken.** The bodice winds around the torso, and the skirt is pulled up ([t = 2.00 s](images/school_uniform_motion_review/spin_a323_t2.00.png)) |
| Jump | Bodice in place. **The tie flies up over the face** at t = 1.03 s |
| Walk, Squat, Moonwalk, Pop hits, Pose point, Toe stand, Dance step, Dance turn | Bodice in place, tie in front. Hands rest on or in the skirt in Walk, Squat and Moonwalk. The arm passes through the bodice at the side, which is the 33-39 mm depth |

Five rule-off frames are kept as `baseline_*.png` for comparison.

## Setup

Production configuration, as in the desktop: SMPL pose correctives, overlap-aware collider, the garment's own settings (12 iterations, collision distance 8 mm), the arm-side rule, fitted in the A-pose, then each clip from that fitted state. Accurate is 8 substeps, Interactive 4. Every metric is measured every frame. Saree metrics are not used.

| Limit | Value | Source |
|---|---|---|
| Penetrating particles | at most 2% | `Limits{}`, unchanged |
| Penetration depth | at most 15 mm | `Limits{}`, unchanged |
| Seam gap | at most 15 mm | `Limits{}`, unchanged |
| Stretch p95 | at most 20% | `Limits{}`, unchanged |
| Knot drift | at most 15 mm | tie only: the knot is held, so its slide is judged as a seam opening |
| Blade crossing the frock | at most 2% of blade particles in any frame | tie only: same fraction as penetration |

Max stretch, max speed, step time, waist rise and arm-cloth intersection are reported and not gated.

The known list holds Walk, Jump, Squat, Spin, Dance step, Dance mandiya, Dance turn, Moonwalk, Pop hits and Pose point. It waives only the 2% crossing limit, up to a ceiling of 10%. It was not extended for the depth failures.

## Results

### Accurate (8 substeps, 12 iterations)

| Clip | Frames | Penetrating | Depth mm | Max gap mm | Waist | Sleeve | Collar | Other | Waist rise mm | Stretch p95 | Max stretch | Max speed m/s | Step ms | General limits |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 292 | 10/3796 | 36.19 | 0.66 | 0.44 | 0.44 | 0.41 | 0.66 | 38.2@0.13s | 8.6% | 325% | 44.88 | 376.6 | **exceeds** |
| Jump | 231 | 9/3796 | 38.63 | 1.91 | 0.61 | 1.86 | 1.47 | 1.91 | 78.6@1.77s | 12.9% | 388% | 24.03 | 380.1 | **exceeds** |
| Squat | 255 | 15/3796 | 34.56 | 2.61 | 2.13 | 0.52 | 2.11 | 2.61 | 38.3@0.13s | 8.5% | 385% | 32.32 | 404.7 | **exceeds** |
| Spin | 231 | 34/3796 | 35.14 | 1.05 | 0.59 | 0.52 | 0.52 | 1.05 | 131.6@2.32s | 9.6% | 465% | 22.89 | 412.7 | **exceeds** |
| Dance step | 292 | 11/3796 | 7.90 | 2.00 | 0.10 | 1.35 | 1.38 | 2.00 | 71.3@0.70s | 10.3% | 171% | 11.60 | 392.3 | within |
| Dance mandiya | 292 | 29/3796 | 36.85 | 5.50 | 0.55 | 3.78 | 1.98 | 5.50 | 38.4@0.13s | 10.9% | 493% | 18.75 | 363.1 | **exceeds** |
| Dance turn | 262 | 10/3796 | 5.20 | 0.66 | 0.08 | 0.44 | 0.51 | 0.66 | 58.3@0.70s | 9.5% | 163% | 14.77 | 362.7 | within |
| Moonwalk | 292 | 16/3796 | 33.54 | 1.63 | 0.35 | 0.62 | 1.58 | 1.63 | 38.3@0.13s | 8.1% | 404% | 27.62 | 376.0 | **exceeds** |
| Pop hits | 292 | 9/3796 | 37.94 | 1.25 | 1.23 | 0.52 | 0.80 | 1.25 | 39.4@2.20s | 8.3% | 414% | 43.21 | 368.5 | **exceeds** |
| Pose point | 231 | 20/3796 | 33.44 | 0.77 | 0.32 | 0.52 | 0.52 | 0.77 | 41.2@1.02s | 8.5% | 277% | 18.93 | 374.0 | **exceeds** |
| Toe stand | 231 | 9/3796 | 35.57 | 1.45 | 0.62 | 0.52 | 1.42 | 1.45 | 38.3@0.13s | 7.7% | 312% | 24.45 | 365.8 | **exceeds** |

| Clip | Knot drift mm | Crossing (worst frame) | Frames with crossing | Final frame | Crossing depth mm | On panel (bodice/sleeve/skirt/collar) | Opening | Ambiguous | Inside body | Tie speed m/s | Swing deg | Tie limits |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 8.48@2.32s | 1(2.4%)@0.17s | 2/292 | 0 | 1.6 | 1/0/0/0 | 0 | 4 | 0 | 6.70 | 39.7 | **exceeds** |
| Jump | 9.13@1.72s | 1(2.4%)@0.78s | 11/231 | 0 | 7.0 | 1/0/0/0 | 20 | 8 | 0 | 10.35 | 140.3 | **exceeds** |
| Squat | 7.20@1.87s | 1(2.4%)@3.28s | 6/255 | 0 | 11.6 | 0/0/1/0 | 0 | 3 | 0 | 5.37 | 27.7 | **exceeds** |
| Spin | 7.32@1.13s | 6(14.3%)@1.33s | 31/231 | 0 | 40.4 | 0/0/6/0 | 0 | 6 | 0 | 6.69 | 60.5 | **exceeds** |
| Dance step | 7.87@0.68s | 1(2.4%)@3.83s | 2/292 | 0 | 21.0 | 0/0/1/0 | 0 | 4 | 0 | 6.12 | 48.6 | **exceeds** |
| Dance mandiya | 7.84@4.00s | 2(4.8%)@3.78s | 7/292 | 0 | 48.5 | 0/0/2/0 | 0 | 4 | 0 | 5.92 | 46.7 | **exceeds** |
| Dance turn | 8.94@0.70s | 2(4.8%)@1.38s | 29/262 | 0 | 37.1 | 1/0/1/0 | 0 | 5 | 0 | 6.02 | 49.7 | **exceeds** |
| Moonwalk | 8.00@1.90s | 1(2.4%)@1.53s | 2/292 | 0 | 8.3 | 0/0/1/0 | 0 | 3 | 0 | 5.28 | 27.4 | **exceeds** |
| Pop hits | 7.46@0.67s | 2(4.8%)@2.92s | 10/292 | 0 | 15.6 | 1/0/1/0 | 0 | 3 | 0 | 6.04 | 30.8 | **exceeds** |
| Pose point | 6.75@0.13s | 1(2.4%)@1.45s | 2/231 | 0 | 4.3 | 0/0/1/0 | 0 | 3 | 0 | 5.95 | 25.3 | **exceeds** |
| Toe stand | 6.75@0.13s | 0(0.0%)@0.00s | 0/231 | 0 | 0.0 | 0/0/0/0 | 0 | 3 | 0 | 5.27 | 26.4 | within |

### Interactive (4 substeps, 12 iterations)

| Clip | Frames | Penetrating | Depth mm | Max gap mm | Waist | Sleeve | Collar | Other | Waist rise mm | Stretch p95 | Max stretch | Max speed m/s | Step ms | General limits |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 292 | 14/3796 | 36.29 | 8.86 | 1.88 | 8.86 | 0.21 | 8.74 | 13.4@0.22s | 12.7% | 403% | 16.63 | 187.5 | **exceeds** |
| Jump | 231 | 9/3796 | 7.86 | 2.15 | 0.59 | 0.82 | 1.48 | 2.15 | 48.4@0.83s | 22.9% | 955% | 29.45 | 171.2 | **exceeds** |
| Squat | 255 | 17/3796 | 36.54 | 1.51 | 0.58 | 0.36 | 1.48 | 1.51 | 13.4@0.22s | 11.4% | 307% | 11.03 | 190.0 | **exceeds** |
| Spin | 231 | 35/3796 | 36.95 | 1.40 | 1.31 | 0.35 | 1.40 | 1.39 | 48.1@1.65s | 15.2% | 573% | 14.63 | 206.9 | **exceeds** |
| Dance step | 292 | 17/3796 | 7.96 | 15.77 | 0.10 | 15.68 | 0.49 | 15.77 | 77.5@0.70s | 15.2% | 452% | 13.83 | 648.8 | **exceeds** |
| Dance mandiya | 292 | 51/3796 | 35.43 | 1.60 | 0.25 | 0.63 | 0.81 | 1.60 | 13.5@0.22s | 16.8% | 637% | 21.50 | 187.6 | **exceeds** |
| Dance turn | 262 | 12/3796 | 7.80 | 0.79 | 0.36 | 0.53 | 0.62 | 0.79 | 49.1@0.70s | 15.4% | 454% | 12.35 | 188.9 | within |
| Moonwalk | 292 | 16/3796 | 36.84 | 1.24 | 1.10 | 1.00 | 1.24 | 1.24 | 13.4@0.22s | 11.5% | 310% | 10.80 | 177.6 | **exceeds** |
| Pop hits | 292 | 11/3796 | 37.46 | 4.03 | 0.51 | 2.77 | 1.44 | 4.03 | 20.4@0.70s | 14.7% | 459% | 17.75 | 167.2 | **exceeds** |
| Pose point | 231 | 12/3796 | 31.46 | 1.31 | 1.31 | 0.29 | 1.24 | 1.30 | 18.8@1.07s | 12.0% | 291% | 16.59 | 166.9 | **exceeds** |
| Toe stand | 231 | 12/3796 | 35.03 | 1.24 | 0.74 | 0.67 | 1.24 | 1.24 | 17.0@2.28s | 12.4% | 327% | 14.26 | 172.5 | **exceeds** |

| Clip | Knot drift mm | Crossing (worst frame) | Frames with crossing | Final frame | Crossing depth mm | On panel (bodice/sleeve/skirt/collar) | Opening | Ambiguous | Inside body | Tie speed m/s | Swing deg | Tie limits |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | 7.89@1.58s | 2(4.8%)@1.57s | 16/292 | 0 | 34.5 | 1/0/1/0 | 0 | 3 | 0 | 3.19 | 38.8 | **exceeds** |
| Jump | 38.45@1.22s | 19(45.2%)@1.20s | 7/231 | 0 | 56.8 | 19/0/0/0 | 19 | 23 | 0 | 6.29 | 167.0 | **exceeds** |
| Squat | 6.92@0.85s | 1(2.4%)@0.68s | 7/255 | 0 | 5.8 | 0/0/1/0 | 0 | 3 | 0 | 3.25 | 27.3 | **exceeds** |
| Spin | 7.62@1.12s | 4(9.5%)@1.35s | 38/231 | 0 | 35.5 | 4/0/0/0 | 0 | 6 | 0 | 3.79 | 93.9 | **exceeds** |
| Dance step | 8.10@0.72s | 3(7.1%)@4.00s | 21/292 | 0 | 107.7 | 0/0/3/0 | 0 | 3 | 0 | 3.42 | 53.8 | **exceeds** |
| Dance mandiya | 7.33@4.07s | 0(0.0%)@0.00s | 0/292 | 0 | 0.0 | 0/0/0/0 | 0 | 4 | 0 | 3.97 | 54.7 | within |
| Dance turn | 7.52@0.63s | 1(2.4%)@1.60s | 21/262 | 1 | 8.2 | 1/0/0/0 | 0 | 3 | 0 | 3.06 | 38.1 | **exceeds** |
| Moonwalk | 6.98@0.70s | 0(0.0%)@0.00s | 0/292 | 0 | 0.0 | 0/0/0/0 | 0 | 3 | 0 | 2.75 | 23.6 | within |
| Pop hits | 7.44@0.70s | 1(2.4%)@0.63s | 2/292 | 0 | 2.0 | 0/0/1/0 | 0 | 2 | 0 | 3.62 | 26.6 | **exceeds** |
| Pose point | 5.27@2.67s | 1(2.4%)@1.43s | 1/231 | 0 | 2.2 | 0/0/1/0 | 0 | 2 | 0 | 2.80 | 22.4 | **exceeds** |
| Toe stand | 5.24@2.35s | 0(0.0%)@0.00s | 0/231 | 0 | 0.0 | 0/0/0/0 | 0 | 2 | 0 | 2.91 | 22.0 | within |

Total wall time for the 22 runs: 1,965 s. "Waist", "Sleeve" and "Collar" are the worst gaps of seams 11-13, 4-9 and 17-21. "Other" is the remaining seams, including the front placket. "@" is the time in the clip.

## What the tie numbers mean

**Crossing** uses `LayerPenetrationClassifier` against the frock surface: the closest surface point is interior, the face normal agrees with the body normal, and the particle is on the body side. The whole waist line and all sewn vertices are marked interior.

**Opening is reported, not gated.** Opening is a particle near a garment edge. With the button-only placket, the blade passed through the gap between buttons and was counted as Opening, so a tie visibly inside the frock did not count as a crossing. That is what led to the closed placket (below). The tie result now also prints Opening by panel, its time and its distance. Accurate Jump's 20 are on the collar.

**One particle is already over the limit.** The blade has 42 free particles, so one crossing particle is 2.4%, and a 2% limit means zero crossings.

**Crossings end.** No Accurate clip finishes with a crossing. Interactive Dance turn finishes with 1.

**Depth is not a physical measure.** Crossing depths reach 48.5 mm in Accurate (Dance mandiya) and 107.7 mm in Interactive (Dance step). They were not checked one by one.

**Swing** is the angle between knot-to-tip and the torso's downward axis. It reaches 140.3° in Accurate Jump, where the blade flies up over the face. It is reported, not gated.

## Placket: three constructions

Measured before the roll-up fix, Accurate. The button-only version was the blouse's construction.

| | Sewn at buttons only | Closed along its whole length | **Closed below the top button (final)** |
|---|---|---|---|
| Fit, worst seam gap | 0.175 mm | 2.889 mm | **0.044 mm** |
| Fit, stretch p95 | 8.02% | 7.80% | **7.95%** |
| Worst seam gap in motion | 3.77 mm | 18.07 mm | **17.76 mm** (other clips at most 4.50 mm) |
| Worst tie crossing | 4 (9.5%) | 5 (11.9%) | **21 (50%)** |
| Opening, Mandiya | 10 | 0 | **0** |

The 50% was reached during the roll-up, which is now fixed (2 of 42). The button-only version passed only because its failure counted as Opening, so it was not chosen. `SchoolUniformConfig::closedPlacket = false` (desktop checkbox, or `--open-placket`) restores it. The three constructions were not remeasured with the rule.

## Tie length: 42 cm against 32 cm

The tie was first 42 cm. That put the blade across the waist seam and onto the gathered skirt. With the button-only placket, Accurate: the worst crossing was 17 of 57 particles (29.8%, Spin) at 42 cm, and 4 of 42 (9.5%) at 32 cm. **The 32 cm default was a design change made after seeing results.** It was not changed in this round. The 42 cm tie has not been measured with the final garment.

## How the metrics changed

Definitions in `SchoolUniformHarness.h` and `ArmClothIntersection.h` are final and were not changed to improve a result.

| Earlier definition | Problem found | Now |
|---|---|---|
| Tie "behind the frock", by the nearest frock particle | False positives in gather valleys | Exact closest surface point, by the classifier |
| The same, using the surface normal alone | False positives on fold walls | Classifier relation Crossing |
| Knot drift as a change of world-space offset | A rigid torso turn counted as drift | Change of the knot-to-anchor distance |
| Arms in the skirt: not measured | Vertex penetration cannot see a finger between particles | Triangle-triangle intersection (`SCHOOL_UNIFORM_ARM_SKIRT_COLLISION.md`) |
| Roll-up: seen only in captures | No number | Waist rise along the torso axis, printed per clip |

## Limitations

- This garment is not motion-ready. See the failures and visible defects above.
- Results are sensitive to small changes in one clip. Repeat runs are bitwise identical (checked in `test_school_uniform_rollup`), but one matrix per configuration does not show a trend.
- Max stretch reaches 493% in Accurate (Dance mandiya) and 955% in Interactive (Jump). It is not gated.
- Peak particle speeds reach 44.88 m/s in Accurate (Walk). They are not physically validated.
- These clips are generator output from ZD_ECN. Only the SMPL neutral body was used. No result here compares against a real garment.
