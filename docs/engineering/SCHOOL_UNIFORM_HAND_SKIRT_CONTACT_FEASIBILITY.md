# School Uniform: Hand–Skirt Contact Feasibility

Status on 2026-11-09. Hands and fingers still pass into the skirt between particles. The triangle-level contact response exists (`SCHOOL_UNIFORM_TRIANGLE_CONTACT_IMPLEMENTATION.md`) but is **off**. This document asks where a valid position for the skirt exists at all, tests the response only there, and records the decision.

## Measure

`diagnostic_school_uniform_motion` (the `HANDCLEAR` lines) records, per frame, the hands' clearance to the rest of the body: the signed distance of the nearest wrist/hand vertex to the body without the arms (torso, legs, head). Negative means the hand is inside the body. That is joined with the frames that have any arm-skirt triangle intersection (`ArmClothIntersector`, exact). Frames are classed as:

- **inside**: the hand is in the thigh or the hip. No position for the skirt is outside both the hand and the thigh.
- **pinch**: clearance below 6 mm, two collision clearances of 3 mm: there is not enough room for the cloth.
- **feasible**: clearance of at least 6 mm.

Accurate, final configuration (exterior collision, hand contacts off):

| Clip | Frames with a hand-skirt intersection | Inside | Pinch | Feasible | Smallest clearance |
|---|---|---|---|---|---|
| Walk | 69 / 292 | 0 | 0 | 69 | 10.1 mm |
| Jump | 1 / 231 | 0 | 0 | 1 | 17.8 mm |
| Squat | 55 / 255 | 0 | 32 | 23 | 1.5 mm |
| Spin | 75 / 231 | 0 | 10 | 65 | 1.4 mm |
| Dance step | 51 / 292 | 0 | 1 | 50 | 1.7 mm |
| Dance mandiya | 134 / 292 | **61** | 0 | 73 | **-85.7 mm** |
| Dance turn | 52 / 262 | 0 | 0 | 52 | 5.4 mm |
| Moonwalk | 177 / 292 | 15 | **133** | 29 | -2.6 mm |
| Pop hits | 55 / 292 | 0 | 0 | 55 | 16.8 mm |
| Pose point | 15 / 231 | 0 | 0 | 15 | 18.9 mm |
| Toe stand | 28 / 231 | 0 | 0 | 28 | 6.5 mm |
| **All** | **712** | **76** | **176** | **460 (65%)** | |

- In Dance mandiya the hand sinks up to 86 mm into the thigh. This is the body (the SMPL pose from the generated clip), not the cloth: no skirt position satisfies both surfaces. It is documented as an infeasible avatar configuration and is not forced.
- In Moonwalk and Squat the hand is mostly pressed against the thigh, with less than 6 mm to spare.
- In the other seven clips almost every intersection frame has room for the cloth: these are discrete-collision misses, where the hand passes between particles.

## Selective response

The triangle contact pass got a feasibility filter: `BodyClothTriangleContact::minBodyClearance`, which uses only body vertices with that clearance to the rest of the body, measured against a BVH of the non-arm triangles (`DeformableBodyCollider::clearanceToNonArm`). It also got a configurable number of full-solve passes. Tested with 6 mm and one pass:

| Clip | Arm-skirt frames, off → selective | Worst seam gap | Other | Step time |
|---|---|---|---|---|
| Walk | 69 → **1** | 1.70 → 4.86 mm | | 587 → 1,747 ms |
| Pop hits | 55 → **0** | 1.92 → 1.85 mm | | 479 → 1,658 ms |
| Squat | 55 → **7** | 1.72 → 5.07 mm | | 598 → 1,769 ms |
| Spin | 75 → 50 | 1.93 → **15.69 mm** | tie crossing 3 → **5 (11.9%)** | 571 → 1,809 ms |
| Moonwalk | 177 → 92 | 9.51 → **15.85 mm** | depth 6.0 → 13.0 mm | 542 → 1,831 ms |
| Dance mandiya | 134 → **189** | 1.87 → **15.72 mm** | depth 3.2 → 14.4 mm | 503 → 1,773 ms |

Where contact is feasible, the response works: Walk, Pop hits and Squat are cleared within every limit. But with it on as a garment setting, three clips go over the 15 mm seam-gap limit and Spin goes over the 10% tie crossing ceiling, at **about 3×** the step time.

Earlier variants, from the second 2026-11-08 phase, for comparison:

- whole arm against all cloth: seams up to 77.6 mm, 5× step time;
- forearm and hand against trunk cloth: up to 52.2 mm, 2.6×;
- the same with a 2 mm correction cap: up to 38.4 mm, with Mandiya worse.

## Performance

The cost is not in the final passes: one pass instead of four left the step time almost unchanged (1.39-1.64 s, then 1.66-1.83 s with the filter's clearance queries). The candidate search uses a cloth-triangle hash, rebuilt for every detection and every full pass, plus a per-iteration re-solve over all predicted pairs. These are the next places to look: reuse one hash per substep, keep contacts across substeps, and restrict candidates to hand vertices near the skirt's bounding box. None of them is implemented. No all-pairs loop is used.

## Decision

**Hand contacts stay off** (`SchoolUniformConfig::handContacts = false`). Measured: 65% of the intersection frames are geometrically feasible, and the response resolves those in calm clips. But it cannot be enabled per clip, and as a garment setting it breaks seam and tie limits in three clips at 3× the cost. True hand-skirt intersections remain: 1-177 frames per clip in Accurate (`SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md`). They are reported and not hidden. The 76 frames with the hand inside the thigh are an avatar/motion-data problem.
