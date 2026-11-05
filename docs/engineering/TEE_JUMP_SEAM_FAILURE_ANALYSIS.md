# Tee x Jump Seam Failure Analysis

Previous report: grown-on tee x ZD-ECN Jump opened a seam ~20 mm "on landing" at 8 substeps (the only exception in
`test_zdecn_motion_cloth`).

## Instrumentation
Per frame (60 Hz, 8 substeps): worst seam and gap, seam location (pattern coordinates), pelvis height and vertical
velocity, max cloth speed, max collision correction, particles inside the body.

## Findings
- **Not the landing.** Worst gap 16.8 mm at t = 0.43 s (frame 25), during the 0.5 s crossfade from the T-pose fit pose
  into the clip's arms-down idle; pelvis vy -0.09 m/s. Seams: left/right side and underarm, at the armpit corner
  (pattern (+-0.317, 1.187) and (-0.364, 1.254)). Collision corrections 18-39 mm, cloth speed 7-15 m/s.
- Take-off, flight and landing (t = 1.3-2.0 s, pelvis vy down to -1.38 m/s): worst gap <= 2.6 mm.
- Slower transitions do not help: crossfade 1.0 s -> 21.7 mm, 1.5 s -> 17.9 mm (peak moves to the end of the
  fade). Speed of the pose change is not the cause; the arms-down end pose pinches the grown-on sleeve between arm and
  torso.
- The opening is intermittent: with the plain collider in one run 2.7 mm, in others 16-20 mm; with the
  overlap-aware collider 16.9 mm at t = 0.57 s.
- The 4-panel junction self-collision defect (below) does not apply to this 2-panel tee (its armpit corners are sewn
  pairs, not clusters): cluster exclusions = 0, gap unchanged (16.8 mm).

## Root mechanism
Inside each XPBD substep the order is: constraints (incl. sewing) -> self-collision -> body projection -> velocity.
Where the arm pinches cloth against the torso, the projection pushes the two particles of a sewn pair to different
surfaces and nothing re-closes the seam before the next substep.

## Fix (garment setting, opt-in; solver unchanged)
`ClothSimSettings::postCollisionSeamPasses`: after body projection, re-solve the sewing constraints once and project
again (the last operation is still a projection, so cloth is never left inside by it).

| Grown-on tee x Jump, 8 substeps | seam gap | inside (worst) | depth | stretch p95 | step |
|---|---|---|---|---|---|
| no seam pass, overlap-aware collider | 16.9 mm | 15 | 7.8 mm | 10.4% | 131 ms* |
| 1 seam pass, overlap-aware collider | 0.0 mm | 6 | 4.0 mm | 12.8% | 183 ms* |
| 1 seam pass, plain collider | 0.0 mm | 4 | 2.1 mm | 12.5% | 181 ms* |

(*three runs in parallel; relative cost about +40% at 8 substeps.) Substeps alone did not fix it (8 substeps was the
previous setting). The desktop enables one seam pass for both tees (`AvatarGarment::sim`). `test_zdecn_motion_cloth`
constructs `ClothSimSettings{}` (pass off) to remain the unchanged regression reference, so it keeps `tee/Jump` as a
documented known limitation of that configuration.

## Related defect found and fixed: self-collision at multi-panel seam junctions
At a junction where several panels meet (set-in tee armpit: front, back and two sleeve corners), only directly sewn
pairs were marked structurally adjacent, so self-collision kept the cycle's diagonals >= 2 x particleRadius = 12 mm
apart: the set-in tee's underarm junction stayed 16.4 mm open after fitting (all four vertices 25-34 mm outside the
body; collision not involved; unchanged at 4 mm collision thickness). `GarmentSimulation::
excludeSewnClustersFromSelfCollision` marks all pairs inside a sewn cluster adjacent: fit gap 16.4 -> 0.78 mm.
