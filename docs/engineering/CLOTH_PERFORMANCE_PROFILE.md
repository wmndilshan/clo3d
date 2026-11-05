# Cloth Performance Profile

## Method
Probe `profile.cpp` (session scratchpad) reproduces the desktop per-frame pipeline with each stage timed; solver
phases use the new opt-in `XPBDClothSolver::profileEnabled` / `GarmentSimulation::setProfiling` instrumentation
(timing only; when off it costs one branch per phase). Scenario: garment fitted, then ZD-ECN Dance Mandiya for 120
frames at 60 Hz, production configuration (pose correctives, overlap-aware collider, garment settings). Same machine,
no other load, same compiler flags (-O2), "before" and "after" binaries built from the code before and after the
optimisations. Desktop rendering cost is not included (GPU-side; CPU render sync 0.04 ms is).

## Breakdown (ms per frame, set-in tee, Interactive = 4 substeps)
| Stage | Before | After |
|---|---|---|
| Animation pose evaluation | 0.014 | 0.014 |
| SMPL pose correctives | 1.40 | 1.37 |
| Skinning | 0.15 | 0.14 |
| Body normals | 0.12 | 0.12 |
| Collider update + BVH refit | 0.59 | 0.54 |
| Overlap mask (outer hull) | 6.08 | 5.41 |
| Cloth: predict (+ adjacency hash rebuild after) | 0.10 | 0.73 |
| Cloth: stretch constraints | 2.12 | 2.04 |
| Cloth: bending constraints | 19.22 | 15.66 |
| Cloth: seam constraints | 0.05 | 0.05 |
| Cloth: self-collision | 8.65 | 8.19 |
| Cloth: body interpolation (per substep) | 2.30 | 2.19 |
| Cloth: body projection | 25.46 | 16.45 |
| Cloth: post-collision seam pass | 25.53 | 5.46 |
| Render mesh sync | 0.04 | 0.04 |
| **Frame total** | **91.9** | **58.5** |

Frame totals, all configurations:

| Configuration | Before | After | Change |
|---|---|---|---|
| Set-in tee, Interactive | 91.9 ms | 58.5 ms | -36% |
| Set-in tee, Accurate | 170.2 ms | 107.9 ms | -37% |
| Half-circle skirt, Interactive | 68.9 ms | 59.2 ms | -14% |
| Half-circle skirt, Accurate | 128.8 ms | 112.1 ms | -13% |

The skirt has no post-collision seam pass, so it does not benefit from the largest saving.

## Optimisations (all results-preserving)
| Change | File | Verification |
|---|---|---|
| Warm-started nearest-triangle query: each particle's previous nearest triangle seeds the BVH bound | `DeformableBodyCollider::closestFiltered`, `ProjectionCache` | 0 / 8000 projections differ bitwise from cold queries; returned distance equals the brute-force minimum in 4000 / 4000 queries |
| Per-triangle box test in BVH leaves (same float rule as the existing node pruning) | same | same brute-force check |
| Seam-pass re-projection restricted to particles the previous projection moved or the sewing solve can move | `GarmentSimulation` hook | every skipped particle is unchanged and already >= thickness outside the same surface; 0 positions differ vs full re-projection |
| Fused analytic bending solve (shared vectors computed once, same expressions and order) | `XPBDConstraints::solveBendingAnalytic` | 0 / 15498 positions differ vs the previous code |
| Hash-set mirror of `structurallyAdjacent` for self-collision lookups | `XPBDClothSolver` | 0 positions differ vs a verbatim copy of the old routine |

Tried and reverted: a sorted, allocation-free cell list for self-collision (8.9 ms vs 8.0 ms: cells hold about one
particle, so 27 binary searches per particle cost more than hash lookups).

No XPBD equation, substep count, iteration count, collision setting or default was changed; Interactive is still 4
substeps and Accurate 8. Nothing was parallelised (Gauss-Seidel order dependence; determinism is gated in tests).

## Remaining cost
After optimisation, bending (27%), projection (28%) and self-collision (14%) dominate. Further gains would need a
different solver organisation (graph-coloured or Jacobi constraint passes, SIMD, threads), which changes results and
was out of scope for a correctness-preserving pass.

## Desktop
Set-in tee, Interactive, previous milestone: 72.8 ms cloth step, 12.3 FPS (desktop, measured then). Revised skirt,
Accurate, Mandiya, current build: 106.8 ms step, 8.1 FPS (status bar in the screenshot); different garments, so not a
before/after pair.
