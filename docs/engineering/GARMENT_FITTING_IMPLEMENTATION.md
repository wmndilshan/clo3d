# Garment Fitting Implementation

## Before
The desktop garment was `DefaultTShirtMesh`: a pre-sewn box shell about 2.5x wider than the torso, held by particles
above y = 1.60 m that followed the old skinning. `GarmentMeshBuilder` ear-clips panel *outlines only* (sliver
triangles that cannot drape) and places panels by rigid offsets; `BasicTShirtPatternGenerator` has disconnected
two-edge sleeves and no armhole seams.

## Pipeline (now)
1. **Pattern**: `FittedTeePatternGenerator` (front/back panels with grown-on sleeves, 12 semantic edges each,
   8 seams: side, underarm, sleeve top, shoulder x2) sized from `BodyLandmarks` with ease (chest +11 cm per half
   panel, hip +9 cm, armpit 16 cm below the shoulder joint). The existing `BasicSkirtPatternGenerator` provides the
   skirt (2 panels, 2 side seams) with waist/hem widths from the hip measurement.
2. **Panel meshing** (`SewnGarmentBuilder.h`): edges resampled by arc length (~2.5 cm), seam partners forced to equal
   sample counts, interior triangular lattice, Bowyer-Watson Delaunay, outside triangles removed. Boundary
   conformity is checked (`missingBoundarySegments`, 0 for both garments).
3. **Arrangement**: flat panels curved around the body in front/behind it (`PanelArrangement`), keeping pattern
   x/y. Rest lengths and flat bending angles come from the 2D pattern (`flatMesh`), positions from the arrangement.
4. **Initial penetration**: arranged vertices closer than 2x thickness are marched along the garment's own outward
   normal until clear (projecting to the nearest body surface pushed skirt vertices between the thighs).
5. **Sewing**: one zero-rest-length XPBD sewing constraint per seam vertex pair; pairing direction chosen by 3D
   distance.
6. **Fitting simulation** (`GarmentSimulation::beginFit/advanceFit/finishFit`): seams close over 120 steps with
   gravity off, gravity ramps in over 60 steps, fitting damping 15%/step, up to 420 steps; per-substep body
   collision with friction. Band edges (skirt "Waist") are drawn onto the body during sewing and bound to the
   surface when the seams close.
7. **Simulation**: animated body drives the cloth through collision/friction; only band attachments are bound.

Material: `initFromPhysicalProperties(density 0.16 kg/m^2, stretch 1500 N/m, bending 4e-6 N m)`, 4 substeps x 6
iterations, self-collision radius 6 mm, collision thickness 8 mm, friction 0.3, air damping 1%/frame. The solver's
finite-difference bending gradient cost 238 of 240 ms per frame for this mesh; an opt-in closed-form gradient of the
same constraint (`analyticBendingGradient`, validated against a double-precision reference to 3.7e-7) is used for
these garments. The solver default is unchanged.

## Measured fit results (SMPL, `test_garment_fitting`)
| Garment | Particles | Steps | Inside body | Seam gap max | Stretch p95 / max | Fit time |
|---|---|---|---|---|---|---|
| Sewn tee | 1782 | 420 (step limit) | 0 | 0.44 mm | 4.9% / 56% | 17.1 s |
| Sewn skirt | 1170 (+46 bound) | 180 (converged) | 0 | 0.006 mm | 8.3% / 30% | 5.0 s |

"Inside body" uses the exact closest-point signed distance on the closed SMPL surface. The tee does not meet the
speed convergence criterion; it stops at the step limit with seams closed.

## Not supported
Trousers (no trouser pattern exists in the repository), set-in sleeves (armhole/sleeve-cap sewing), darts, GPU
simulation of sewn garments (the GPU solver path is limited to the legacy shell), fitting in non-bind poses,
user-editable pattern-to-simulation round trip (the 2D pattern editor still shows `appState.activeGarment`, not the
fitted garment).
