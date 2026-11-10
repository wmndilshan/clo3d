# School Uniform: Tie and Head Collision

> **Update 2026-11-09.** The knot × neck intersections below are fixed. The kinematic knot now takes part in body contact (`ClothSimSettings::kinematicFollowersInContacts`): 0 pairs in all 11 clips, knot drift at most 9 mm. Knot × neck and blade × face are now gated in `test_school_uniform_motion_cloth`. Details: `SCHOOL_UNIFORM_TIE_REMAINING_FAILURES.md`. The text below is the earlier record.

Status on 2026-11-08. In Accurate Jump the tie flies up in front of the face (swing about 140°). The question was whether it goes *through* the face or only in front of it, and how often the tie meets the head in other clips.

## Measure

`TieMonitor::setHead` (`SchoolUniformHarness.h`), printed as `METRIC tie_head` by `test_school_uniform_motion_cloth` and the diagnostic. Reported, not gated:

- **Pairs:** tie triangles against head (`kHead`) and neck (`kNeck`) triangles of the collision proxy, by exact triangle-triangle intersection. Split into blade × face, blade × neck, knot × face and knot × neck. The knot is the kinematic part of the tie that follows the frock.
- **Inside head:** tie particles inside the body whose nearest surface is the head or neck, and their depth.
- **Clearance:** the blade's closest approach to the head/neck surface.
- **Frames above the neck:** frames in which a blade particle is above the neck joint along the torso axis.

The head is part of the collision proxy (the whole SMPL mesh), so tie particles were always projected out of it. Only triangle crossings between particles were unhandled.

## Findings

Accurate, worst frame per clip:

| Jump | Blade × face | Knot × neck | Tie particles inside the head | Frames above the neck |
|---|---|---|---|---|
| Legacy collision | 0 | 23 | 1 (2.9 mm) | 12/231 |
| Arm-side rule | 0 | 24 | 1 (2.1 mm) | 25/231 |
| Exterior, no head contacts | **4** | 18 | 1 (0.6 mm) | 25/231 |
| **Exterior + head contacts (final)** | **0** | 24 | 1 (0.5 mm) | 32/231 |

- **The blade cuts the face in Jump only with the new collision and without head contacts.** With them it does not. The tie still swings in front of the face: that is free-blade motion and is not prevented.
- **Almost all tie-head intersections are knot × neck**, in every clip and every collision mode: Walk 11, Toe stand 8, Spin 24, Jump 18-24. The knot is kinematic: it follows the frock with its exact offset, 2 cm under the fitted neck. No contact can move it, and where the neck surface swells in motion the knot's flat section crosses it by up to about 3 mm. Fixing it means changing the knot (its attachment offset or a real knot), which the brief excludes. **It is reported as a remaining defect.**

## Response

The triangle-level contact pass (`SCHOOL_UNIFORM_TRIANGLE_CONTACT_IMPLEMENTATION.md`) with the head and neck segments against the tie's triangles: `SchoolUniformConfig::tieHeadContacts = true`, contact group 1. The tie keeps its 32 cm length, knot, free blade, material and the closed placket, and nothing is pinned. Cost: Jump 576 → 602 ms per frame (about 4%). Worst seam gap 1.63 → 1.67 mm.

## Unchanged

Crossing, Opening and knot drift keep their definitions and limits. Jump's Opening is still the collar edge while the blade flies up. Final values for all 11 clips, Accurate and Interactive, are in `SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md`.
