# School Uniform: Final Tie Reliability

Status on 2026-11-09. This document follows [SCHOOL_UNIFORM_TIE_REMAINING_FAILURES.md](SCHOOL_UNIFORM_TIE_REMAINING_FAILURES.md). At its end, the open tie defects were:

- Accurate Jump: 1 confirmed blade crossing (of 42 blade particles).
- Accurate Spin: 3 confirmed blade crossings.
- Interactive Spin: 5 crossings and 11 knot × neck triangle pairs.

The tie construction is unchanged: a free 32 cm blade, a kinematic knot, no pinning and no shortening. Global XPBD defaults, iterations and substeps are also unchanged.

## 1. The remaining crossings were mostly misclassified

**Trace.** `diagnostic_school_uniform_motion --tie-trace` prints a `TIECROSS` line for every particle the classifier reports, in every frame. Each line records:

- time, particle, position and previous position;
- the frock triangle, region, panel and oriented normal;
- signed distance to the frock and distance to the frock;
- the particle's and the frock point's clearance to the body;
- frock layers on the segment to the nearest body point (`layers_to_body`);
- since this phase, frock layers on the ray from the nearest body point through the particle and 0.5 m on (`layers_out`).

| Run (before this phase) | Events confirmed by inward parity | Of those, `layers_out` = 0 (no frock outside the particle) |
|---|---|---|
| Accurate Jump | 1 | 1 |
| Accurate Spin | 23 | 23 |
| Interactive Spin | 69 | 63 (the other 6 have an even count, 2 or 4) |

The Jump event was particle 3796 at t = 1.150 s, (−0.002, 1.548, 0.077) m. That is level with the base of the neck, 76.7 mm from the nearest frock point and 10.1 mm off the body. The blade had flown up in front of the collar.

The Spin events were the blade tip (particles 3767–3771) swinging out beside the waist. They were 17–67 mm from the nearest frock and 12–68 mm off the body.

**None of these particles was behind the frock.** Two things led the classifier to report them:

- the classifier takes its side from the nearest frock triangle's normal, which can be far away;
- layer parity toward the body only checks that no frock lies *between* the particle and the body. That holds just as well for a particle beside the garment as for one under it.

**Controlled test.** `test_layer_penetration_classifier`, case "covered vs beside", uses a sheet whose edge at x = 0.4 is sewn (interior). A particle 5 mm below the sheet's plane at x = 0.45, over body the sheet does not cover:

- the classifier says Crossing, at −5.00 mm;
- inward parity is 0, so the previous rule confirmed it;
- the outward ray crosses no cloth (0), so the particle is not behind the sheet.

A particle truly under the sheet gives inward 0 and outward 1.

**Definition change (measurement).** A classifier crossing now counts only if both hold:

1. an even number of frock layers lies toward the nearest body point (unchanged);
2. the frock covers the particle: an odd number of frock layers on the outward ray (`LayerPenetrationClassifier::layersAlongRay`, `TieMonitor::confirmCovered`, on).

Crossings rejected only by the second condition are printed as `crossing_uncovered=`. The classifier's own count is still printed as `crossing_unconfirmed=`.

Unchanged: the 2% limit, the 10% ceiling and the Toe stand rule. The waiver list was narrowed, not widened (section 4).

**Known limitation of the rule.** The frock is open at the hem. A ray can cross the flared skirt once and leave through the hem, so a particle above the skirt reads as covered. The one remaining Spin event is this case:

- particle 3771 at t = 1.950 s, 110 mm from the frock and 69 mm off the body;
- signed distance −96 mm against a skirt face whose normal points down.

It is still counted. No further heuristic was added to remove it.

## 2. Interactive Spin knot × neck: the follower contact was capped

The knot particles stay 7.9–8.0 mm off the body in every frame (particle projection works). In 18 frames between t = 1.08 and 2.18 s, the neck surface passed through knot *triangles*, by up to 9.42 mm (`TIEHEAD neck_vertex_through_knot_mm`).

The kinematic followers take part in the head/neck triangle contact once per substep (`kinematicFollowersInContacts`). That contact used the group's 2 mm per-application cap and 4 passes, so it could move a follower at most 8 mm per substep. The followers are placed again from their frock frame every substep, so the cap does not stabilise anything for them. It only limits how deep the knot may stay in the neck.

**Fix.** `ClothSimSettings::BodyTriangleContactGroup::followerMaxStep` sets the cap in the follower pass. Negative (the default) means the group's `maxStep`. For the uniform's head group it is 0 (uncapped). Free cloth keeps the 2 mm cap. Off for every other garment.

| | Before | After |
|---|---|---|
| Interactive Spin knot × neck pairs | 11 | **0** |
| Interactive Spin confirmed crossings | 5 (definition of section 1: 0) | 0 |
| Accurate knot × neck / blade × face, all 11 clips | 0 / 0 | 0 / 0 |

## 3. Jump: the blade swings up

The blade swings up to 164.6° from the torso's downward axis at t ≈ 1.0–1.2 s, in front of the chest and collar. In every frame there are 0 blade × face, 0 blade × neck, 0 knot × face and 0 knot × neck triangle intersections, and the head clearance is at least 7.7 mm.

It is a light free blade reacting to a jump's vertical acceleration. It is not an intersection, and it is reported as a visual limitation. The blade is not pinned, weighted or shortened. A sewn tie bar or a tie clip would be the physical remedy, and that is a garment design change.

One genuine crossing remains in Jump: particle 3783 at t = 1.000 s, 1.32 mm behind the bodice front, in one frame, 8 mm off the body, covered (outward 1).

## 4. Final results (Accurate, final configuration)

Confirmed blade crossings, worst frame, of 42 particles:

| Clip | Confirmed | Classifier (`crossing_unconfirmed`) | Uncovered | Knot drift | Swing | Knot × neck | Blade × face |
|---|---|---|---|---|---|---|---|
| Walk | 0 | 4 | 0 | 8.37 mm | 40.2° | 0 | 0 |
| Jump | **1 (2.4%)** | 4 | 0 | 8.64 mm | 164.6° | 0 | 0 |
| Squat | 0 | 4 | 0 | 8.25 mm | 72.8° | 0 | 0 |
| Spin | **1 (2.4%)** | 8 | 8 | 7.60 mm | 75.4° | 0 | 0 |
| Dance step | 0 | 1 | 0 | 7.80 mm | 46.7° | 0 | 0 |
| Dance mandiya | **2 (4.8%)** | 7 | 0 | 8.54 mm | 61.0° | 0 | 0 |
| Dance turn | 0 | 1 | 0 | 7.94 mm | 44.6° | 0 | 0 |
| Moonwalk | 0 | 1 | 0 | 8.66 mm | 27.7° | 0 | 0 |
| Pop hits | 0 | 3 | 0 | 7.47 mm | 40.6° | 0 | 0 |
| Pose point | 0 | 2 | 0 | 7.80 mm | 26.7° | 0 | 0 |
| Toe stand | 0 | 1 | 0 | 7.37 mm | 26.9° | 0 | 0 |

The three remaining confirmed crossings:

- **Jump:** particle 3783, see section 3; genuine, 1.3 mm deep, one frame.
- **Spin:** particle 3771 at the open hem, see section 1; a parity artifact, still counted.
- **Dance mandiya:** particles 3769 and 3770 at t = 4.083 s, 2.5 and 3.6 mm behind a bodice/skirt fold at the waist; genuine, one frame. They were moving 2–3 cm per frame, the frock is folded there (2 layers toward the body) and it covers them (outward 1).

**These three clips fail the 2% limit.** They are waived under the unchanged 10% ceiling and are not strict passes.

The waiver list in `test_school_uniform_motion_cloth` was narrowed from 10 clips to these 3. The other 8 clips, and Toe stand (never waived), are now gated at 2%.

General limits, the same run:

- seam gap at most 2.76 mm (Moonwalk; was 9.51 mm);
- reference depth at most 8.02 mm;
- stretch p95 at most 0.147.

Why Mandiya changed:

- the follower change alters the knot slightly, so the blade's trajectory differs. Mandiya went from 0 to 2 and Spin from 3 to 1.
- the motion is chaotic at this level: single-frame, few-millimetre crossings come and go with small changes upstream.

## Files

- `cpp/physics/LayerPenetrationClassifier.h`: `layersAlongRay`.
- `cpp/physics/tests/test_layer_penetration_classifier.cpp`: "covered vs beside".
- `cpp/fitting/tests/SchoolUniformHarness.h`: `confirmCovered`, `crossing_uncovered`, and `layers_out` in the trace.
- `cpp/fitting/GarmentSimulation.h`: `followerMaxStep`.
- `cpp/fitting/SchoolUniformGarments.h`: head group `followerMaxStep = 0`.
- `cpp/fitting/tests/test_school_uniform_motion_cloth.cpp`: waiver list narrowed.
