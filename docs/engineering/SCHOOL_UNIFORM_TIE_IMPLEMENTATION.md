# School Uniform Tie

Code: `cpp/pattern/SchoolUniformPatternGenerator.h` (panel), `cpp/fitting/SchoolUniformGarments.h` (placement, attachment, material). Test: `test_school_uniform_tie`. Motion results: `SCHOOL_UNIFORM_MOTION_VALIDATION.md`.

The tie is simulated cloth, sewn to nothing, with only its knot held. Its colour, pattern and size are configuration. No colour is claimed to be standard: schools differ.

## Shape

One panel with a closed outline: knot (3.8 cm wide, 4.5 cm long), a flare to the blade width over min(12 cm, 0.35 × length), a straight blade (7.5 cm wide) and a pointed tip. Total length 32 cm by default. The test confirms two configurations within 1 mm sampling tolerance: 42.0 / 7.5 / 3.8 cm and 36.0 / 9.0 / 4.4 cm.

Mesh: 49 vertices, of which 7 are in the knot and 42 are free blade particles.

## Attachment

Only the 7 knot vertices are attached (`SewnGarment::ClothPointAttachment`), each to the frock triangle nearest to it at setup. Each follows that triangle with a fixed local offset and has inverse mass 0. The attachment applies no reaction force to the frock. The blade is free cloth.

The test checks that:

- the attached count equals the knot vertex count, and every attachment target is near the centre front;
- the blade particles have non-zero inverse mass;
- a lateral velocity on the blade moves it (90.7 mm at most), while the knot drifts 0.02 mm;
- the blade returns: swing angle at rest 18.7°, after 2.5 s 18.7° (test: within 5° of rest).

## Placed angle

`tieAngleDeg` (default 0) places the blade at an angle from vertical about the knot base. The knot does not move (0.0000 mm). At 15° the placed tip moves 70.7 mm sideways.

**It sets the placement only.** After the fit, gravity brings the tip back to -2.2 mm from centre, so the fit does not hold an angled tie. Holding one would need something fastening the blade, such as a tie pin, which does not exist here. At the default of 0 the code path is skipped, and a rerun of a motion clip gave identical numbers.

## Layer and collision

The tie is layer 1 and the frock layer 0, using the existing layer collision (`ClothTriangleCollision` layer pair) with a query radius of 12 mm. The tie is also inside every general metric: penetration, gaps and stretch.

At placement, the blade is 1.2 cm in front of the bodice surface. Below the waist seam it is pushed to 1.2 cm in front of the skirt folds, sampled over the blade width. Without this, the tie started behind a fold: 1 crossing at rest, 9.4 mm deep. Now there are 0 crossings at rest.

## Material

Simulation (`TieWoven` preset, estimated, not calibrated): density 0.20 kg/m², stretch 6000 N/m, bending 4e-5 N·m, friction 0.3. The stiffness stands in for a tie's interlining.

Render (`SchoolUniformRenderStyle`): navy (0.04, 0.07, 0.22) with a gold diagonal stripe (0.55, 0.42, 0.10), 8 mm stripe on a 32 mm period, roughness 0.55. Patterns are plain, stripe and check. Measured in `test_school_uniform_rendering`, as fractions of pixels:

| Pattern | Navy | Gold |
|---|---|---|
| Stripe (default) | 63.8% | 29.7% |
| Plain | 100.0% | 0.0% |
| Check | 41.6% | 51.0% |

## Desktop

Garment tab: on/off, length, width, knot width, knot length, placed angle and fabric (applied with "Re-build uniform", which re-fits the garment), plus colours, pattern, stripe size and roughness (live, render only).

## Limitations

- **Crossings in motion (exterior collision, current default).** No Accurate clip exceeds the 10% ceiling. The worst is 4 of 42 (9.5%), in Squat, Spin and Dance mandiya. But **no clip meets the 2% limit**, and frames with a crossing rose in most clips against the earlier configuration (Walk 2 → 37 of 292). Toe stand, which is not waived, now has 1 crossing particle (2.4%) and fails. Controlled runs (no head contacts, legacy friction reference, one seam pass) did not remove it, and the cause is not established (`SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md`).
- **Head and face.** Since the second 2026-11-08 phase, the tie's triangles are kept out of the head and neck by triangle-level contacts (`SCHOOL_UNIFORM_TIE_HEAD_COLLISION.md`): no blade-through-face intersection in any clip. The kinematic knot still intersects the neck surface in every clip (8-26 triangle pairs at the worst frame), and that is not fixed.
- **The knot is not a knot.** It is a flat, narrow attached section, one layer thick. There is no wrapped or folded cloth, and no volume.
- **The knot position.** The knot sits on the bodice front below the collar's open V, 2 cm under the fitted centre-front neck (1.4287 m against 1.4495 m), and skin is visible above it.
- **Knot stretch.** Knot vertices are attached to different frock triangles. When those triangles move apart, the knot's edges stretch with no resistance. This contributes to the reported max stretch, and the size of that contribution was not separated out.
- **Length.** The 32 cm default was chosen because of crossings, and it is shorter than a conventional tie.
- **Knot drift measure.** It is distance-based, so it cannot see a slide around the anchor. It is measured against the nearest frock particle.
- **Swing.** The blade reaches 144° from the torso axis in Accurate Jump and flies up in front of the face. It does not pass through the face (above). Not gated.
