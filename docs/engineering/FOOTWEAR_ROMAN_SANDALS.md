# Footwear: Roman and gladiator sandals

Status: four products are built in the real pipeline and pass `test_footwear_roman` (strap counts, spacing, clearance, attachment, ground, left and right,
**zero strap-strap intersections**, determinism). Motion results are in [FOOTWEAR_FINAL_VALIDATION.md](FOOTWEAR_FINAL_VALIDATION.md).

## Products (defaults from `FootwearDefinition::make`)

| Key | Product | Forefoot | Crossed X pairs | Rings (ankle + calf) | Heel strap | Back stay | Front lacing | Toe loop | Strap width |
|---|---|---|---|---|---|---|---|---|---|
| `roman` | Minimal Roman | 1 | 1 | 0 | yes, carries the buckle | no | no | no | 14 mm |
| `gladiator` | Multi-strap gladiator | 2 | 1 | 1 + 0 | no (ring + side stays) | no | no | yes | 11 mm |
| `roman_ankle` | Ankle-high Roman | 2 | 1 | 2 + 0 | no | yes | no | yes | 11 mm |
| `gladiator_calf` | Calf-height gladiator | 2 | 1 | 2 + 4 | no | yes | yes (crossed between rings) | yes | 11 mm |

Strap counts as built per foot: 4, 8, 10 and 24 straps. Every strap is a closed rectangular-section tube (`addStrap`) with thickness 2.8 mm, skin-carried per
vertex, so it bends with the leg. The sole is a rigid closed solid on the ground (|min y − ground| < 0.1 mm). Buckles (`BrushedMetal`) are a frame and a
tongue on the first ring, or on the heel strap's lateral side when there is no ring.

## Strap geometry

- **Across the foot** (`dropPath`): each strap keeps its planned plan line between two rim anchors on the sole. Its height comes from searching down from above
  the foot until it is within the clearance (2.6 mm) of the surface. Searching from above avoids two failure modes: under the arch a search from below stops
  in the gap and runs the strap under the foot, and above the ankle a point is inside the leg all the way up. The path is then resampled by arc length, so
  the steep sides of the foot get as many samples as the top. The section is level across the strap's plan line and turns to lie on the surface where the
  foot is near.
- **Crossed pairs** are X shapes. The two straps of a pair leave the rim a strap width plus a margin apart (span = `crossSpacing` − width − 4 mm) and meet
  in the middle. The upper strap is held a strap thickness plus 1.5 mm above the lower one wherever their plans overlap (`StrapLayer`), so they lie on each
  other. Pairs stop where they would climb the shin: the X's middle must be below 1.15 × ankle height and its back end ahead of 28 % of the foot.
  **`crossPairs` is therefore a maximum, not an exact count.** On this avatar one pair fits behind two forefoot straps. The test
  "more than the instep holds" asks for 4 pairs and checks that fewer are built and none climbs the leg.
- **Rings** go around the leg above the ankle (first at ankle height + 32 mm), nearly level (height range < 40 mm), spaced `wrapSpacing` (42 mm) at the ankle
  and 1.25 × that on the calf, and stop below the knee.
- **Side stays** tie the first ring to the sole on both sides, from the rim at 27 % of foot length to the top of the ring (one strap thickness plus 2.8 mm
  out). **Back stay** runs from the heel up the back to the top ring. **Front lacing** crosses between successive rings, laid 4.8 mm further out than the
  rings so it passes over them.

## Static validation (`test_footwear_roman`)

| Product | Straps / foot | Strap triangles | Min clearance to skin | Max gap | Strap–strap crossing pairs |
|---|---|---|---|---|---|
| roman | 4 | 1488 | 1.39 / 1.40 mm | 20.0 / 20.5 mm | 0 / 0 |
| gladiator | 8 | 2232 | 1.39 / 1.39 mm | 22.8 / 23.4 mm | 0 / 0 |
| roman_ankle | 10 | 2840 | 1.39 / 1.39 mm | 22.8 / 23.4 mm | 0 / 0 |
| gladiator_calf | 24 | 5664 | 1.39 / 1.39 mm | 22.8 / 23.4 mm | 0 / 0 |

"Max gap" is at the rim anchors, where the strap rises from the sole rim (outside the foot's footprint) to the foot. Away from the anchors the straps sit
within a few mm of the skin. Crossings are exact separating-axis triangle–triangle tests between every pair of distinct straps
(`countIntersections`); the known-intersection case for that test is in `test_footwear_contact`.

### Failed iterations kept for the record

The first strap system failed this test, with 40 crossing triangle pairs on the minimal Roman and 951 on the gladiator. Causes: (1) parallel straps converged
because the closest-surface pull slid them along the slope of the instep; (2) crossed pairs were shallow near-parallels 14 mm apart at the rim with an 11 mm
width, so they overlapped along most of their length; (3) the third gladiator pair reached the ankle, heel strap and side stays; (4) the side stays and the
heel strap started from the same rim point; (5) a height search from above started inside the leg behind the instep and produced a strap 38 mm inside the
leg; (6) a round layer reach caught heights further up the side of the foot and floated a strap 47 mm off it; (7) the calf-ring height used `i × spacing ×
1.25` instead of accumulating, which made a 63 mm jump at the first calf ring. All seven were fixed in the geometry. None was fixed by changing a limit.

## Parameters (`StrapDesign`, serialized under `straps`)

`forefoot_straps` (0–6), `forefoot_spacing`, `cross_pairs` (0–8, a maximum), `cross_spacing`, `ankle_wraps` (0–6), `calf_wraps` (0–12; rings that would pass
the knee are not built), `wrap_spacing`, `heel_strap`, `back_stay`, `front_lacing`, `toe_loop`, `buckle`, `width`, `thickness`. Round trip is exact
(`back.straps == e.straps`). Left and right have the same strap list in the same order. Desktop: Footwear tab → **Straps**.

## Captures

`roman_rest_static_f3.png`, `gladiator_rest_static_f3.png`, `roman_ankle_rest_static_f3.png`, `gladiator_calf_rest_static_f3.png` (+ `_front_f3`,
`_closeup_f3`), `gladiator_calf_rest_static_high_f3.png`, `roman_walk_interactive_f45.png`, `gladiator_calf_walk_interactive_f45.png` (ZD-ECN Walk, t = 0.75 s),
`gladiator_jump_interactive_f60.png` (ZD-ECN Jump, t = 1.0 s).

## Limits

- Straps are rigid skinned geometry, not cloth: they do not slide, stretch or tighten. "Strap slip" in motion is the drift of a strap point relative to the
  bone it is skinned to, which is zero by construction for single-bone points. The meaningful motion measures are strap-skin gap, strap penetration of the
  deforming leg, strap-strap crossings under LBS, and buckle drift (`test_footwear_motion`).
- Ring tightness is a geometric clearance (2.6 mm), not a pressure.
- The calf rings follow the SMPL calf, whose skinning collapses in deep knee flexion (Squat). Penetration there is measured in motion and reported.
