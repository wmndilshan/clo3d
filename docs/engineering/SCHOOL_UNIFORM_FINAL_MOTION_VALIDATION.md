# School Uniform: Final Motion Validation

Status on 2026-11-08, second phase. Configuration: **exterior collision** (`SchoolUniformConfig::Collision::Exterior`, the default) with tie/head triangle contacts on and hand contacts off. Everything else is unchanged: closed placket, 32 cm tie, 12 iterations, 8 (Accurate) and 4 (Interactive) substeps, every limit, the known list and the 10% crossing ceiling.

Sources:

- **Matrix**: `diagnostic_school_uniform_motion` on the final binary, Accurate, all 11 ZD_ECN clips, in each of the three collision modes (33 runs, `--collision legacy|arm-side|exterior`). Same fit, clip and initialisation.
- **Test**: `test_school_uniform_motion_cloth` in the full CTest run on the final source (Accurate and Interactive, section 3).
- **Captures**: `images/school_uniform_motion_review_v2/` (83, `manifest.csv`).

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
