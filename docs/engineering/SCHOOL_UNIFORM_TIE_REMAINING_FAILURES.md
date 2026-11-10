# School Uniform: Remaining Tie Failures (Toe Stand Crossing, Knot × Neck)

Status on 2026-11-09. At the start of this phase two tie defects were open:

1. Accurate Toe stand failed the 2% crossing limit with 1 of 42 blade particles.
2. The kinematic knot intersected the neck surface in every clip (8-26 triangle pairs).

## 1. Toe stand crossing: a false positive of the classifier

**The event.** Accurate Toe stand, exterior collision, `diagnostic_school_uniform_motion --tie-trace`:

| | |
|---|---|
| Frame / clip time | frame 8, t = 0.133 s (during the crossfade from the fitting pose) |
| Particle | 3771 (tie blade) at (0.0343, 1.1795, 0.1887) m; previous frame (0.0280, 1.1835, 0.1903) |
| Closest frock point | (0.0438, 1.1609, 0.1824), triangle 2911 (skirt panel 5), **edge region** |
| Face normal used | (0.734, -0.014, 0.679), agreement with the body normal 0.76 |
| Signed distance | **-2.96 mm** ("behind": Crossing) at 21.9 mm from the frock |
| Body clearance | tie particle 51.2 mm outside the body; that frock point 41.1 mm |
| **Frock layers between the particle and the body** | **1: the particle is in front of the frock** |

The same particle and its neighbours were reported crossing 7 times in the clip, at t = 0.13, 0.33, 1.07, 1.13, 1.18, 1.35 and 2.60 s. **Every one had exactly one frock layer between the tie and the body**, and the closest point was always on a triangle edge, with the tie 12-39 mm from the frock.

**Cause.** `LayerPenetrationClassifier` takes the side from the normal of the one triangle its search found. At an edge closest point, beside the crest of a sharp gather fold whose two faces' normals are far apart, that face can put a particle that is in front of the cloth "behind" it. A controlled test reproduces it exactly (`test_layer_penetration_classifier`, "sharp fold crest"): -5.81 mm and Crossing, for a particle with the sheet between it and the body.

**Alternatives measured.** Across all 11 Accurate clips, every frame where either definition reported a crossing (968 events) was checked against the layer-parity test. A particle behind the frock has 0 (or an even number of) frock layers on the segment to its nearest body point; one in front has an odd number.

| Original (one face normal) | Pseudo-normal (sum of adjacent faces) | Layers 0 (real) | Odd (false) |
|---|---|---|---|
| crossing | outside | 6 | 232 |
| outside | crossing | 15 | 74 |
| ambiguous | crossing | 28 | 161 |
| crossing | crossing | 62 | 70 |

The pseudo-normal (`LayerPenetrationClassifier::pseudoNormals`, kept as an option, off) removes about 230 false crossings and adds about as many. Neither normal-based definition is reliable at these folds. **In Toe stand no event, by either definition, had 0 layers**: there was no real crossing.

**Fix (measurement): crossings are confirmed by layer parity** (`TieMonitor::confirmByLayers`, on; `LayerPenetrationClassifier::layersBetween`). A blade particle counts as crossing only if the classifier says so *and* the segment from it to its nearest body point crosses an even number of frock triangles. The classifier's own count is still printed (`crossing_unconfirmed=`). The definition change is tested: layer parity gives 1 beside the crest, 0 below the sheet, 0 inside the fold, and odd above the fold. Limits are unchanged: 2%, 10% ceiling, same known list, no waiver. The independent test can only remove a classifier crossing when a frock surface lies between the tie and the body. Where no frock lies between them (the collar's open V), it keeps the crossing.

**Real crossings** (layers 0) do exist. They are almost all in Spin (67 of 69 events), where the blade tip slips under the skirt at the waist, plus 2 in Jump. A response change reduced them: tie/frock layer contacts solved inside the constraint iterations (`ClothCollisionConfig::layerInIterations`, an existing option, now on for the uniform). Spin went from 4 to 2 particles without the knot change below, and from 5 to 3 with it. Final: **Spin 3 of 42 (7.1%)** and Jump 1, both waived under the unchanged 10% ceiling, and **0 in every other clip, Toe stand included**.

## 2. Knot × neck: the kinematic knot did not respond to the body

**Geometry.** The knot is the top 4.5 cm of the tie: 7 particles, about 3.8 × 4.5 cm. Each particle follows a frock triangle at centre front with its exact fitted offset (`SewnGarment::clothAttachments`), with inverse mass 0. Particle projection and triangle contacts skip zero-mass particles, so nothing kept the knot off the body.

Measured per frame (`--tie-trace`, TIEHEAD):

| | At rest (frame 1) | In motion, worst |
|---|---|---|
| Knot × neck triangle pairs | **0** in every clip | 8-26 |
| Knot particles, clearance to the body | 14.8 mm | -2.7 to +2.4 mm |
| Neck vertices through a knot triangle | 0 | 6.6-13.2 mm (Squat) |

The intersection develops in motion. Where the throat and chin move forward, the frock under the knot is held 8 mm off the body by collision. But the coarse, flat knot patch sags into the curved neck between its particles, and the neck surface passes through its triangles.

**Fix (construction-level collision response): `ClothSimSettings::kinematicFollowersInContacts`, on for the uniform.**

- Each substep, after a follower is placed from its frock frame, it is projected out of the body, and the head/neck triangle-contact group includes it with weight 1.
- It is re-placed from the frame every substep, so nothing accumulates. Nothing is pinned. The free blade, the 32 cm length, the attachment and the closed placket are unchanged.
- Off for every other garment.

| Accurate, 11 clips | Before | After |
|---|---|---|
| Knot × neck pairs | 8-26 | **0 in every clip** |
| Blade × face pairs | 0 | 0 |
| Knot drift (limit 15 mm) | 7.6-10.0 mm | 7.4-9.0 mm |
| Worst seam gap | at most 2.21 mm | at most 2.27 mm except Moonwalk 9.51 mm (was 1.57), within 15 mm |

What is not simulated: the knot is still a flat, single-layer attached section, not a folded or wrapped knot. The contact pushes it off the neck; it does not model the fabric of a real knot.

Both are now gated in `test_school_uniform_motion_cloth`: any knot × neck or blade × face pair in an Accurate clip is a failure, with no waiver.

## Jump

The blade still flies up in front of the face at about t = 1.0-1.2 s (swing up to 144°). There is no face or neck intersection. It is free-blade motion of a light tie in a jump, and it is reported, not prevented.
