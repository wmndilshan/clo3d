# Footwear Motion Validation

> **Superseded in part (2026-11-08).** The explanation of ground excess below is **wrong** (corrected 2026-11-08). Excess was not caused by sole width and thickness in general, and IK was not needed. It was the sole's rear bottom corner at heel strike (pitch 6–8°). A 10° heel bevel and 6 mm toe spring cut the diagnostic excess from 7.26 to 2.55 mm (slipper) and 6.22 to 2.58 mm (sneaker). See FOOTWEAR_RELIABILITY_BASELINE.md and FOOTWEAR_MOTION_RELIABILITY.md. The tables below are the first-collection results and are kept as recorded.

**Fit and stability under articulation only.** This is not a biomechanical validation, and no walking realism is claimed. All 11 ZD_ECN clips, on the skinned SMPL body with pose correctives, starting with a 0.5 s crossfade from the bind pose. Every frame, both feet.

Tables are generated from the test logs. Limits were declared in the test sources before the first motion measurement and were not changed afterwards. An exceedance must be named per clip and metric in `cpp/footwear/tests/*_known_limitations.inc`, or the test fails. A named entry that stops occurring is printed as stale.

## 1. Rigid and hybrid footwear (`test_footwear_motion`)

Declared limits: shell or strap under the leg 12 mm; foot through footbed 6 mm, and never out through the bottom of the sole; foot outside a closed shell 6 mm; ground excess 5 mm; attachment displacement 20 mm.

### Worst value over all 11 clips

| Product | Within all limits | Shell in leg mm | Foot through footbed mm | Foot outside shell mm | Toe post in toes mm | Ground excess mm | Attachment mm | Lowest ground mm | Pose µs/frame |
|---|---|---|---|---|---|---|---|---|---|
| flipflop | 8/11 | 1.68 | 1.91 | 0.00 | 13.7 | 7.01 | 14.94 | -15.5 | 473 |
| slipper | 8/11 | 6.07 | 1.90 | 0.00 | – | 7.26 | 14.85 | -13.5 | 652 |
| sandal | 8/11 | 1.71 | 1.91 | 0.00 | – | 6.76 | 13.90 | -17.5 | 748 |
| school_shoe | 8/11 | 1.80 | 1.89 | 0.45 | – | 6.26 | 14.46 | -21.5 | 1064 |
| casual_shoe | 8/11 | 1.80 | 1.89 | 0.52 | – | 6.24 | 14.45 | -23.5 | 873 |
| sneaker | 8/11 | 1.80 | 1.89 | 0.55 | – | 6.22 | 14.24 | -27.5 | 1021 |

Across all 66 product-clip runs, the only metric over its limit is ground excess: 18 runs, all named. The foot never reaches the bottom of a sole.

### Ground excess by clip, mm (limit 5)

| Clip | flipflop | slipper | sandal | school_shoe | casual_shoe | sneaker |
|---|---|---|---|---|---|---|
| Walk | 6.84 | 7.13 | 6.55 | 5.96 | 5.95 | 5.91 |
| Jump | 0.40 | 0.40 | 0.40 | 0.40 | 0.40 | 0.40 |
| Squat | 0.40 | 0.40 | 0.40 | 0.39 | 0.39 | 0.39 |
| Spin | 0.40 | 0.40 | 0.40 | 0.39 | 0.39 | 0.39 |
| Dance step | 6.53 | 6.76 | 6.30 | 5.83 | 5.82 | 5.80 |
| Dance mandiya | 0.50 | 0.50 | 0.50 | 0.52 | 0.52 | 0.52 |
| Dance turn | 7.01 | 7.26 | 6.76 | 6.26 | 6.24 | 6.22 |
| Moonwalk | 0.40 | 0.40 | 0.40 | 0.39 | 0.39 | 0.39 |
| Pop hits | 0.40 | 0.40 | 0.40 | 0.39 | 0.39 | 0.39 |
| Pose point | 0.40 | 0.40 | 0.40 | 0.39 | 0.39 | 0.39 |
| Toe stand | 0.40 | 0.40 | 0.40 | 0.39 | 0.39 | 0.39 |

**Cause:** in Walk, Dance step and Dance turn the foot rolls hard while near the floor. A sole has width and thickness a bare foot does not, so its edge goes further below its ground plane than the bare foot goes below y = 0. Removing this needs the feet raised per frame (IK), which is outside this subsystem, and the clips are not edited. In these frames a sole edge dips into the rendered floor by that amount.

**Context:** the bare foot itself goes up to 25.4 mm below y = 0 during these runs, mostly in the crossfade from the T-pose. So the sole's lowest point goes well below the ground plane in absolute terms (up to 52.6 mm for the sneaker, against a ground at −27.5 mm) in the same frames. That comes from the motion source, not the footwear, and it is why the metric compares the two.

### School shoe, per clip (representative of the closed shoes)

| Clip | Shell in leg mm | Through footbed mm | Outside shell mm | Ground excess mm | Attachment mm |
|---|---|---|---|---|---|
| Walk | 0.00 | 0.00 | 0.45 | 5.96 | 7.38 |
| Jump | 0.00 | 0.00 | 0.14 | 0.40 | 9.27 |
| Squat | 0.00 | 0.00 | 0.14 | 0.39 | 9.02 |
| Spin | 0.08 | 0.04 | 0.00 | 0.39 | 10.63 |
| Dance step | 0.00 | 0.00 | 0.39 | 5.83 | 11.28 |
| Dance mandiya | 0.00 | 0.00 | 0.00 | 0.52 | 10.08 |
| Dance turn | 0.03 | 0.00 | 0.43 | 6.26 | 11.19 |
| Moonwalk | 1.80 | 1.89 | 0.00 | 0.39 | 14.46 |
| Pop hits | 0.00 | 0.00 | 0.00 | 0.39 | 10.35 |
| Pose point | 1.62 | 1.65 | 0.00 | 0.39 | 14.19 |
| Toe stand | 1.74 | 1.78 | 0.44 | 0.39 | 13.18 |

Full per-clip logs for every product come from running the test: it prints one `METRIC footwear_motion` line per product and clip.

Not measured as separate metrics: toe-box and heel clearance under motion (the bind-pose values are fixed by the fit parameters; under motion, foot-outside-shell and attachment displacement stand in for them), and sole orientation (the sole follows the joints by construction, and its tilt was not reduced to a number). Heel slip for sandals and slippers is covered by attachment displacement.

## 2. Socks (`test_sock_motion`)

Declared limits: the project's motion limits (inside the body 2 %, depth 15 mm, seam gap 15 mm, stretch p95 20 %), slip against the skin anchor (toe and heel 25 mm, cuff band 12 mm). Slip is bounded by `SockRetention`'s radii by design, so it checks the mechanism; stretch, seam gap and penetration are the results that can actually fail. `Free` is the mean change of offset from the skin, showing the cloth is not skinned. Accurate (8 substeps) is gated; Interactive (4) is reported only.

### Crew socks: Accurate within every limit on 11 of 11 clips

1586 particles. Pattern 673 ms, fit 4156 ms (120 steps).

| Clip | Within | Inside worst | Depth mm | Seam gap mm | Stretch p95 | Stretch max | Speed max m/s | Toe slip mm | Heel slip mm | Cuff slip mm | Free mm | Step ms |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | yes | 4/1526 | 4.99 | 4.22 | 0.175 | 1.38 | 5.34 | 7.4 | 6.6 | 6.0 | 4.11 | 74.9 |
| Jump | yes | 2/1526 | 3.44 | 4.99 | 0.187 | 1.20 | 3.17 | 6.5 | 6.6 | 5.2 | 3.60 | 77.0 |
| Squat | yes | 1/1526 | 3.26 | 4.38 | 0.160 | 1.18 | 2.49 | 5.0 | 6.6 | 2.4 | 2.63 | 76.7 |
| Spin | yes | 2/1526 | 3.20 | 5.11 | 0.148 | 1.20 | 3.76 | 6.7 | 6.6 | 6.1 | 2.83 | 75.2 |
| Dance step | yes | 4/1526 | 4.88 | 3.72 | 0.192 | 1.24 | 13.52 | 6.5 | 6.6 | 6.6 | 4.10 | 77.0 |
| Dance mandiya | yes | 4/1526 | 3.87 | 1.28 | 0.185 | 1.23 | 4.65 | 6.5 | 6.6 | 6.6 | 4.07 | 76.7 |
| Dance turn | yes | 4/1526 | 3.57 | 6.12 | 0.190 | 1.23 | 5.26 | 6.7 | 6.6 | 6.6 | 4.18 | 81.7 |
| Moonwalk | yes | 2/1526 | 3.80 | 4.21 | 0.150 | 1.22 | 3.85 | 6.8 | 6.6 | 5.3 | 3.69 | 78.0 |
| Pop hits | yes | 1/1526 | 3.24 | 4.87 | 0.143 | 1.20 | 2.49 | 5.0 | 6.6 | 2.0 | 2.10 | 75.1 |
| Pose point | yes | 2/1526 | 3.45 | 4.46 | 0.171 | 1.27 | 8.36 | 6.7 | 6.6 | 6.6 | 3.65 | 75.9 |
| Toe stand | yes | 1/1526 | 2.78 | 4.25 | 0.136 | 1.22 | 2.49 | 6.7 | 6.6 | 1.6 | 2.80 | 76.2 |

Interactive: within every limit on 4 of 11 clips; worst stretch p95 0.274; mean step 39.3 ms. No non-finite particles at either quality.

### Ankle socks: Accurate within every limit on 9 of 11 clips

1119 particles. Pattern 680 ms, fit 1002 ms (35 steps).

| Clip | Within | Inside worst | Depth mm | Seam gap mm | Stretch p95 | Stretch max | Speed max m/s | Toe slip mm | Heel slip mm | Cuff slip mm | Free mm | Step ms |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | **no** | 4/1070 | 2.41 | 2.71 | **0.202** | 1.42 | 5.56 | 6.8 | 6.7 | 6.7 | 4.27 | 62.1 |
| Jump | yes | 3/1070 | 2.09 | 2.86 | 0.192 | 1.19 | 3.93 | 6.6 | 6.6 | 6.6 | 3.89 | 55.1 |
| Squat | yes | 2/1070 | 1.54 | 3.30 | 0.160 | 1.16 | 1.92 | 3.5 | 6.6 | 6.5 | 2.30 | 57.3 |
| Spin | yes | 2/1070 | 1.54 | 1.20 | 0.168 | 1.31 | 3.40 | 6.6 | 6.6 | 6.5 | 3.09 | 61.9 |
| Dance step | yes | 3/1070 | 3.70 | 1.79 | 0.173 | 1.22 | 13.31 | 6.8 | 6.6 | 6.6 | 3.80 | 69.4 |
| Dance mandiya | **no** | 3/1070 | 3.06 | 2.47 | **0.201** | 1.23 | 2.45 | 6.9 | 6.6 | 6.5 | 4.01 | 67.8 |
| Dance turn | yes | 4/1070 | 4.26 | 4.23 | 0.195 | 1.31 | 5.79 | 6.8 | 6.6 | 6.6 | 3.84 | 71.4 |
| Moonwalk | yes | 3/1070 | 1.72 | 1.89 | 0.159 | 1.38 | 3.66 | 7.0 | 6.7 | 6.7 | 3.40 | 63.0 |
| Pop hits | yes | 2/1070 | 1.54 | 1.59 | 0.157 | 1.17 | 2.19 | 3.5 | 6.5 | 6.5 | 1.94 | 56.5 |
| Pose point | yes | 2/1070 | 1.54 | 1.87 | 0.197 | 1.26 | 8.13 | 6.8 | 6.6 | 6.6 | 3.25 | 56.4 |
| Toe stand | yes | 2/1070 | 1.54 | 0.80 | 0.166 | 1.32 | 1.51 | 6.9 | 6.7 | 6.7 | 3.18 | 54.3 |

Interactive: within every limit on 1 of 11 clips; worst stretch p95 0.304; mean step 30.3 ms. No non-finite particles at either quality.

### Knee-high socks: Accurate within every limit on 6 of 11 clips

2713 particles. Pattern 750 ms, fit 6328 ms (120 steps).

| Clip | Within | Inside worst | Depth mm | Seam gap mm | Stretch p95 | Stretch max | Speed max m/s | Toe slip mm | Heel slip mm | Cuff slip mm | Free mm | Step ms |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | yes | 1/2639 | 1.60 | 6.21 | 0.196 | 1.58 | 5.46 | 12.0 | 9.6 | 6.6 | 7.54 | 107.9 |
| Jump | **no** | 1/2639 | 0.56 | 3.72 | **0.241** | 1.54 | 3.93 | 12.0 | 9.6 | 6.6 | 7.45 | 106.3 |
| Squat | **no** | 1/2639 | 0.12 | 1.66 | **0.205** | 1.50 | 1.32 | 12.0 | 9.6 | 6.5 | 4.74 | 113.6 |
| Spin | yes | 5/2639 | 6.48 | 2.14 | 0.199 | 1.54 | 4.81 | 12.0 | 9.6 | 6.6 | 6.94 | 108.5 |
| Dance step | **no** | 3/2639 | 0.90 | 2.97 | **0.240** | 1.61 | 13.44 | 12.0 | 9.6 | 6.6 | 7.35 | 108.8 |
| Dance mandiya | **no** | 3/2639 | 0.72 | 1.66 | **0.215** | 1.41 | 10.13 | 12.0 | 9.6 | 6.6 | 6.82 | 108.6 |
| Dance turn | **no** | 3/2639 | 2.43 | 6.31 | **0.231** | 1.68 | 9.85 | 12.0 | 9.6 | 6.6 | 6.90 | 119.3 |
| Moonwalk | yes | 1/2639 | 0.40 | 4.68 | 0.191 | 1.50 | 3.57 | 12.0 | 9.8 | 6.6 | 7.66 | 115.4 |
| Pop hits | yes | 1/2639 | 0.12 | 1.76 | 0.166 | 1.50 | 1.41 | 12.0 | 9.6 | 6.5 | 3.96 | 124.4 |
| Pose point | yes | 1/2639 | 0.12 | 1.96 | 0.185 | 1.97 | 8.51 | 12.0 | 9.6 | 6.6 | 5.73 | 123.0 |
| Toe stand | yes | 1/2639 | 0.12 | 3.21 | 0.158 | 1.50 | 1.42 | 12.0 | 9.6 | 6.6 | 7.61 | 118.1 |

Interactive: within every limit on 2 of 11 clips; worst stretch p95 0.316; mean step 58.7 ms. No non-finite particles at either quality.

### No-show socks: Accurate within every limit on 4 of 11 clips

835 particles. Pattern 470 ms, fit 2007 ms (120 steps).

| Clip | Within | Inside worst | Depth mm | Seam gap mm | Stretch p95 | Stretch max | Speed max m/s | Toe slip mm | Heel slip mm | Cuff slip mm | Free mm | Step ms |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Walk | **no** | 1/773 | 1.21 | 7.16 | **0.231** | 2.33 | 4.93 | 10.8 | 6.5 | 6.6 | 3.23 | 36.9 |
| Jump | **no** | 0/773 | 0.00 | 2.40 | **0.216** | 1.49 | 2.56 | 5.4 | 4.8 | 6.5 | 1.86 | 36.3 |
| Squat | yes | 0/773 | 0.00 | 2.02 | 0.178 | 1.35 | 1.17 | 5.4 | 2.8 | 5.5 | 1.04 | 34.5 |
| Spin | yes | 0/773 | 0.00 | 2.37 | 0.197 | 1.64 | 2.66 | 6.6 | 6.2 | 6.5 | 2.11 | 34.6 |
| Dance step | **no** | 2/773 | 1.48 | 2.97 | **0.225** | 1.62 | 13.24 | 6.7 | 6.2 | 6.6 | 2.80 | 35.0 |
| Dance mandiya | **no** | 3/773 | 1.17 | 2.28 | **0.229** | 1.56 | 2.41 | 6.5 | 5.0 | 6.5 | 2.60 | 40.9 |
| Dance turn | **no** | 1/773 | 1.35 | 4.03 | **0.241** | 2.09 | 5.79 | 7.2 | 6.6 | 6.6 | 3.20 | 34.8 |
| Moonwalk | **no** | 1/773 | 1.30 | 2.33 | **0.205** | 1.59 | 2.53 | 6.8 | 4.9 | 6.1 | 2.60 | 34.3 |
| Pop hits | yes | 0/773 | 0.00 | 2.02 | 0.178 | 1.35 | 1.17 | 5.4 | 2.3 | 4.9 | 1.04 | 35.2 |
| Pose point | **no** | 0/773 | 0.00 | 3.99 | **0.234** | 1.58 | 7.56 | 9.2 | 6.6 | 6.6 | 3.46 | 34.4 |
| Toe stand | yes | 0/773 | 0.00 | 2.02 | 0.178 | 1.37 | 1.36 | 6.7 | 2.6 | 4.6 | 2.30 | 42.4 |

Interactive: within every limit on 0 of 11 clips; worst stretch p95 0.349; mean step 18.1 ms. No non-finite particles at either quality.

### Reading these results

- **Crew socks are fully within limits at Accurate.** Ankle socks exceed only by 0.2 % and 0.07 % of stretch on two clips.
- **Knee-high and no-show socks are the weaker styles:** stretch p95 up to 0.241 on 5 and 7 clips. All entries are named, and the causes have not been isolated. Treat these two styles as usable but not clean.
- **Interactive quality mostly exceeds the stretch limit.** Stretch rises with fewer substeps, as for other garments in this project. It is reported, not gated.
- **Stretch max above 1** is a few very short edges near the toe closure and seams, in every style. It is reported and not gated, in line with the project's other cloth tests, which gate p95.
- **Speed peaks of about 13 m/s** occur in Dance step in every style, which points to the clip's foot motion; the source was not traced further.

## 3. Unsuitable or unvalidated cases

Nothing was excluded: every product and sock style ran every clip. These combinations pass their declared metrics but deserve caution:

- **Flip-flops and slippers in Toe stand, Moonwalk and Pose point:** the numbers pass, but a real flip-flop or slipper would not stay on in these motions. Attachment is kinematic, so nothing can come off.
- **Slipper shell in Toe stand** reaches 6.07 mm under the leg surface, the deepest measured shell value.
- **Socks under shoes:** shown running in captures and in the desktop smoke test, with no per-frame metric for sock against shell.
- **One body only.** Nothing here shows compatibility with other proportions.
