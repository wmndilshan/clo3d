# Footwear: motion reliability

Phase-2 results against the baseline in [FOOTWEAR_RELIABILITY_BASELINE.md](FOOTWEAR_RELIABILITY_BASELINE.md). All numbers are measured, from
`build-footwear/logs/m2/` (`LastTest_motion_r2.log` for rigid footwear, `LastTest_footwear_full_r1.log` for socks). The final full-suite run is compared in
[FOOTWEAR_FINAL_VALIDATION.md](FOOTWEAR_FINAL_VALIDATION.md).

Reporting categories, kept separate everywhere: **strict pass** (every metric within its declared limit), **named** (a listed, measured exceedance: a
known failure, never counted as a pass), **unnamed** (would fail the test), **untested**.

## A1. Ground penetration (rigid footwear)

**Cause, found by diagnostic** (`diagnostic_footwear_ground`): the worst vertex was the sole's rear bottom corner at heel strike, with the foot pitched 6–8°.
The earlier explanation ("sole width and thickness; needs IK") was wrong and is marked as such in the old documents.

**Fix (geometry, not limits):** a 10° heel bevel from 12 % of the foot's length back, and 6 mm toe spring ahead of the ball, on every flat sole
(`SoleSpec::heelBevelDeg`, `toeSpring`, both serialized and editable). Moving the shoe up was not done. The ground definition is unchanged.

| Product | Walk (before → after) | Dance step | Dance turn |
|---|---|---|---|
| slipper | 7.13 → 1.90 mm | 6.76 → 2.36 | 7.26 → 2.55 |
| school shoe | 5.96 → 1.91 | 5.83 → 2.45 | 6.26 → 2.62 |
| sneaker | 5.91 → 1.85 | 5.80 → 2.42 | 6.22 → 2.58 |

All six original products now pass all 11 clips strictly. The 18 named ground entries were removed.

## A2. Sock stretch, slip, clearance

Metrics, each measured independently (`test_sock_motion`):

- **stretch p95 / max**: positive engineering strain of every distance constraint (the knit's edges), 95th percentile and maximum over particles, worst frame.
- **slip**: toe, heel and cuff anchor points measured against the skin point they were fitted over, so slip is independent of retention.
- **skin distance p95 / max**: particle to skin. **bone drift**: particle against its fitted offset in the nearest bone's frame.
- **protrusion**: particles that end up on the skin's inside, and their depth.
- **inside fraction**: particles inside the body.

**Changes:** dome-shaped toe (closed from 30 mm before the tip; no pinched toe); the toe seam is no longer snapped in the rest state (its maximum strain
was 249 %); main ease 0 and cuff ease −3 % (was −2 % and −5 %); retention radius halved (foot 8 → 4 mm, leg 16 → 8 mm); knee-high: ease +2 %, cuff −1 %,
friction 0. Not done: making the sock rigid, pinning, excluding particles, raising the limit.

**Trade-off, measured and reported:** with less negative ease the knit carries little elastic tension except at the cuff. Retention holds the sock on the
leg, but the cloth is free within 4–8 mm of where it was fitted, so skin distance p95 is 15–18 mm. A larger retention radius made stretch worse (×1.5:
0.251, ×2.5: 0.270, no-show Dance turn), so the radius was halved instead.

| Style | Mode | Strict | Stretch p95, worst clip (baseline) | Stretch max | Toe / heel / cuff slip mm | Skin distance p95 / max mm | Protrusion mm | Inside fraction max | Step ms |
|---|---|---|---|---|---|---|---|---|---|
| crew | Accurate | **11/11** | 0.165 Dance mandiya (0.192) | 2.44 | 19.9 / 5.6 / 4.0 | 15.1 / 27.3 | 28.4 | 0.0019 | 109 |
| ankle | Accurate | **11/11** | 0.165 Dance mandiya (0.202) | 1.79 | 16.5 / 4.0 / 4.0 | 16.0 / 24.5 | 29.9 | 0.0009 | 78 |
| no-show | Accurate | **11/11** | 0.190 Dance turn (0.241) | 2.67 | 15.7 / 4.0 / 4.1 | 18.1 / 24.2 | 23.8 | 0.0012 | 57 |
| knee-high | Accurate | 10/11 + 1 named | 0.201 Dance turn (0.241) | 1.44 | 22.0 / 14.1 / 4.0 | 16.9 / 32.3 | 19.6 | 0.0022 | 184 |
| crew | Interactive | 8/11 | 0.205 Walk | 2.40 | 19.2 / 5.6 / 4.0 | 16.1 / 27.6 | 28.7 | 0.0025 | 54 |
| ankle | Interactive | 10/11 | 0.207 Walk | 2.06 | 18.3 / 4.0 / 4.0 | 17.0 / 24.6 | 29.9 | 0.0026 | 40 |
| no-show | Interactive | 4/11 | 0.259 Walk | 2.80 | 17.1 / 4.0 / 4.3 | 18.6 / 24.2 | 24.0 | 0.0061 | 29 |
| knee-high | Interactive | 6/11 | 0.228 Dance turn | 1.51 | 22.9 / 14.1 / 4.0 | 17.9 / 32.4 | 19.5 | 0.0065 | 93 |

Accurate (8 substeps) is gated, and Interactive (4 substeps) is reported, as the test was designed. **Interactive results are never counted as strict
passes.** Every Interactive exceedance is stretch p95 above 0.20. "Stretch max" is the single worst constraint, 1.4–2.8 (140–280 %). Where it sits was not
located in this phase. It stays in the report. Of the 14 named sock entries, 13 now pass and were removed, and knee-high Dance turn (0.2010) remains.

Per clip (Accurate / Interactive): see the matrix in FOOTWEAR_FINAL_VALIDATION.md §E.

## A3. Visual

Fixed and re-captured: pinched toes (dome toe), seam line and dark specks at sewn edges (the display mesh welds sewn pairs, positions and normals), tongue
softened. Captures: `sock_crew_rest_static_closeup_v2_f3.png`, `sock_ankle_rest_toe_v2_f3.png`, `school_shoe_rest_static_v2_f3.png`,
`sneaker_rest_static_closeup_v2_f3.png`.

Still visible: the pump collar's step at the vamp line; the ankle-strap heel's back stay standing off the counter; red skin tint at grazing light on the legs
(avatar skin shader, not footwear).

## Rigid footwear in motion (all 17 products, heels also at 40 and 80 mm)

Rigid footwear is a pure function of the pose, so it has no Accurate or Interactive mode: both give identical geometry. Every metric is sampled every frame
(strap crossings every sixth frame), and the worst frame and its time are reported.

| Product | Strict / 11 | Named | Shell in leg mm | Through footbed mm | Outside shell mm | Ground excess mm | Attachment mm | Strap gap mm | Strap crossings | Buckle drift mm | Pose µs/frame |
|---|---|---|---|---|---|---|---|---|---|---|---|
| flip-flop | 11 | 0 | 1.68 | 1.91 | 0 | 2.66 | 14.94 | 23.4 | 0 | 0 | — |
| slipper | 11 | 0 | 6.07 | 1.90 | 0 | 2.55 | 14.85 | — | — | — | — |
| sandal | 11 | 0 | 1.71 | 1.91 | 0 | 2.62 | 13.90 | 22.4 | 0 | 8.60 | — |
| school shoe | 11 | 0 | 1.80 | 1.89 | 0.45 | 2.62 | 14.46 | — | — | — | — |
| casual shoe | 11 | 0 | 1.80 | 1.89 | 0.52 | 2.60 | 14.45 | — | — | — | — |
| sneaker | 11 | 0 | 1.80 | 1.89 | 0.55 | 2.58 | 14.24 | — | — | — | — |
| roman | 11 | 0 | 1.74 | 1.89 | 0 | 2.54 | 15.08 | 20.5 | 0 | 8.21 | — |
| gladiator | 11 | 0 | 1.74 | 1.89 | 0 | 2.54 | 15.08 | 23.4 | 0 | 1.41 | — |
| roman ankle | 11 | 0 | 1.74 | 1.89 | 0 | 2.54 | 15.08 | 23.4 | 0 | 1.41 | — |
| gladiator calf | 11 | 0 | 1.74 | 1.89 | 0 | 2.54 | 15.08 | 23.4 | 0 | 1.41 | — |
| loafer | 9 | 2 | 1.80 | 1.89 | **10.87** | 2.63 | 14.46 | — | — | — | — |
| Mary Jane | 11 | 0 | 7.63 | 1.89 | 3.02 | 2.65 | 14.44 | 15.0 | 0 | 10.53 | — |
| stiletto 60 | 7 | 4 | **14.34** | 1.34 | 0 | **5.84** | 14.18 | — | — | — | — |
| block heel 60 | 6 | 5 | **14.34** | 1.34 | 0 | **6.72** | 14.18 | — | — | — | — |
| wedge 60 | 9 | 2 | **14.34** | 1.34 | 0 | 3.85 | 14.18 | — | — | — | — |
| platform 60 | 7 | 4 | **14.34** | 1.34 | 0 | **6.16** | 14.18 | — | — | — | — |
| ankle-strap heel 60 | 9 | 2 | 0.98 | 1.34 | 0 | **5.84** | 13.62 | 20.9 | 0 | 1.16 | — |
| stiletto / block / wedge / platform / ankle-strap @40 | 10 / 9 / 11 / 11 / 10 | 1 / 2 / 0 / 0 / 1 | ≤ 12.00 | ≤ 2.02 | 0 | ≤ 6.09 | ≤ 15.12 | | 0 | | |
| stiletto / block / wedge / platform / ankle-strap @80 | 5 / 5 / 8 / 8 / 8 | 6 / 6 / 3 / 3 / 3 | ≤ 18.16 | ≤ 2.31 | 0 | ≤ 7.09 | ≤ 14.64 | | 0 | | |

Limits: shell in leg 12 mm, through footbed 6 mm (and never out through the bottom of the sole), outside shell 6 mm, ground excess 5 mm, attachment 20 mm.
Pose time is in the logs: `pose_us` 415–1182 µs per frame for both feet (CPU, RelWithDebInfo, on a machine shared with other test runs),
and measurement about 17 ms per frame, which only the tests pay. The strap gap is the largest strap-to-skin
distance, which is at the rim anchors.

### Fixes made during this phase (measurement and code, with evidence)

1. **Overlay composed several times in a crossfade (bug in this branch's `MotionController` change).** `currentPose()` returned the pose with the overlay
   applied, and the crossfade captured that pose as its start. During a clip's first 0.5 s the heel posture was applied 2–3×: the measured local ankle angle
   at frame 0 was 91.8° for an 80 mm heel solved at 30.6°. This produced a constant 15.32 mm (80 mm heel) and 6.75 mm (60 mm) "shell in leg" in every
   clip. Fixed by capturing the crossfade from the clip pose without the overlay (`MotionController::clipPose`). Regression test in `test_footwear_heels`
   (worst quaternion error 1.2e-7 fixed; fails with the old line). The desktop app was affected the same way at every clip change.
2. **Attachment anchored to the wrong body part.** Each footwear point was compared with the nearest vertex of the ankle and foot segments, so a calf ring
   300 mm up the shin measured the knee bending (gladiator calf 26–35 mm in every clip). Now the nearest vertex of the segments the point is worn on (foot,
   ankle and shin). Same 20 mm limit; the calf gladiator measures 11.33 mm in Dance turn and passes every clip.

### Named exceedances (known failures, 44 entries, in `footwear_motion_known_limitations.inc`)

- **Heel ground excess**, Walk / Dance step / Dance turn, 5.05–7.09 mm. The heel tip leads at heel strike, and it cannot be bevelled like a flat sole.
  Gait is the flat-foot clip with the posture on top.
- **Low-cut pump shell in leg**, Moonwalk / Toe stand (and Pose point at 80 mm), 12.55–18.16 mm. The deepest vertex is the vamp's top over the ball. These
  clips bend the SMPL toe-base joint hard, and the rigid vamp front presses into the skinned forefoot. A flexing vamp or a toe joint is needed.
- **Loafer, foot outside the shell**, Moonwalk / Toe stand, 10.87 and 9.73 mm, at the instep under hard ball flexion.

Not fixed. None was hidden by changing a limit, and none counts as a pass.
