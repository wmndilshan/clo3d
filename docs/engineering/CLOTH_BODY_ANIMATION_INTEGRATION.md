# Cloth/Body Animation Integration

## Current CPU sequence

The live CPU path is:

1. Advance deterministic avatar motion time.
2. Evaluate the joint pose and deform the avatar bind mesh.
3. Update the body mesh observed by `BodySurfaceQuery`.
4. Move pinned neckline/shoulder cloth particles to their retargeted positions.
5. Advance the existing CPU XPBD solver.
6. Project cloth outside the updated body surface.
7. Recompute/render the garment and avatar.

This provides a real integration seam, but it is not yet an independently validated animated-body collision benchmark.

## Explicit boundary

GPU mesh collision is NO-GO for this phase, consistent with the existing GPU reliability findings. GPU cloth may still render/simulate through its existing path, but animated deforming-body collision is not claimed there.

## Required validation before promotion

- fixed-pose body deformation reproducibility;
- no body penetration for a CPU cloth fixture across each clip;
- pinned-particle attachment error over time;
- collision-query rebuild cost and stability;
- same animation/cloth timestep protocol across CPU runs;
- visual comparison using a fixed camera and lighting setup.
