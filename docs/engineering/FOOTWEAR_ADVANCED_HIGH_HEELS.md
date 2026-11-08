# Footwear: high heels

Status: geometry, fitting, ground contact and rendering are implemented and tested at 40, 60 and 80 mm in the real pipeline. Motion results are in
[FOOTWEAR_FINAL_VALIDATION.md](FOOTWEAR_FINAL_VALIDATION.md). **This is not a claim of anatomical wearability.** The SMPL avatar has no toe joints. The raised-heel
posture is a geometric result of the existing ankle and foot joints under linear blend skinning (LBS). See [FOOTWEAR_FITTING_AND_AVATAR_LIMITATIONS.md](FOOTWEAR_FITTING_AND_AVATAR_LIMITATIONS.md).

## Products

| Key | Product | Heel structure | Upper | Default heel / platform |
|---|---|---|---|---|
| `stiletto` | Stiletto pump | Separate column, round section, narrows from `topWidth` 34 mm to `tipWidth` 9 mm; separate rubber tip (`HeelTip`) | Low-cut vamp (`vampFront` 0.66), heel counter, collar | 60 / 0 mm |
| `block_heel` | Block-heel pump | Column with rectangular section (`boxiness` 1), 44 → 34 mm | Suede, low-cut | 60 / 0 mm |
| `wedge` | Wedge | **No separate heel.** One continuous inclined sole (`Platform` region) from heel to forefoot, closed solid | Synthetic leather, low-cut | 60 / 0 mm |
| `platform` | Platform high heel | Column (40 → 16 mm, `boxiness` 0.4) **and** a forefoot platform block; heel height is measured from the ground to the heel seat, separately from the platform | Patent, low-cut | 85 / 25 mm |
| `ankle_strap_heel` | Ankle-strap heel sandal | Stiletto column and tip | Straps only: 2 forefoot straps, ankle ring, back stay, buckle | 60 / 0 mm |

All are real meshes produced by `FootwearFactory` (no shader-only heel, no render-only geometry for anything collidable). The heel column, tip, platform, sole and
upper are separate regions with their own materials (`HeelResin`, `RubberSole`, `PatentLeather`, `Suede`, `SyntheticLeather`, `BrushedMetal`).

## Parameters (`HeelDesign`, serialized under `heel` in footwear JSON v2)

`heel_height`, `platform_height`, `forefoot_thickness`, `shank_thickness`, `top_width`, `tip_width`, `tip_height`, `boxiness`, `vamp_front`, `wedge_undercut`,
plus `pose_foot` (true: the foot is posed for the heel; false: the flat foot, for the mismatch view). `FootwearSerializer::validate` rejects a heel height outside
10–160 mm, a platform that is not lower than the heel, and a tip wider than the top. The desktop exposes all of them in the Footwear tab's **Heel** section and on the command line
(`--heel-height MM`, `--flat-foot`).

## How a heel fits a flat-footed avatar

The avatar's feet are modelled flat. A heel shoe cannot fit a flat foot, so the build:

1. Solves a **pose adaptation** (`FootwearFactory::solveAdaptation`): a bisection on the ankle pitch (the ball is counter-rotated with the existing foot joint)
   until the heel seat reaches the configured heel height above the ground with the forefoot on it. It touches only the existing SMPL ankle and foot joints,
   and it is solved per side, so left and right differ by the measured asymmetry.
2. Builds the shoe around the **posed** foot. Each vertex is stored in bind space through inverse skinning, minus the pose-corrective delta, so the shoe follows
   the foot through LBS in any clip.
3. Applies the posture at run time through `MotionController::setJointOverlay`, an opt-in rotation composed onto every evaluated pose. Clip data and the
   skeleton are not changed. The overlay is off by default, and `clearJointOverlay()` returns the exact clip pose (tested: `restored.local[j] == plain.local[j]`).

Measured posture (`test_footwear_heels`, left / right):

| Heel | Ankle pitch | Heel seat as built | Forefoot top |
|---|---|---|---|
| 40 mm | 12.4° / 10.6° | 41.6 / 41.7 mm | 8.2 / 9.7 mm |
| 60 mm | 21.2° / 18.9° | 61.8 / 61.4 mm | 9.4 / 10.6 mm |
| 80 mm | 30.6° / 27.6° | 80.9 / 79.7 mm | 10.2 / 10.9 mm |
| platform 40 (+17 mm) | 5.2° / 3.7° | 40.8 / 41.3 mm | 23.9 / 25.0 mm |
| platform 60 (+25 mm) | 10.1° / 8.4° | 61.3 / 61.7 mm | 33.1 / 34.5 mm |
| platform 80 (+34 mm) | 15.2° / 13.2° | 81.7 / 81.7 mm | 42.2 / 43.7 mm |

Stiletto, block, wedge and ankle-strap heel share the same posture at each height (same seat target, same flat forefoot).

## Static validation (`test_footwear_heels`: 5 products × 3 heights × 2 sides, all pass)

Every case: sole is a closed solid in the adapted pose (0 open edges, weld 0.05 mm by distance); forefoot and heel tip on the ground (|contact| < 1 mm, measured
−0.00 / 0.00 mm); heel seat within 12 mm of the configuration (worst 1.8 mm); seat above forefoot; skin weights sum to 1; all positions finite; left and right
on their own sides; deterministic (bit-identical rebuild).

Fit around the posed foot: **0** shell vertices inside the foot, **0** foot vertices through the footbed, **0** foot vertices outside the shell, for all 30
cases. A low-cut vamp leaves the instep uncovered by design. The "outside the shell" check covers only the part of the foot the shell closes over
(`FootwearFootBuild::closedFromFraction`: the vamp front plus 6 % of foot length), not the open instep.

**Known-mismatch case (required, measured, not hidden):** the same shoe on the flat foot (`--flat-foot`):

| Heel | Flat-foot vertices through the footbed (depth) |
|---|---|
| 40 mm | 9 / 9 (2.1 / 2.0 mm) |
| 60 mm | 12 / 13 (3.7 / 3.8 mm) |
| 80 mm | 14 / 14 (4.7 / 5.5 mm) |
| platform 40 / 60 / 80 | 1 / 0, 7 / 7, 12 / 12 (≤ 2.7 mm) |

The test requires this mismatch to be non-zero: the measure would otherwise not be able to tell a posed foot from a flat one. Capture:
`images/footwear/stiletto_80mm_rest_flatfoot_mismatch_f3.png` (toes through the vamp, heel seat in the air).

## Captures (real application, `build-footwear/shots3.sh`)

`stiletto_{40,60,80}mm_rest_static_f3.png` (lateral) and `_medial_f3.png`, `stiletto_60mm_rest_static_closeup_f3.png`,
`{block_heel,wedge,platform,ankle_strap_heel}_60mm_rest_static[_closeup]_f3.png`, `stiletto_60mm_rest_sole_f3.png` (underside: heel tip, sole),
`stiletto_60mm_walk_interactive_f45.png` (ZD-ECN Walk at t = 0.75 s). JPEG viewing copies are in `images/footwear/web/`.

Visual issues seen in these captures, not fixed:

- The pump collar has a visible step where the low vamp's opening meets the quarter (all four pumps).
- On the ankle-strap heel, the back stay's loop behind the heel stands off the heel counter line.
- The camera matters: from the front-left the heel column is hidden behind the foot. Use the lateral or medial side views to judge heel shape.

## Limits

- Posture is the ankle and foot joints only. The toes cannot dorsiflex (no SMPL toe joint), so the forefoot is flat and the ball region carries the skinning
  distortion (edge-length ratios measured up to [0.76, 1.34] at 40° in the feasibility probe, `FOOTWEAR_RELIABILITY_BASELINE.md`).
- Only 40, 60 and 80 mm are tested. `validate` accepts 10–160 mm. Above about 90 mm the ankle pitch passes 35°, where the LBS foot collapses visibly (see
  the feasibility probe). Those heights are untested and not recommended.
- The posture is fixed for the shoe and composed onto the clip. Gait is not adapted (no heel-walk biomechanics), so in Walk the heel tip and forefoot leave
  the ground as the clip's flat-foot gait dictates. Ground contact through motion is measured, not enforced.
- No socks with heeled products: `make` drops the sock, and the panel says so ("Socks are not fitted to a posed heeled foot").
