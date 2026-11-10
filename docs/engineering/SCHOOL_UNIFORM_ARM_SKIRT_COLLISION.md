# School Uniform: Arms and Hands Through the Skirt

> **Update, later on 2026-11-08.** With the exterior collision (the new default), arm-skirt frames fell further in 9 of 11 Accurate clips. Walk is 89 of 292 frames, from 211 with the arm-side rule and 248 with the legacy hull. Two clips rose from the arm-side rule: Pop hits (5 → 16; legacy 2) and Mandiya (68 → 109; legacy 245). A triangle-level contact response was built and tested (`SCHOOL_UNIFORM_TRIANGLE_CONTACT_IMPLEMENTATION.md`). It clears Walk (89 → 0 frames) but is **off**: it costs 3-4× the step time and opens seams, and in Dance mandiya the hand is sunk 80 mm into the thigh, so the skirt has no valid place there. **Hands still pass into the skirt.** Final counts: `SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md`. The text below is the earlier record, unchanged.

Status on 2026-11-08 (first investigation). In motion captures, the hands and arms come down over the gathered skirt and pass into it, and the fingers poke through. Penetration did not see this: the cloth was not inside the body. A real measure now exists. **Contact frames fell in 7 of 11 Accurate clips (in Dance step only from 59 to 57) and rose in 4. The defect is not fixed.**

## The measure

`ArmClothIntersector` (`cpp/fitting/ArmClothIntersection.h`) tests every arm triangle against every cloth triangle for a true triangle-triangle intersection. It uses a separating-axis test in double precision (`cpp/geometry/TriangleIntersection.h`) and a bounding-box prefilter. Arm triangles are split by the SMPL segment of their vertices: upper arm, forearm, hand. For each frame it reports:

- intersecting pairs, in total and by region,
- cloth vertices inside the arm, and their worst depth.

It reads positions only and changes nothing. `test_school_uniform_motion_cloth` reports it per clip as `METRIC arm_cloth` (skirt and bodice separately). It is reported, not gated: there is no agreed limit yet.

`test_arm_cloth_intersection` checks it on constructed cases:

| Case | Expected |
|---|---|
| Cloth straight through an arm | Pairs found, depth about 5 mm (bound > 3 mm) |
| Cloth 5 mm and 0.5 mm from the arm | No pairs |
| Cloth wrapped around the arm without touching | No pairs |
| A finger between cloth vertices, no vertex inside | **52 pairs, while vertex penetration reads 0** |
| Far apart | No pairs |

The fourth case is why vertex penetration missed this: a thin finger can pass between particles without any particle being inside it.

**Depth is not reliable where arm and torso overlap.** It is measured against the overlap hull, and at the crease the sign can flip. `test_arm_side_rule` documents one such case, where the hull reads 32.7 mm *outside*. Use pair counts, not depth, to judge this defect.

## Before and after, Accurate

Before: the same binary with `--arm-side 0`, which reproduces the earlier matrix exactly (Walk: 13/3796 penetrating, 7.88 mm). After: the default garment. "Frames" are frames with any arm-skirt pair. "Hand" is the share of pairs that involve hand triangles.

| Clip | Frames before | Frames after | Worst pairs before | After | Hand share after |
|---|---|---|---|---|---|
| Walk | 248/292 | 211/292 | 399 | 295 | 86% |
| Jump | 33/231 | 14/231 | 86 | 54 | 31% |
| Squat | 146/255 | 66/255 | 266 | 273 | 79% |
| Spin | 176/231 | **194/231** | 327 | **566** | 16% |
| Dance step | 59/292 | 57/292 | 121 | 152 | 100% |
| Dance mandiya | 245/292 | 68/292 | 309 | 451 | 19% |
| Dance turn | 28/262 | 4/262 | 58 | 96 | 100% |
| Moonwalk | 253/292 | 185/292 | 233 | 263 | 73% |
| Pop hits | 2/292 | 5/292 | 30 | 23 | 100% |
| Pose point | 8/231 | **44/231** | 215 | 206 | 94% |
| Toe stand | 16/231 | 17/231 | 65 | 25 | 49% |

- The roll-up fix (`SCHOOL_UNIFORM_ROLLUP_ROOT_CAUSE.md`) cut the frames with contact in Dance mandiya from 245 to 68, Squat from 146 to 66, and Jump, Dance turn and Moonwalk too. Walk is still in contact in 72% of frames.
- **Worse:** Spin, with more frames and the worst count, and Pose point, from 8 to 44 frames. Worst-frame counts rose in several clips even where frames fell.
- In most clips the hands do most of it. In Spin and Dance mandiya the forearm and upper arm make up most of the pairs (Spin: upper 127, forearm 164, hand 275 at the worst frame).

## Cause

**Hands and fingers.** The collider pushes cloth *particles* out of the body. A finger narrower than the spacing of the skirt's particles can pass between them without any particle being inside it, as the unit test shows. This is a limit of particle-against-body collision. It is not specific to this garment, but the gathered skirt hangs where the hands rest. No fix was attempted. It would need contact between body triangles and cloth triangles or edges, which is a new collision path and outside this task.

**Arms.** In Spin and Dance mandiya the forearm and upper arm also intersect the skirt. In Spin this goes with the bodice winding around the torso (`SCHOOL_UNIFORM_ROLLUP_ROOT_CAUSE.md`). In Dance mandiya it peaks at 1.60 s, with 451 pairs. These were not traced particle by particle.

## Limits

- No limit was set, so this does not fail any test. Choosing one needs a decision on what is acceptable for a hand resting on a skirt.
- Interactive is also reported: Spin reaches 600 pairs and Dance mandiya 543.
- The bodice is measured too (`bodice_pairs`, 75-230 at the worst frame). Most of it is the sunk upper arm at the side, which is the same depth the roll-up fix leaves behind. It is reported and not analysed here.
- Only the SMPL neutral body was used.
