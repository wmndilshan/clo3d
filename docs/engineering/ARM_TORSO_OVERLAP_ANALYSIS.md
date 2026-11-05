# Arm-Torso Overlap Analysis

## Is it an implementation defect?
No. Checked in order:
- **Conventions and transforms.** The engine's posed SMPL vertices match an independent numpy implementation of the
  SMPL equations (Rodrigues, (R - I) pose features, posedirs, rigid joint transforms, LBS) to <= 5.4e-6 m on real
  ZD_ECN poses (`test_character_rig`, SMPL_POSE_CORRECTIVE_IMPLEMENTATION.md). Any correct SMPL evaluation of these
  poses produces the same geometry, intersection included.
- **Joints / hierarchy / weights.** Joints from the SMPL regressor, parents checked against `parents_i32.bin`, the
  authored LBS weights (top 4 of 24, renormalised; max weight dropped is reported by the rig tests).
- **Mesh.** Closed, edge-manifold, consistently oriented, single component, outward winding.
- **Correctives.** Applied (real SMPL posedirs); they change the piercing-edge count by < 10%.
Conclusion: the overlap is a limitation of the SMPL body model (linear blend skinning plus pose blend shapes) under
strong shoulder adduction, not of this implementation.

## Measurements (probe armdepth.cpp)
Depth = how far upper-arm/forearm vertices lie inside the torso surface, using only interior torso triangles
(closest points on the torso's open rim, where the arm attaches, have no meaningful sign and are excluded; an earlier
version of this metric without that exclusion reported a spurious 193 mm in the T-pose). Piercing edges from
`BodySelfIntersection`.

| shoulder adduction | correctives | arm vertices inside torso | max depth | piercing edges |
|---|---|---|---|---|
| 0-55 deg | on | 0 | 0 | 0 |
| 60 deg | off / on | 0 / 0 | 0 / 0 | 24 / 0 |
| 66 deg | on | 0 | 0 | 176 |
| 75 deg | off / on | 1 / 1 | 1.4 / 10.9 mm | 302 / 294 |
| 80 deg | off / on | 9 / 14 | 14.9 / 23.6 mm | 364 / 374 |
| 88 deg | off / on | 140 / 150 | 36.0 / 36.8 mm | 906 / 900 |

At 60-66 deg the crossing lies in the arm/torso junction band (vertices weighted to both parts), where depth is not
defined. Location: 15-16 cm below the shoulder joint, at the arm's inner side (axilla).

Per ZD_ECN clip (correctives on, 10 Hz): max depth 10.9 mm (Dance turn) to 51.6 mm (Spin); Mandiya 45.2 mm, Walk
30.8 mm.

## Solutions evaluated
- *Change transforms/weights*: rejected, they are verified correct.
- *Edit the render mesh*: rejected (task constraint; it would also make the visible body disagree with SMPL).
- *Collision-only geometry*: the overlap-aware outer hull (previous milestone) is the collision-only answer: torso or
  arm surface buried in the other part is culled per frame, so cloth is projected to the outer boundary. It is kept
  unchanged as the regression reference; this milestone made its queries cheaper (CLOTH_PERFORMANCE_PROFILE.md) with
  bitwise-identical results.
- *Pose-dependent anatomical correction* (e.g. learned or authored corrective shapes for adduction) would need
  data that is not available here; not attempted.

## Cloth at the axilla
Production configuration (correctives on, outer hull), from the motion tests: shoulder/armpit particles inside the
body <= 15, depth <= 8 mm in every clip, bounded by the 8 mm collision thickness in narrow creases (see
SHOULDER_ARMPIT_DEFORMATION_ANALYSIS.md). No previously passing scenario regressed (FULL_REGRESSION_STATUS.md).
