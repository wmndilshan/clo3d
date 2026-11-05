# Multi-Garment Validation Matrix (2026-11-05)

Every garment the desktop app offers was run through all 11 ZD_ECN clips at both cloth qualities: Interactive (4
substeps) and Accurate (8 substeps). Each garment was fitted as the app fits it, using the same factory, fitting
pose, collider (overlap-aware outer hull) and per-garment `ClothSimSettings`, with SMPL pose correctives on.

Every metric is measured on **every frame** by `MotionClothHarness::run`:

- stretch p95 and max, with the time of the worst frame
- seam gap
- penetration depth: max, mean and RMS over penetrating particles
- penetrating particle count
- max particle speed
- non-finite particle count
- step time: mean and slowest frame
- final-frame state

The limits are those of the existing motion tests, unchanged: penetrating fraction ≤ 2%, depth ≤ 15 mm, seam gap
≤ 15 mm, stretch p95 ≤ 20%.

The legacy shell is not in the matrix: it is pinned, not sewn, and has no seams to measure.

## Reproduce
```
cmake --build build --target multi_garment_validation
build/cpp/fitting/multi_garment_validation <setin|tee|blouse|jeans|shorts|skirt|aline> <8|4>
```
Each invocation prints one `FIT` line and one `MATRIX` line per clip. The tables below were generated from those lines
by a script, not transcribed by hand.

**Step times** were measured with 6 matrix processes in parallel (blouse rows: 2 processes alongside the CTest run).
They are about 1.5–2.5× the idle-machine figures in CLOTH_PERFORMANCE_PROFILE.md, so use them to compare garments, not
as absolute performance.

## Regression check (previous milestone values reproduced)
| Garment | This matrix | Previous milestone |
|---|---|---|
| Set-in tee, Accurate | 11/11 | 11/11 |
| Set-in tee, Interactive | exceeds stretch only in Jump 31.6%, Dance mandiya 22.1%, Dance turn 20.1% | identical values |
| Revised skirt, Accurate | 11/11, worst p95 13.8%, worst seam gap 2.13 mm | identical |
| A-line skirt (reference) | 7/11, same failing clips | 7/11 |
| Grown-on tee, Accurate | 11/11 | 11/11 |

## Summary
| Garment | Accurate within limits | Interactive within limits | Worst p95 (Acc) | Worst seam gap (Acc) | Max depth (Acc) | Non-finite |
|---|---|---|---|---|---|---|
| Set-in tee | 11/11 | 8/11 | 18.3% | 0.43 mm | 7.97 mm | 0 |
| Grown-on tee | 11/11 | 10/11 | 16.4% | 0.14 mm | 7.86 mm | 0 |
| Blouse | 11/11 | 7/11 | 17.5% | 2.03 mm | 7.99 mm | 0 |
| Jeans | 6/11 | 2/11 | 33.5% | 0.73 mm | 7.87 mm | 0 |
| Denim shorts | 9/11 | 6/11 | 26.0% | 0.51 mm | 7.65 mm | 0 |
| Revised half-circle skirt | 11/11 | 9/11 | 13.8% | 2.13 mm | 7.92 mm | 0 |
| A-line skirt (regression reference) | 7/11 | 6/11 | 24.1% | 6.92 mm | 8.82 mm | 0 |

### Set-in tee, accurate (8 substeps)

| Clip | OK | Stretch p95 @t | Stretch max @t | Seam gap @t | Depth max @t | Depth mean / RMS | Penetrating @t | Max speed | Step ms (mean/max) | Final: gap, p95, inside |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | yes | 11.3% @2.57s | 217% @2.28s | 0.03 mm @0.05s | 7.95 mm @3.68s | 4.52 / 5.14 mm | 14/1722 @3.10s | 11.03 m/s | 160.3 / 254.8 | 0.01 mm, 8.2%, 3 |
| Jump | yes | 17.4% @0.97s | 441% @1.27s | 0.03 mm @1.97s | 6.18 mm @0.68s | 5.02 / 5.02 mm | 9/1722 @0.67s | 29.26 m/s | 166.0 / 257.2 | 0.00 mm, 7.9%, 0 |
| Squat | yes | 11.9% @2.77s | 191% @0.83s | 0.03 mm @0.05s | 7.90 mm @3.03s | 7.90 / 7.90 mm | 18/1722 @0.80s | 10.77 m/s | 178.7 / 317.8 | 0.01 mm, 8.2%, 0 |
| Spin | yes | 14.2% @0.75s | 290% @0.83s | 0.04 mm @1.75s | 7.79 mm @0.83s | 5.09 / 5.76 mm | 25/1722 @0.72s | 30.96 m/s | 198.8 / 540.5 | 0.01 mm, 12.0%, 0 |
| Dance step | yes | 12.4% @3.73s | 141% @3.73s | 0.38 mm @2.00s | 7.69 mm @0.35s | 7.69 / 7.69 mm | 19/1722 @0.65s | 6.15 m/s | 174.0 / 361.1 | 0.01 mm, 8.3%, 4 |
| Dance mandiya | yes | 18.3% @0.70s | 450% @4.37s | 0.43 mm @2.75s | 7.89 mm @0.63s | 7.62 / 7.62 mm | 22/1722 @0.67s | 22.77 m/s | 158.3 / 289.2 | 0.11 mm, 6.7%, 0 |
| Dance turn | yes | 12.4% @3.25s | 159% @2.52s | 0.06 mm @2.58s | 6.38 mm @0.65s | 5.01 / 5.02 mm | 13/1722 @0.65s | 7.73 m/s | 174.8 / 364.5 | 0.01 mm, 9.1%, 6 |
| Moonwalk | yes | 12.1% @1.02s | 195% @2.15s | 0.36 mm @3.78s | 7.97 mm @2.22s | 5.67 / 5.70 mm | 17/1722 @1.47s | 14.22 m/s | 177.3 / 335.6 | 0.01 mm, 8.5%, 1 |
| Pop hits | yes | 16.6% @1.70s | 416% @2.18s | 0.09 mm @1.15s | 7.93 mm @3.47s | 7.93 / 7.93 mm | 10/1722 @0.65s | 18.58 m/s | 197.1 / 371.6 | 0.01 mm, 7.4%, 0 |
| Pose point | yes | 10.1% @0.80s | 293% @2.72s | 0.04 mm @2.72s | 7.96 mm @1.00s | 7.96 / 7.96 mm | 11/1722 @0.68s | 19.43 m/s | 178.4 / 378.0 | 0.01 mm, 8.4%, 0 |
| Toe stand | yes | 11.5% @1.17s | 146% @2.53s | 0.39 mm @3.35s | 7.93 mm @2.38s | 5.02 / 5.02 mm | 9/1722 @2.55s | 10.20 m/s | 205.2 / 382.6 | 0.01 mm, 8.4%, 0 |

### Set-in tee, interactive (4 substeps)

| Clip | OK | Stretch p95 @t | Stretch max @t | Seam gap @t | Depth max @t | Depth mean / RMS | Penetrating @t | Max speed | Step ms (mean/max) | Final: gap, p95, inside |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | yes | 14.9% @1.20s | 135% @2.77s | 0.04 mm @3.43s | 7.89 mm @2.17s | 5.25 / 5.51 mm | 15/1722 @1.72s | 5.85 m/s | 80.2 / 134.3 | 0.01 mm, 11.1%, 2 |
| Jump | **no** | 31.6% @0.97s | 1015% @1.18s | 0.31 mm @1.95s | 7.61 mm @0.95s | 5.94 / 6.39 mm | 9/1722 @0.62s | 20.55 m/s | 80.2 / 150.2 | 0.02 mm, 14.1%, 0 |
| Squat | yes | 15.4% @2.33s | 177% @0.88s | 0.14 mm @0.32s | 7.96 mm @1.12s | 5.29 / 6.46 mm | 24/1722 @2.77s | 6.69 m/s | 81.4 / 119.2 | 0.01 mm, 10.9%, 0 |
| Spin | yes | 18.8% @0.85s | 341% @1.30s | 0.19 mm @1.57s | 7.82 mm @0.73s | 7.81 / 7.81 mm | 28/1722 @0.70s | 18.09 m/s | 83.0 / 166.7 | 0.04 mm, 15.4%, 0 |
| Dance step | yes | 17.5% @3.77s | 462% @3.77s | 0.16 mm @3.87s | 7.90 mm @0.57s | 4.30 / 5.58 mm | 21/1722 @0.65s | 5.54 m/s | 85.4 / 141.6 | 0.01 mm, 11.1%, 1 |
| Dance mandiya | **no** | 22.1% @0.73s | 451% @3.77s | 0.10 mm @0.70s | 7.24 mm @0.65s | 4.05 / 4.75 mm | 24/1722 @0.67s | 11.55 m/s | 81.0 / 134.3 | 0.01 mm, 11.6%, 4 |
| Dance turn | **no** | 20.1% @1.93s | 368% @3.27s | 0.04 mm @0.13s | 4.94 mm @3.78s | 4.94 / 4.94 mm | 14/1722 @0.67s | 3.74 m/s | 100.6 / 281.3 | 0.01 mm, 10.9%, 0 |
| Moonwalk | yes | 14.0% @1.08s | 185% @1.13s | 0.14 mm @0.32s | 7.75 mm @3.23s | 4.26 / 4.83 mm | 19/1722 @2.60s | 6.51 m/s | 92.5 / 190.5 | 0.01 mm, 10.3%, 0 |
| Pop hits | yes | 14.7% @1.68s | 402% @3.20s | 0.14 mm @0.32s | 5.54 mm @0.87s | 5.54 / 5.54 mm | 9/1722 @0.47s | 17.74 m/s | 81.7 / 248.8 | 0.01 mm, 9.3%, 0 |
| Pose point | yes | 13.0% @0.93s | 356% @2.65s | 0.21 mm @0.97s | 7.15 mm @0.70s | 4.19 / 4.19 mm | 9/1722 @0.47s | 16.46 m/s | 79.5 / 178.6 | 0.01 mm, 10.2%, 1 |
| Toe stand | yes | 14.9% @1.02s | 186% @2.50s | 0.14 mm @0.32s | 7.84 mm @0.75s | 4.64 / 4.90 mm | 9/1722 @0.47s | 8.27 m/s | 77.1 / 139.5 | 0.01 mm, 10.6%, 4 |

### Grown-on tee, accurate (8 substeps)

| Clip | OK | Stretch p95 @t | Stretch max @t | Seam gap @t | Depth max @t | Depth mean / RMS | Penetrating @t | Max speed | Step ms (mean/max) | Final: gap, p95, inside |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | yes | 13.3% @0.77s | 343% @1.28s | 0.02 mm @3.75s | 7.86 mm @0.60s | 3.90 / 4.77 mm | 9/1782 @0.35s | 34.32 m/s | 204.7 / 660.5 | 0.00 mm, 5.5%, 0 |
| Jump | yes | 16.4% @0.97s | 362% @1.05s | 0.03 mm @2.77s | 5.29 mm @0.72s | 3.40 / 3.89 mm | 9/1782 @0.35s | 37.35 m/s | 190.4 / 309.6 | 0.00 mm, 7.2%, 0 |
| Squat | yes | 11.8% @0.47s | 336% @0.63s | 0.03 mm @0.82s | 7.60 mm @0.82s | 5.03 / 5.52 mm | 6/1782 @0.35s | 22.14 m/s | 183.0 / 338.0 | 0.00 mm, 6.7%, 0 |
| Spin | yes | 11.8% @0.47s | 343% @0.75s | 0.14 mm @3.75s | 7.81 mm @0.72s | 3.72 / 4.47 mm | 10/1782 @0.72s | 31.23 m/s | 185.9 / 339.2 | 0.00 mm, 5.9%, 0 |
| Dance step | yes | 13.4% @3.75s | 159% @3.75s | 0.02 mm @4.05s | 7.54 mm @0.63s | 4.56 / 5.03 mm | 27/1782 @0.65s | 11.59 m/s | 226.0 / 573.8 | 0.00 mm, 11.0%, 4 |
| Dance mandiya | yes | 14.6% @2.53s | 296% @0.68s | 0.01 mm @1.18s | 4.80 mm @0.60s | 4.47 / 4.48 mm | 24/1782 @0.67s | 20.38 m/s | 194.2 / 465.0 | 0.00 mm, 5.6%, 0 |
| Dance turn | yes | 13.3% @3.23s | 294% @3.90s | 0.04 mm @0.55s | 7.83 mm @0.65s | 4.58 / 4.62 mm | 23/1782 @0.65s | 18.20 m/s | 157.3 / 273.2 | 0.00 mm, 8.5%, 0 |
| Moonwalk | yes | 11.8% @0.47s | 340% @1.40s | 0.03 mm @4.72s | 6.46 mm @0.65s | 5.04 / 5.24 mm | 6/1782 @0.35s | 21.06 m/s | 119.0 / 203.6 | 0.00 mm, 4.8%, 0 |
| Pop hits | yes | 11.8% @0.47s | 388% @2.20s | 0.00 mm @1.43s | 6.05 mm @0.35s | 5.47 / 5.47 mm | 6/1782 @0.35s | 29.55 m/s | 111.8 / 220.3 | 0.00 mm, 5.5%, 0 |
| Pose point | yes | 11.8% @0.47s | 349% @0.63s | 0.02 mm @2.55s | 6.05 mm @0.35s | 4.39 / 4.39 mm | 6/1782 @0.35s | 21.93 m/s | 132.1 / 236.4 | 0.00 mm, 8.3%, 0 |
| Toe stand | yes | 11.8% @0.47s | 375% @2.37s | 0.01 mm @2.90s | 6.05 mm @0.35s | 5.05 / 5.09 mm | 7/1782 @0.68s | 28.72 m/s | 135.4 / 240.7 | 0.00 mm, 5.6%, 0 |

### Grown-on tee, interactive (4 substeps)

| Clip | OK | Stretch p95 @t | Stretch max @t | Seam gap @t | Depth max @t | Depth mean / RMS | Penetrating @t | Max speed | Step ms (mean/max) | Final: gap, p95, inside |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | yes | 15.9% @0.90s | 382% @2.40s | 0.10 mm @3.57s | 7.92 mm @1.00s | 5.38 / 5.67 mm | 13/1782 @0.87s | 18.09 m/s | 97.1 / 179.7 | 0.00 mm, 8.0%, 0 |
| Jump | **no** | 22.3% @0.98s | 931% @1.12s | 0.03 mm @3.72s | 5.74 mm @0.65s | 4.17 / 4.17 mm | 10/1782 @0.37s | 33.81 m/s | 92.6 / 264.7 | 0.00 mm, 12.1%, 0 |
| Squat | yes | 14.7% @0.72s | 372% @0.97s | 0.00 mm @3.77s | 7.94 mm @0.73s | 4.95 / 4.96 mm | 13/1782 @0.70s | 17.69 m/s | 103.5 / 245.1 | 0.00 mm, 8.4%, 0 |
| Spin | yes | 16.2% @0.77s | 305% @0.85s | 0.00 mm @2.20s | 7.92 mm @0.68s | 4.30 / 4.39 mm | 13/1782 @0.68s | 18.09 m/s | 106.1 / 185.1 | 0.00 mm, 9.4%, 0 |
| Dance step | yes | 14.6% @3.73s | 493% @3.82s | 0.00 mm @3.47s | 7.92 mm @3.92s | 4.87 / 5.23 mm | 29/1782 @0.65s | 8.40 m/s | 86.5 / 211.7 | 0.00 mm, 12.3%, 4 |
| Dance mandiya | yes | 19.3% @0.67s | 438% @3.62s | 0.05 mm @3.10s | 7.65 mm @0.62s | 3.98 / 3.98 mm | 21/1782 @0.67s | 19.62 m/s | 103.4 / 237.0 | 0.00 mm, 8.8%, 0 |
| Dance turn | yes | 14.8% @3.23s | 440% @3.27s | 0.02 mm @3.80s | 7.90 mm @0.65s | 4.82 / 5.35 mm | 23/1782 @0.65s | 6.41 m/s | 129.0 / 266.6 | 0.00 mm, 12.5%, 4 |
| Moonwalk | yes | 14.3% @0.67s | 377% @0.77s | 0.00 mm @4.07s | 7.13 mm @0.77s | 6.31 / 6.31 mm | 10/1782 @0.78s | 17.70 m/s | 98.8 / 315.6 | 0.00 mm, 8.1%, 0 |
| Pop hits | yes | 13.8% @2.20s | 386% @2.23s | 0.06 mm @3.85s | 5.55 mm @1.33s | 5.55 / 5.55 mm | 8/1782 @0.63s | 18.05 m/s | 98.6 / 239.8 | 0.03 mm, 8.1%, 0 |
| Pose point | yes | 14.0% @2.70s | 296% @2.73s | 0.10 mm @1.33s | 7.83 mm @0.75s | 4.30 / 4.30 mm | 10/1782 @0.68s | 16.77 m/s | 89.1 / 290.8 | 0.00 mm, 9.9%, 4 |
| Toe stand | yes | 14.6% @0.97s | 369% @2.38s | 0.04 mm @1.60s | 7.07 mm @0.70s | 4.58 / 4.98 mm | 9/1782 @0.70s | 17.39 m/s | 86.9 / 248.1 | 0.00 mm, 10.2%, 0 |

### Blouse, accurate (8 substeps)

| Clip | OK | Stretch p95 @t | Stretch max @t | Seam gap @t | Depth max @t | Depth mean / RMS | Penetrating @t | Max speed | Step ms (mean/max) | Final: gap, p95, inside |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | yes | 12.3% @0.80s | 439% @2.80s | 1.18 mm @0.80s | 7.62 mm @1.43s | 4.54 / 5.27 mm | 14/1676 @0.70s | 18.68 m/s | 140.5 / 296.4 | 0.04 mm, 7.3%, 0 |
| Jump | yes | 16.4% @0.95s | 515% @1.78s | 0.84 mm @0.33s | 7.57 mm @0.75s | 3.47 / 4.81 mm | 9/1676 @0.70s | 39.64 m/s | 159.7 / 274.7 | 0.09 mm, 10.5%, 0 |
| Squat | yes | 12.0% @0.83s | 449% @0.95s | 0.92 mm @0.33s | 7.64 mm @0.92s | 4.89 / 4.91 mm | 18/1676 @0.73s | 21.88 m/s | 145.1 / 254.5 | 0.13 mm, 7.6%, 0 |
| Spin | yes | 15.1% @0.75s | 455% @2.38s | 0.92 mm @0.33s | 7.72 mm @1.35s | 5.17 / 5.69 mm | 19/1676 @0.72s | 42.53 m/s | 146.1 / 218.1 | 0.06 mm, 10.9%, 0 |
| Dance step | yes | 13.7% @3.73s | 119% @3.77s | 0.87 mm @0.35s | 7.85 mm @0.62s | 7.85 / 7.85 mm | 16/1676 @0.65s | 6.23 m/s | 148.0 / 324.8 | 0.04 mm, 10.7%, 8 |
| Dance mandiya | yes | 17.5% @0.67s | 346% @0.72s | 0.56 mm @3.02s | 6.85 mm @0.65s | 3.99 / 3.99 mm | 18/1676 @0.67s | 30.99 m/s | 142.5 / 239.8 | 0.04 mm, 5.9%, 0 |
| Dance turn | yes | 13.2% @3.25s | 111% @0.60s | 0.80 mm @0.35s | 5.25 mm @3.88s | 4.17 / 4.20 mm | 10/1676 @0.65s | 7.79 m/s | 130.7 / 209.6 | 0.07 mm, 10.7%, 4 |
| Moonwalk | yes | 12.2% @0.77s | 444% @3.35s | 2.03 mm @1.07s | 7.35 mm @0.67s | 6.76 / 6.76 mm | 13/1676 @0.78s | 33.43 m/s | 120.8 / 242.8 | 0.07 mm, 8.1%, 0 |
| Pop hits | yes | 14.1% @1.70s | 459% @3.35s | 1.02 mm @3.25s | 6.94 mm @1.70s | 4.77 / 4.96 mm | 13/1676 @0.65s | 37.76 m/s | 127.2 / 255.1 | 0.05 mm, 7.9%, 0 |
| Pose point | yes | 10.9% @0.48s | 348% @2.70s | 0.92 mm @0.33s | 7.85 mm @0.87s | 7.85 / 7.85 mm | 10/1676 @0.68s | 28.24 m/s | 126.9 / 220.2 | 0.13 mm, 9.6%, 2 |
| Toe stand | yes | 12.7% @1.07s | 141% @2.37s | 0.92 mm @0.33s | 7.99 mm @2.80s | 3.86 / 4.85 mm | 11/1676 @0.78s | 10.62 m/s | 124.5 / 205.1 | 0.10 mm, 10.5%, 4 |

### Blouse, interactive (4 substeps)

| Clip | OK | Stretch p95 @t | Stretch max @t | Seam gap @t | Depth max @t | Depth mean / RMS | Penetrating @t | Max speed | Step ms (mean/max) | Final: gap, p95, inside |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | **no** | 16.0% @1.20s | 207% @2.27s | 16.65 mm @2.87s | 8.00 mm @3.63s | 4.72 / 5.35 mm | 16/1676 @1.42s | 8.51 m/s | 71.4 / 148.0 | 0.06 mm, 13.7%, 4 |
| Jump | **no** | 29.0% @0.97s | 715% @3.85s | 1.47 mm @3.10s | 7.61 mm @0.95s | 4.34 / 4.76 mm | 9/1676 @0.65s | 18.35 m/s | 67.3 / 135.3 | 0.13 mm, 17.6%, 0 |
| Squat | yes | 14.8% @2.62s | 382% @2.63s | 12.76 mm @0.37s | 7.94 mm @1.07s | 7.94 / 7.94 mm | 22/1676 @0.93s | 10.49 m/s | 75.5 / 175.0 | 0.07 mm, 12.0%, 0 |
| Spin | yes | 19.7% @0.80s | 445% @0.82s | 12.76 mm @0.37s | 7.95 mm @0.93s | 7.12 / 7.12 mm | 29/1676 @0.72s | 19.68 m/s | 88.9 / 205.6 | 0.21 mm, 14.7%, 0 |
| Dance step | yes | 18.2% @3.75s | 501% @3.80s | 0.33 mm @0.67s | 5.34 mm @0.65s | 4.03 / 4.23 mm | 14/1676 @0.65s | 12.75 m/s | 72.8 / 134.9 | 0.08 mm, 12.4%, 6 |
| Dance mandiya | **no** | 23.5% @0.70s | 528% @2.75s | 2.75 mm @2.55s | 7.95 mm @0.67s | 5.12 / 5.85 mm | 21/1676 @0.67s | 22.84 m/s | 71.1 / 120.4 | 1.16 mm, 12.0%, 0 |
| Dance turn | yes | 18.8% @3.28s | 526% @3.30s | 1.10 mm @3.28s | 5.02 mm @0.42s | 4.20 / 4.20 mm | 12/1676 @0.65s | 4.78 m/s | 70.9 / 157.9 | 0.07 mm, 12.0%, 4 |
| Moonwalk | yes | 16.3% @1.08s | 193% @2.47s | 12.76 mm @0.37s | 7.95 mm @2.85s | 5.40 / 5.87 mm | 19/1676 @2.60s | 7.82 m/s | 80.3 / 187.1 | 0.05 mm, 12.5%, 0 |
| Pop hits | yes | 16.0% @0.82s | 449% @3.47s | 12.76 mm @0.37s | 7.92 mm @1.70s | 7.92 / 7.92 mm | 10/1676 @1.17s | 19.14 m/s | 67.0 / 140.0 | 0.14 mm, 11.1%, 0 |
| Pose point | yes | 14.3% @0.87s | 268% @2.72s | 12.76 mm @0.37s | 5.74 mm @0.77s | 5.12 / 5.12 mm | 11/1676 @0.70s | 9.80 m/s | 69.0 / 125.6 | 0.11 mm, 11.8%, 4 |
| Toe stand | **no** | 16.2% @1.02s | 154% @2.32s | 15.65 mm @0.77s | 7.91 mm @0.78s | 4.72 / 5.10 mm | 14/1676 @0.77s | 7.62 m/s | 66.5 / 104.7 | 0.08 mm, 12.5%, 2 |

### Jeans, accurate (8 substeps)

| Clip | OK | Stretch p95 @t | Stretch max @t | Seam gap @t | Depth max @t | Depth mean / RMS | Penetrating @t | Max speed | Step ms (mean/max) | Final: gap, p95, inside |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | yes | 17.8% @1.10s | 103% @1.08s | 0.26 mm @0.65s | 6.92 mm @4.87s | 3.48 / 3.80 mm | 8/2077 @3.63s | 7.43 m/s | 180.7 / 272.9 | 0.20 mm, 14.0%, 8 |
| Jump | yes | 19.5% @0.88s | 107% @0.92s | 0.28 mm @0.92s | 7.18 mm @1.82s | 5.33 / 5.33 mm | 8/2077 @0.72s | 7.29 m/s | 192.1 / 346.0 | 0.20 mm, 13.7%, 8 |
| Squat | **no** | 20.6% @1.48s | 111% @1.48s | 0.29 mm @1.48s | 4.88 mm @0.73s | 2.29 / 2.63 mm | 11/2077 @0.82s | 4.31 m/s | 197.5 / 332.1 | 0.20 mm, 13.6%, 0 |
| Spin | **no** | 20.8% @0.90s | 371% @2.52s | 0.29 mm @0.85s | 7.07 mm @1.45s | 6.02 / 6.02 mm | 19/2077 @2.47s | 29.96 m/s | 228.9 / 627.0 | 0.20 mm, 14.0%, 0 |
| Dance step | **no** | 33.3% @3.58s | 192% @3.58s | 0.36 mm @3.62s | 6.79 mm @3.15s | 5.74 / 5.74 mm | 7/2077 @3.40s | 26.10 m/s | 182.6 / 341.7 | 0.20 mm, 13.9%, 0 |
| Dance mandiya | **no** | 33.5% @3.58s | 217% @1.53s | 0.38 mm @3.62s | 5.78 mm @0.60s | 3.56 / 3.76 mm | 10/2077 @0.67s | 29.30 m/s | 197.8 / 370.0 | 0.20 mm, 14.1%, 0 |
| Dance turn | **no** | 31.6% @3.08s | 183% @3.08s | 0.36 mm @3.12s | 2.37 mm @3.88s | 2.28 / 2.28 mm | 8/2077 @3.32s | 27.54 m/s | 188.7 / 343.1 | 0.20 mm, 14.0%, 8 |
| Moonwalk | yes | 18.7% @0.68s | 103% @1.28s | 0.73 mm @3.30s | 7.87 mm @0.72s | 5.83 / 5.83 mm | 10/2077 @2.27s | 8.16 m/s | 239.2 / 439.8 | 0.20 mm, 13.5%, 4 |
| Pop hits | yes | 16.4% @0.73s | 89% @0.75s | 0.23 mm @2.22s | 4.20 mm @0.43s | 2.45 / 2.64 mm | 8/2077 @0.65s | 4.76 m/s | 233.0 / 473.8 | 0.19 mm, 13.5%, 4 |
| Pose point | yes | 16.8% @2.45s | 88% @2.68s | 0.23 mm @0.83s | 5.93 mm @3.37s | 5.41 / 5.41 mm | 6/2077 @0.35s | 8.50 m/s | 232.5 / 504.3 | 0.20 mm, 14.5%, 6 |
| Toe stand | yes | 16.4% @0.98s | 91% @0.92s | 0.23 mm @0.90s | 4.20 mm @0.43s | 2.23 / 2.63 mm | 6/2077 @0.35s | 3.79 m/s | 207.4 / 409.3 | 0.21 mm, 14.7%, 0 |

### Jeans, interactive (4 substeps)

| Clip | OK | Stretch p95 @t | Stretch max @t | Seam gap @t | Depth max @t | Depth mean / RMS | Penetrating @t | Max speed | Step ms (mean/max) | Final: gap, p95, inside |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | **no** | 25.0% @2.20s | 435% @1.23s | 0.36 mm @3.07s | 5.51 mm @0.57s | 4.68 / 4.75 mm | 8/2077 @0.58s | 26.64 m/s | 88.6 / 139.0 | 0.25 mm, 16.1%, 4 |
| Jump | **no** | 23.8% @1.05s | 137% @1.02s | 0.35 mm @1.02s | 7.30 mm @1.67s | 4.69 / 5.02 mm | 8/2077 @3.15s | 4.27 m/s | 90.7 / 160.3 | 0.24 mm, 15.1%, 8 |
| Squat | **no** | 21.5% @1.52s | 131% @1.52s | 0.33 mm @1.65s | 6.03 mm @0.87s | 4.44 / 4.67 mm | 11/2077 @2.80s | 2.58 m/s | 105.1 / 170.5 | 0.23 mm, 15.1%, 6 |
| Spin | **no** | 26.9% @0.90s | 652% @1.58s | 0.37 mm @0.87s | 7.88 mm @1.42s | 6.40 / 6.41 mm | 15/2077 @0.98s | 36.77 m/s | 94.6 / 159.4 | 0.22 mm, 17.0%, 0 |
| Dance step | **no** | 38.5% @3.58s | 537% @3.60s | 0.38 mm @3.68s | 6.58 mm @3.15s | 4.28 / 4.44 mm | 7/2077 @3.15s | 31.10 m/s | 98.5 / 195.7 | 0.26 mm, 18.8%, 0 |
| Dance mandiya | **no** | 38.7% @3.58s | 527% @3.62s | 0.42 mm @1.52s | 6.21 mm @0.68s | 4.30 / 4.44 mm | 10/2077 @0.67s | 30.29 m/s | 102.3 / 189.2 | 0.25 mm, 17.3%, 0 |
| Dance turn | **no** | 39.5% @3.08s | 532% @3.10s | 0.68 mm @2.33s | 5.51 mm @0.57s | 4.68 / 4.75 mm | 4/2077 @0.40s | 35.96 m/s | 110.5 / 189.4 | 0.24 mm, 18.3%, 0 |
| Moonwalk | **no** | 22.4% @0.70s | 165% @0.67s | 0.34 mm @0.72s | 7.60 mm @3.07s | 4.82 / 5.45 mm | 7/2077 @2.28s | 3.74 m/s | 98.7 / 242.7 | 0.24 mm, 15.5%, 0 |
| Pop hits | yes | 18.8% @0.73s | 115% @0.75s | 0.29 mm @0.75s | 6.85 mm @4.37s | 5.62 / 5.76 mm | 4/2077 @0.43s | 3.05 m/s | 92.6 / 237.1 | 0.25 mm, 15.7%, 4 |
| Pose point | **no** | 20.1% @3.38s | 326% @3.38s | 0.29 mm @0.87s | 5.22 mm @0.67s | 4.85 / 4.85 mm | 4/2077 @0.43s | 19.61 m/s | 96.9 / 215.3 | 0.25 mm, 16.0%, 0 |
| Toe stand | yes | 19.4% @0.93s | 114% @0.93s | 0.29 mm @0.93s | 6.64 mm @3.38s | 4.92 / 4.94 mm | 8/2077 @2.47s | 2.38 m/s | 110.0 / 265.0 | 0.26 mm, 16.5%, 4 |

### Denim shorts, accurate (8 substeps)

| Clip | OK | Stretch p95 @t | Stretch max @t | Seam gap @t | Depth max @t | Depth mean / RMS | Penetrating @t | Max speed | Step ms (mean/max) | Final: gap, p95, inside |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | yes | 15.4% @1.07s | 91% @2.52s | 0.29 mm @0.73s | 4.49 mm @0.65s | 4.49 / 4.49 mm | 8/1121 @0.52s | 4.45 m/s | 109.2 / 234.9 | 0.18 mm, 13.5%, 0 |
| Jump | yes | 18.4% @0.98s | 93% @0.95s | 0.31 mm @0.75s | 6.14 mm @0.68s | 4.64 / 4.65 mm | 8/1121 @0.38s | 7.76 m/s | 108.4 / 260.1 | 0.18 mm, 13.6%, 0 |
| Squat | yes | 19.3% @1.42s | 134% @2.67s | 0.37 mm @1.13s | 5.44 mm @0.73s | 3.82 / 3.83 mm | 18/1121 @0.82s | 3.82 m/s | 108.9 / 172.0 | 0.17 mm, 13.5%, 0 |
| Spin | **no** | 18.3% @1.48s | 119% @2.47s | 0.22 mm @0.77s | 7.65 mm @0.97s | 7.63 / 7.63 mm | 28/1121 @0.70s | 6.62 m/s | 122.2 / 228.5 | 0.18 mm, 13.5%, 0 |
| Dance step | yes | 19.2% @3.60s | 131% @3.60s | 0.51 mm @0.63s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1121 @0.00s | 8.92 m/s | 146.6 / 299.3 | 0.18 mm, 13.0%, 0 |
| Dance mandiya | **no** | 26.0% @1.58s | 201% @1.60s | 0.25 mm @3.62s | 6.46 mm @0.67s | 3.56 / 3.83 mm | 9/1121 @0.67s | 18.92 m/s | 125.8 / 273.5 | 0.17 mm, 12.8%, 0 |
| Dance turn | yes | 19.8% @3.10s | 120% @3.10s | 0.35 mm @1.05s | 4.28 mm @0.47s | 2.57 / 2.84 mm | 8/1121 @0.52s | 8.59 m/s | 118.1 / 258.4 | 0.18 mm, 13.9%, 0 |
| Moonwalk | yes | 17.2% @2.02s | 162% @1.53s | 0.48 mm @2.07s | 7.57 mm @3.08s | 4.70 / 5.32 mm | 10/1121 @3.42s | 8.25 m/s | 122.9 / 243.2 | 0.18 mm, 13.6%, 0 |
| Pop hits | yes | 15.7% @0.75s | 104% @2.93s | 0.21 mm @2.25s | 5.35 mm @0.52s | 3.44 / 3.44 mm | 8/1121 @0.40s | 3.68 m/s | 111.3 / 233.8 | 0.18 mm, 13.2%, 6 |
| Pose point | yes | 15.4% @2.67s | 88% @2.70s | 0.20 mm @0.78s | 5.45 mm @2.87s | 4.73 / 4.84 mm | 8/1121 @0.40s | 3.84 m/s | 124.7 / 278.9 | 0.18 mm, 13.3%, 4 |
| Toe stand | yes | 15.8% @1.15s | 76% @0.45s | 0.20 mm @0.87s | 5.36 mm @0.67s | 3.44 / 3.44 mm | 8/1121 @0.40s | 5.00 m/s | 119.5 / 317.9 | 0.19 mm, 13.5%, 6 |

### Denim shorts, interactive (4 substeps)

| Clip | OK | Stretch p95 @t | Stretch max @t | Seam gap @t | Depth max @t | Depth mean / RMS | Penetrating @t | Max speed | Step ms (mean/max) | Final: gap, p95, inside |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | yes | 19.8% @1.37s | 112% @1.37s | 0.25 mm @1.40s | 4.23 mm @0.62s | 4.22 / 4.22 mm | 8/1121 @0.50s | 2.88 m/s | 58.5 / 117.5 | 0.21 mm, 14.5%, 0 |
| Jump | **no** | 24.3% @1.02s | 128% @1.02s | 0.33 mm @1.02s | 6.85 mm @1.72s | 4.25 / 4.53 mm | 10/1121 @1.70s | 3.55 m/s | 59.0 / 113.1 | 0.21 mm, 14.8%, 0 |
| Squat | yes | 19.7% @1.23s | 135% @2.70s | 1.41 mm @2.73s | 4.31 mm @0.53s | 3.37 / 3.37 mm | 16/1121 @0.83s | 2.74 m/s | 52.7 / 105.6 | 0.21 mm, 14.3%, 6 |
| Spin | **no** | 21.8% @1.47s | 139% @2.60s | 0.27 mm @0.82s | 7.93 mm @2.22s | 6.60 / 6.60 mm | 18/1121 @2.47s | 4.07 m/s | 54.9 / 112.4 | 0.20 mm, 14.7%, 0 |
| Dance step | **no** | 25.8% @3.60s | 225% @3.60s | 0.32 mm @0.72s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1121 @0.00s | 8.33 m/s | 70.6 / 167.2 | 0.21 mm, 14.7%, 0 |
| Dance mandiya | **no** | 26.0% @1.58s | 238% @1.62s | 0.31 mm @3.65s | 6.23 mm @0.68s | 3.87 / 4.09 mm | 10/1121 @0.67s | 12.27 m/s | 55.3 / 87.8 | 0.21 mm, 14.4%, 0 |
| Dance turn | **no** | 25.3% @3.10s | 237% @3.10s | 0.31 mm @3.15s | 4.81 mm @3.35s | 4.81 / 4.81 mm | 8/1121 @0.50s | 9.29 m/s | 57.1 / 148.3 | 0.21 mm, 14.3%, 4 |
| Moonwalk | yes | 18.6% @0.67s | 146% @3.07s | 0.35 mm @2.72s | 7.92 mm @1.88s | 5.31 / 5.68 mm | 9/1121 @1.88s | 3.93 m/s | 52.7 / 97.8 | 0.20 mm, 15.0%, 0 |
| Pop hits | yes | 17.8% @0.80s | 99% @3.22s | 0.26 mm @2.28s | 4.31 mm @0.53s | 3.94 / 3.94 mm | 8/1121 @0.50s | 2.45 m/s | 57.3 / 140.9 | 0.21 mm, 14.9%, 0 |
| Pose point | yes | 17.4% @2.65s | 89% @2.70s | 0.23 mm @2.72s | 4.39 mm @1.30s | 4.39 / 4.39 mm | 8/1121 @0.50s | 3.57 m/s | 58.8 / 126.3 | 0.21 mm, 14.5%, 0 |
| Toe stand | yes | 17.6% @0.95s | 88% @0.97s | 0.23 mm @0.90s | 4.31 mm @0.53s | 2.83 / 2.91 mm | 8/1121 @0.50s | 2.02 m/s | 59.3 / 109.9 | 0.21 mm, 14.9%, 0 |

### Revised half-circle skirt, accurate (8 substeps)

| Clip | OK | Stretch p95 @t | Stretch max @t | Seam gap @t | Depth max @t | Depth mean / RMS | Penetrating @t | Max speed | Step ms (mean/max) | Final: gap, p95, inside |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | yes | 3.8% @2.18s | 84% @3.40s | 1.20 mm @2.00s | 0.01 mm @3.40s | 0.01 / 0.01 mm | 1/1940 @3.40s | 17.62 m/s | 183.7 / 333.6 | 0.00 mm, 1.5%, 0 |
| Jump | yes | 9.8% @1.00s | 52% @1.00s | 1.17 mm @1.38s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1940 @0.00s | 4.35 m/s | 193.9 / 332.0 | 0.00 mm, 1.4%, 0 |
| Squat | yes | 3.1% @2.18s | 79% @0.87s | 0.31 mm @2.87s | 5.31 mm @2.83s | 3.42 / 3.58 mm | 4/1940 @2.73s | 6.48 m/s | 210.6 / 392.7 | 0.00 mm, 1.3%, 0 |
| Spin | yes | 6.7% @1.55s | 125% @2.63s | 0.89 mm @1.53s | 6.01 mm @2.48s | 2.79 / 3.17 mm | 14/1940 @2.48s | 7.87 m/s | 193.2 / 378.1 | 0.00 mm, 1.7%, 0 |
| Dance step | yes | 7.5% @3.58s | 46% @2.03s | 2.13 mm @2.55s | 0.29 mm @0.60s | 0.29 / 0.29 mm | 1/1940 @0.60s | 9.72 m/s | 186.0 / 387.4 | 0.00 mm, 1.3%, 0 |
| Dance mandiya | yes | 13.8% @3.58s | 232% @1.37s | 1.68 mm @0.73s | 7.92 mm @0.77s | 6.33 / 6.42 mm | 14/1940 @0.68s | 16.39 m/s | 189.6 / 322.6 | 0.00 mm, 1.8%, 0 |
| Dance turn | yes | 7.7% @3.10s | 44% @2.83s | 1.98 mm @1.55s | 0.18 mm @0.60s | 0.18 / 0.18 mm | 1/1940 @0.60s | 11.15 m/s | 173.3 / 333.4 | 0.00 mm, 1.6%, 0 |
| Moonwalk | yes | 2.7% @1.65s | 85% @0.72s | 0.18 mm @3.75s | 6.55 mm @3.03s | 6.55 / 6.55 mm | 9/1940 @0.78s | 6.92 m/s | 198.2 / 398.0 | 0.00 mm, 1.4%, 0 |
| Pop hits | yes | 2.9% @3.20s | 20% @2.73s | 0.35 mm @0.83s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1940 @0.00s | 2.97 m/s | 193.8 / 563.9 | 0.00 mm, 1.4%, 0 |
| Pose point | yes | 2.2% @0.02s | 19% @0.02s | 0.12 mm @3.10s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1940 @0.00s | 2.28 m/s | 173.0 / 400.8 | 0.00 mm, 1.4%, 0 |
| Toe stand | yes | 2.2% @0.02s | 19% @0.02s | 0.14 mm @0.85s | 0.24 mm @2.57s | 0.24 / 0.24 mm | 1/1940 @2.57s | 3.98 m/s | 143.5 / 328.7 | 0.00 mm, 1.4%, 0 |

### Revised half-circle skirt, interactive (4 substeps)

| Clip | OK | Stretch p95 @t | Stretch max @t | Seam gap @t | Depth max @t | Depth mean / RMS | Penetrating @t | Max speed | Step ms (mean/max) | Final: gap, p95, inside |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | yes | 8.9% @1.07s | 82% @2.20s | 1.30 mm @2.15s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1940 @0.00s | 4.41 m/s | 103.3 / 242.2 | 0.00 mm, 3.7%, 0 |
| Jump | yes | 19.4% @1.02s | 100% @1.03s | 0.73 mm @1.37s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1940 @0.00s | 3.80 m/s | 93.8 / 352.7 | 0.00 mm, 3.7%, 0 |
| Squat | yes | 5.7% @2.38s | 92% @2.85s | 0.86 mm @2.97s | 5.54 mm @2.85s | 2.48 / 2.98 mm | 5/1940 @0.80s | 7.68 m/s | 88.4 / 139.3 | 0.13 mm, 3.6%, 0 |
| Spin | yes | 16.3% @1.68s | 102% @2.45s | 1.98 mm @2.70s | 5.16 mm @2.48s | 4.05 / 4.05 mm | 13/1940 @2.48s | 7.38 m/s | 92.6 / 223.5 | 0.00 mm, 3.8%, 0 |
| Dance step | yes | 19.6% @3.60s | 160% @2.42s | 3.13 mm @0.87s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1940 @0.00s | 16.58 m/s | 93.7 / 230.9 | 0.00 mm, 3.8%, 0 |
| Dance mandiya | **no** | 21.0% @3.60s | 230% @1.35s | 0.47 mm @3.88s | 8.31 mm @0.70s | 5.01 / 5.33 mm | 13/1940 @0.67s | 17.63 m/s | 99.9 / 287.4 | 0.00 mm, 3.8%, 0 |
| Dance turn | **no** | 21.6% @3.10s | 269% @3.08s | 2.88 mm @2.18s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1940 @0.00s | 19.82 m/s | 81.8 / 174.1 | 0.01 mm, 3.8%, 0 |
| Moonwalk | yes | 5.2% @3.03s | 77% @2.85s | 0.49 mm @2.17s | 7.86 mm @1.92s | 6.15 / 6.15 mm | 7/1940 @0.78s | 4.96 m/s | 102.0 / 209.9 | 0.00 mm, 3.6%, 0 |
| Pop hits | yes | 8.5% @0.78s | 38% @2.82s | 0.94 mm @1.40s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1940 @0.00s | 2.11 m/s | 100.1 / 241.8 | 0.00 mm, 3.7%, 0 |
| Pose point | yes | 5.1% @2.70s | 25% @2.70s | 0.00 mm @0.52s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1940 @0.00s | 2.03 m/s | 89.6 / 188.7 | 0.00 mm, 3.7%, 0 |
| Toe stand | yes | 4.8% @0.90s | 20% @2.93s | 0.19 mm @3.43s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1940 @0.00s | 1.70 m/s | 102.0 / 395.2 | 0.00 mm, 3.6%, 0 |

### A-line skirt (regression reference), accurate (8 substeps)

| Clip | OK | Stretch p95 @t | Stretch max @t | Seam gap @t | Depth max @t | Depth mean / RMS | Penetrating @t | Max speed | Step ms (mean/max) | Final: gap, p95, inside |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | yes | 13.5% @1.10s | 66% @1.72s | 2.07 mm @1.27s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1170 @0.00s | 4.79 m/s | 108.9 / 228.6 | 1.44 mm, 11.4%, 0 |
| Jump | yes | 16.2% @1.10s | 79% @0.82s | 3.27 mm @0.83s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1170 @0.00s | 6.72 m/s | 107.9 / 173.6 | 1.05 mm, 8.2%, 0 |
| Squat | yes | 14.1% @1.38s | 106% @2.70s | 4.78 mm @2.38s | 5.33 mm @2.85s | 4.17 / 4.17 mm | 11/1170 @2.77s | 6.33 m/s | 102.5 / 257.4 | 1.70 mm, 9.9%, 0 |
| Spin | **no** | 16.3% @1.52s | 71% @1.28s | 6.92 mm @2.47s | 7.99 mm @1.42s | 7.79 / 7.79 mm | 25/1170 @2.48s | 10.52 m/s | 103.5 / 198.9 | 1.51 mm, 11.3%, 0 |
| Dance step | **no** | 22.0% @0.62s | 88% @1.80s | 5.27 mm @2.57s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1170 @0.00s | 8.84 m/s | 148.6 / 321.0 | 2.30 mm, 10.8%, 0 |
| Dance mandiya | **no** | 23.8% @0.60s | 211% @1.25s | 6.56 mm @1.45s | 8.82 mm @0.72s | 5.79 / 6.12 mm | 18/1170 @0.68s | 23.87 m/s | 109.4 / 239.6 | 1.66 mm, 10.8%, 0 |
| Dance turn | **no** | 24.1% @0.62s | 72% @0.67s | 3.43 mm @2.98s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1170 @0.00s | 10.98 m/s | 133.0 / 517.3 | 0.75 mm, 11.4%, 0 |
| Moonwalk | yes | 13.0% @0.70s | 75% @1.33s | 6.32 mm @3.35s | 6.11 mm @0.80s | 5.30 / 5.30 mm | 7/1170 @0.73s | 14.62 m/s | 103.0 / 271.1 | 0.01 mm, 11.7%, 0 |
| Pop hits | yes | 12.9% @0.68s | 74% @0.70s | 3.16 mm @2.23s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1170 @0.00s | 4.12 m/s | 79.1 / 170.7 | 0.36 mm, 11.4%, 0 |
| Pose point | yes | 12.2% @0.87s | 59% @2.63s | 1.23 mm @0.82s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1170 @0.00s | 2.89 m/s | 69.9 / 152.0 | 0.88 mm, 11.2%, 0 |
| Toe stand | yes | 12.5% @0.93s | 65% @0.68s | 4.03 mm @2.57s | 0.58 mm @2.53s | 0.58 / 0.58 mm | 2/1170 @2.53s | 4.07 m/s | 65.7 / 75.5 | 1.08 mm, 11.6%, 0 |

### A-line skirt (regression reference), interactive (4 substeps)

| Clip | OK | Stretch p95 @t | Stretch max @t | Seam gap @t | Depth max @t | Depth mean / RMS | Penetrating @t | Max speed | Step ms (mean/max) | Final: gap, p95, inside |
|---|---|---|---|---|---|---|---|---|---|---|
| Walk | yes | 15.5% @3.43s | 63% @2.70s | 3.64 mm @1.72s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1170 @0.00s | 3.57 m/s | 52.8 / 91.5 | 0.14 mm, 12.2%, 0 |
| Jump | **no** | 23.8% @1.07s | 72% @2.72s | 3.27 mm @1.02s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1170 @0.00s | 4.38 m/s | 49.7 / 150.5 | 0.01 mm, 12.5%, 0 |
| Squat | yes | 14.8% @2.10s | 87% @2.95s | 3.52 mm @1.18s | 5.33 mm @2.83s | 3.07 / 3.24 mm | 8/1170 @2.75s | 3.33 m/s | 48.9 / 138.4 | 0.02 mm, 12.2%, 0 |
| Spin | **no** | 33.0% @1.67s | 115% @1.63s | 5.35 mm @2.50s | 7.85 mm @1.42s | 5.55 / 5.75 mm | 19/1170 @2.48s | 6.61 m/s | 55.4 / 101.9 | 0.49 mm, 12.4%, 0 |
| Dance step | **no** | 31.5% @0.60s | 152% @0.60s | 13.78 mm @2.07s | 7.20 mm @2.05s | 4.02 / 4.60 mm | 5/1170 @2.07s | 13.07 m/s | 66.6 / 150.6 | 1.13 mm, 12.7%, 0 |
| Dance mandiya | **no** | 32.4% @0.60s | 212% @0.60s | 11.44 mm @3.58s | 10.70 mm @1.15s | 7.72 / 7.72 mm | 16/1170 @1.07s | 14.51 m/s | 77.3 / 177.7 | 1.01 mm, 12.0%, 0 |
| Dance turn | **no** | 30.5% @0.63s | 185% @0.62s | 6.78 mm @2.35s | 0.04 mm @2.83s | 0.04 / 0.04 mm | 1/1170 @2.83s | 14.42 m/s | 64.0 / 246.5 | 0.01 mm, 12.6%, 0 |
| Moonwalk | yes | 14.3% @0.67s | 78% @2.15s | 4.86 mm @2.50s | 8.24 mm @0.75s | 6.02 / 6.02 mm | 8/1170 @0.77s | 3.53 m/s | 54.5 / 123.4 | 0.01 mm, 12.3%, 0 |
| Pop hits | yes | 13.8% @2.83s | 66% @3.27s | 2.20 mm @0.67s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1170 @0.00s | 2.47 m/s | 61.0 / 277.1 | 0.01 mm, 12.0%, 0 |
| Pose point | yes | 12.8% @2.70s | 57% @2.62s | 1.90 mm @1.40s | 0.00 mm @0.00s | 0.00 / 0.00 mm | 0/1170 @0.00s | 2.17 m/s | 48.1 / 118.0 | 0.23 mm, 12.2%, 0 |
| Toe stand | yes | 13.8% @0.93s | 59% @0.70s | 2.23 mm @2.23s | 1.02 mm @2.57s | 1.02 / 1.02 mm | 2/1170 @2.55s | 2.14 m/s | 54.3 / 144.8 | 0.19 mm, 12.3%, 0 |

## Notes on outliers
- **Stretch max and max speed are single-particle extremes, not gated.** For the blouse they reach 100–515% and 6–43 m/s. They occur on the free front-opening edges between buttons, where a corner particle whips during fast moves. The gated p95 stays ≤ 17.5% at Accurate. Reported so that nothing is hidden.
- **Penetration peaks at 0.6–0.8 s in most runs.** That is the end of the 0.5 s crossfade from the fitting pose into the clip.
- **Known limitations** (gated tests waive only the metric named; everything else stays gated):

  | Garment / quality | Clip | Exceeds |
  |---|---|---|
  | Set-in tee, Interactive (pre-existing) | Jump, Dance mandiya, Dance turn | stretch |
  | Jeans, Accurate | Squat, Spin, Dance step, Dance mandiya, Dance turn | stretch |
  | Shorts, Accurate | Dance mandiya | stretch |
  | Shorts, Accurate | Spin | penetrating fraction (2.5%) |

  Analysis: JEANS_PATTERN_AND_FITTING.md and DENIM_SHORTS_PATTERN_AND_FITTING.md.
- Interactive results of the new garments, the grown-on tee and both skirts are reported, not gated, as before.
