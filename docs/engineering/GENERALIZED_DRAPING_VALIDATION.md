# Generalized Draping Validation (2026-11-06)

## Setup
- **Outfits:** layered outfit (format v2 defaults) of saree blouse + petticoat + saree, in the Nivi and Kandyan-inspired drapes; plus the dupatta and shawl over the saree blouse.
- **Fitting:** fitted in the A-pose. The saree outfits settle for 300 steps, then run each clip from a crossfade out of the fitting pose. Production configuration: SMPL pose correctives and the overlap-aware body collider.
- **Clips:** built-in Idle and the ZD_ECN Walk, Jump, Squat, Spin, Dance mandiya, Dance turn and Pop hits.
- **Measurement:** every metric is measured on **every frame** (`cpp/fitting/tests/SareeMotionHarness.h`).
- **Limits:** the existing limits are unchanged (`SareeLimits`): penetration ≤ 2%, depth ≤ 15 mm, blouse seam gap ≤ 15 mm, saree stretch p95 ≤ 20%, under-blouse ≤ 2%, pallu ≤ 0.15 m, tuck p95 ≤ 30%, finite.
- **"Within"** means within every limit, with no waiver.
- **Tests:** `test_saree_nivi_motion_cloth`, `test_saree_kandyan_motion_cloth`, `test_draped_textiles`.

## Accurate, 16 primary cases: before and after
| | 2026-11-05 (legacy outfit) | 2026-11-06 (layered outfit) |
|---|---|---|
| Cases within every limit | 3 (Nivi Idle, Squat; Kandyan Idle) | **5** (Nivi Idle, Walk; Kandyan Idle, Squat, Pop hits) |
| Tuck stretch exceedances | 10 (Nivi 3, Kandyan 7) | **0** |
| Blouse seam gap exceedances | 2 (Nivi Walk 15.79 mm, Kandyan Squat 17.53 mm) | **0** |
| Saree stretch exceedances | 3 | 8 (Nivi Spin 20.8%, Dance mandiya 30.3%, Dance turn 20.3%; Kandyan Walk 20.2%, Jump 33.9%, Spin 24.9%, Dance mandiya 37.2%, Dance turn 29.8%) |
| Under-blouse exceedances | 5 | 6 (Nivi Jump, Squat, Spin, Dance mandiya, Pop hits; Kandyan Dance mandiya) |
| Penetration / pallu / finiteness exceedances | 0 | 0 |
| Known-limitation waiver entries | 13 | 11 |

**16/16 was not reached.**
- Every remaining exceedance is a saree-stretch or under-blouse waiver. Each is listed per clip and per metric in `test_saree_motion_cloth.cpp`, regenerated from these measurements.
- Nivi Squat under-blouse (80 / 3538, limit 70) is a new exceedance: legacy was within.
- Saree stretch is worse in the turning and jumping clips: the free fabric below the now hole-free tuck carries the strain instead of the tuck constraints.
- Root causes are in `PETTICOAT_AND_SAREE_TUCK.md`, `SAREE_LAYER_COLLISION.md`, `PLEAT_AND_PALLU_STABILITY.md` and `CONTINUOUS_CLOTH_SELF_COLLISION.md`.

## Settled state
- **Nivi:** 6,070 particles (blouse 1,062, petticoat 1,470, saree 3,538). 131 body attachments (petticoat band + pin) and 172 kinematic tuck attachments. Seam gap 0.78 mm (petticoat), saree stretch p95 16.0%, 0 inside the body, 15 under the blouse, pallu 0.117 m.
- **Kandyan-inspired:** 8,356 particles (saree 5,824). 649 body attachments (band + framed tuck + pin). Saree stretch p95 18.7%, 0 inside, 18 under the blouse, pallu 0.113 m.
- **Legacy Nivi** (format v1, regression coverage in `test_saree_outfit`): 4,600 particles, 157 attachments, 0.142 mm. Identical to 2026-11-05.

## Results (every clip)
### Nivi, accurate (8 substeps)

| Clip | Within | Saree p95 | Tuck p95 | Inside body | Depth | Under blouse (at opening) | Pallu | Blouse gap | Petticoat p95 | Fast | Max speed | Step ms |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Idle | yes | 14.9% | 8% | 0/3538 | 0.00 mm | 14 (6) | 0.117 m | 0.16 mm | 4% | 7 | 7.13 | 366.2 |
| Walk | yes | 19.8% | 19% | 2/3538 | 4.96 mm | 36 (6) | 0.117 m | 2.06 mm | 15% | 28 | 19.90 | 400.3 |
| Jump | **no** | 19.4% | 27% | 0/3538 | 0.00 mm | 127 (15) | 0.117 m | 1.21 mm | 13% | 216 | 29.35 | 420.2 |
| Squat | **no** | 15.0% | 29% | 16/3538 | 10.37 mm | 80 (15) | 0.117 m | 1.79 mm | 12% | 14 | 20.00 | 412.1 |
| Spin | **no** | 20.8% | 22% | 13/3538 | 8.71 mm | 81 (12) | 0.117 m | 1.35 mm | 15% | 463 | 41.57 | 370.3 |
| Dance mandiya | **no** | 30.3% | 24% | 10/3538 | 10.76 mm | 125 (26) | 0.117 m | 0.84 mm | 30% | 470 | 76.18 | 366.1 |
| Dance turn | **no** | 20.3% | 21% | 2/3538 | 4.19 mm | 35 (8) | 0.119 m | 1.10 mm | 26% | 326 | 77.96 | 379.7 |
| Pop hits | **no** | 15.0% | 23% | 2/3538 | 1.26 mm | 100 (3) | 0.117 m | 1.35 mm | 11% | 12 | 24.26 | 414.3 |

### Nivi, interactive (4 substeps)

| Clip | Within | Saree p95 | Tuck p95 | Inside body | Depth | Under blouse (at opening) | Pallu | Blouse gap | Petticoat p95 | Fast | Max speed | Step ms |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Idle | yes | 16.9% | 2% | 0/3538 | 0.00 mm | 24 (4) | 0.117 m | 0.13 mm | 4% | 0 | 3.07 | 211.7 |
| Walk | **no** | 35.5% | 15% | 4/3538 | 6.65 mm | 50 (9) | 0.117 m | 15.61 mm | 19% | 5 | 15.46 | 207.9 |
| Jump | **no** | 42.6% | 50% | 1/3538 | 3.44 mm | 274 (32) | 0.117 m | 1.19 mm | 21% | 206 | 29.20 | 218.5 |
| Squat | **no** | 24.5% | 23% | 18/3538 | 9.41 mm | 122 (20) | 0.117 m | 1.13 mm | 15% | 3 | 14.72 | 200.3 |
| Spin | **no** | 41.4% | 28% | 12/3538 | 8.07 mm | 138 (11) | 0.117 m | 1.95 mm | 25% | 352 | 20.50 | 181.2 |
| Dance mandiya | **no** | 40.9% | 19% | 10/3538 | 16.51 mm | 45 (14) | 0.117 m | 2.12 mm | 37% | 181 | 46.00 | 181.2 |
| Dance turn | **no** | 40.2% | 20% | 10/3538 | 3.30 mm | 44 (7) | 0.119 m | 1.00 mm | 33% | 137 | 33.13 | 181.5 |
| Pop hits | **no** | 26.2% | 16% | 1/3538 | 0.54 mm | 75 (23) | 0.117 m | 1.92 mm | 13% | 2 | 19.25 | 190.0 |

### Kandyan, accurate (8 substeps)

| Clip | Within | Saree p95 | Tuck p95 | Inside body | Depth | Under blouse (at opening) | Pallu | Blouse gap | Petticoat p95 | Fast | Max speed | Step ms |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Idle | yes | 14.5% | 2% | 0/5824 | 0.00 mm | 17 (3) | 0.113 m | 0.23 mm | 4% | 8 | 6.94 | 504.7 |
| Walk | **no** | 20.2% | 22% | 5/5824 | 6.56 mm | 35 (11) | 0.113 m | 3.27 mm | 14% | 26 | 28.89 | 551.9 |
| Jump | **no** | 33.9% | 14% | 0/5824 | 0.00 mm | 39 (6) | 0.113 m | 1.15 mm | 14% | 320 | 24.47 | 521.0 |
| Squat | yes | 16.5% | 17% | 17/5824 | 7.16 mm | 29 (9) | 0.113 m | 11.42 mm | 12% | 17 | 19.97 | 487.7 |
| Spin | **no** | 24.9% | 20% | 25/5824 | 12.51 mm | 75 (19) | 0.113 m | 1.22 mm | 16% | 639 | 29.88 | 501.1 |
| Dance mandiya | **no** | 37.2% | 15% | 11/5824 | 8.95 mm | 119 (10) | 0.113 m | 1.54 mm | 30% | 668 | 74.17 | 567.6 |
| Dance turn | **no** | 29.8% | 14% | 2/5824 | 7.75 mm | 31 (3) | 0.115 m | 1.24 mm | 26% | 430 | 82.64 | 582.1 |
| Pop hits | yes | 17.4% | 12% | 0/5824 | 0.00 mm | 38 (4) | 0.113 m | 1.22 mm | 11% | 40 | 10.23 | 514.8 |

### Kandyan, interactive (4 substeps)

| Clip | Within | Saree p95 | Tuck p95 | Inside body | Depth | Under blouse (at opening) | Pallu | Blouse gap | Petticoat p95 | Fast | Max speed | Step ms |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Idle | yes | 18.9% | 3% | 0/5824 | 0.00 mm | 21 (4) | 0.113 m | 0.15 mm | 5% | 0 | 3.87 | 241.4 |
| Walk | **no** | 41.5% | 23% | 3/5824 | 6.44 mm | 62 (31) | 0.113 m | 2.16 mm | 18% | 9 | 16.56 | 248.2 |
| Jump | **no** | 71.3% | 27% | 3/5824 | 7.18 mm | 681 (138) | 0.113 m | 1.14 mm | 21% | 217 | 24.97 | 277.3 |
| Squat | **no** | 27.1% | 35% | 11/5824 | 7.32 mm | 378 (8) | 0.113 m | 1.46 mm | 15% | 2 | 20.46 | 272.9 |
| Spin | **no** | 53.7% | 20% | 18/5824 | 7.57 mm | 73 (44) | 0.113 m | 1.46 mm | 26% | 570 | 23.39 | 261.5 |
| Dance mandiya | **no** | 46.8% | 35% | 17/5824 | 24.64 mm | 40 (11) | 0.113 m | 9.13 mm | 37% | 176 | 45.99 | 242.0 |
| Dance turn | **no** | 56.6% | 37% | 5/5824 | 5.96 mm | 65 (39) | 0.115 m | 1.48 mm | 32% | 115 | 37.30 | 252.9 |
| Pop hits | **no** | 37.4% | 11% | 2/5824 | 1.63 mm | 122 (28) | 0.113 m | 8.86 mm | 13% | 29 | 14.63 | 280.8 |
"Under blouse (at opening)": saree particles under the blouse, and in parentheses how many of them are next to a blouse boundary vertex (neckline, armhole, hem). This split is reported, not gated.

**Interactive quality** (4 substeps) is reported, not gated: within every limit in Idle only, for both drapes. It was not redefined as Accurate.

## Dupatta and shawl (`test_draped_textiles`, Accurate)
Retention is how far the centre of the middle section moves relative to the neck joint from its fitted offset.

| Textile | Clip | Within | Stretch p95 | Inside body | Depth | Retention | Max speed | Step ms |
|---|---|---|---|---|---|---|---|---|
| Dupatta (2.25 × 0.9 m, 4 folds, 28 pinned) | Idle | yes | 6.4% | 0/1242 | 0 | 0.009 m | 8.2 | 169 |
| | Walk | yes | 9.3% | 0/1242 | 0 | 0.017 m | 14.3 | 171 |
| | Spin (reported) | yes | 15.0% | 1/1242 | 1.9 mm | 0.108 m | 29.8 | 179 |
| Shawl (2.0 × 0.7 m, 2 folds, back pin) | Idle | yes | 5.3% | 0/697 | 0 | 0.011 m | 5.9 | 125 |
| | Walk | yes | 5.1% | 0/697 | 0 | 0.116 m | 7.2 | 115 |
| | Spin (reported) | **no** | 5.8% | 0/697 | 0 | 0.325 m | 12.9 | 108 |

Gated (Idle, Walk): all within. The shawl slides around the arms in Spin, since it is held only by one back pin.

Definition changes made while building these, with measurements:
- **Dupatta folded to the ends:** open ends hung into the arms' path (Idle stretch 37%).
- **Pins on the body, innermost layer only:** blouse-triangle pins followed the sleeve cap (Walk 78%, 84 m/s), and all-layer pins gave Walk 29%.
- **Shawl back pin:** unpinned it slid off (2 m in Walk).

## Custom drape
Custom shares the Nivi phases with every parameter exposed. The knife and box pleat layouts are covered by geometry continuity in `DrapePrimitives.h` and by JSON round trip in `test_layered_outfit`. Their motion behaviour was **not validated** in this phase.

## Limitations
- One validated body (SMPL neutral). Synthetic proportions test pattern regeneration only (`test_body_measurements`).
- Fabric presets are estimates, and the Kandyan-inspired drape is a project-defined approximation.
