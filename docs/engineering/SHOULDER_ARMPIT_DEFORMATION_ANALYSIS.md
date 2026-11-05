# Shoulder and Armpit Deformation Analysis

## Question
Every tee motion left ~12-16 cloth particles ~7.5 mm inside the body near the shoulders/armpits. Candidate causes:
missing pose correctives, skin weights, resolution, rest pose, joint placement, transform composition, collision
representation.

## 1. The body itself self-intersects (measured, `cpp/scene/BodySelfIntersection.h`)
Count of mesh edges of upper-arm triangles piercing torso triangles and vice versa (adjacent triangles excluded):

| Pose | Plain LBS | LBS + SMPL pose correctives |
|---|---|---|
| T-pose (bind) | 0 | 0 |
| A-pose, arms 45 deg down | 0 | 0 |
| arms 66 deg down | 184 | 170 |
| arms 80 deg down | 362 | 378 |
| ZD-ECN walk (mean / worst over clip) | 371 / 396 | 363 / 398 |
| ZD-ECN squat | 391 / 444 | 384 / 442 |
| ZD-ECN jump | 357 / 374 | 352 / 374 |
| ZD-ECN Mandiya | 352 / 894 | 356 / 932 |
| ZD-ECN pop hits | 325 / 404 | 301 / 396 |
| ZD-ECN pose point | 296 / 374 | 298 / 366 |

Conclusions: below ~45 deg of shoulder abduction the SMPL arm sinks into the torso; real SMPL pose correctives (now
implemented, numerically verified) change this by less than 10%. Joint placement (SMPL regressor), weights
(authored) and transform composition (verified to 5e-6 m against a numpy SMPL reference) are not the cause; this
is a known property of the SMPL body model under strong adduction.

## 2. The old metric understated the cloth problem
With a self-intersecting body, "outside the nearest surface" is ill-defined: a point outside the torso surface can
be inside the arm. Measuring cloth against the outer hull (union of parts) instead:

| Grown-on tee, Accurate | full-mesh metric (old) | outer-hull metric |
|---|---|---|
| Walk | 9 particles, 7.9 mm | 11 particles, **23.5 mm** |
| Mandiya | 13 particles, 7.9 mm | 27 particles, **30.6 mm** |

## 3. Collision representation: overlap-aware outer hull (implemented)
`DeformableBodyCollider::configureOverlapParts / updateOverlapMask` (setup: `cpp/fitting/BodyColliderSetup.h`):
proxy vertices are labelled torso (pelvis, spine, collars) / left arm / right arm; vertices with > 2% skin weight
from the other part form a protected junction band; each frame, a torso (arm) triangle whose centroid is > 1 mm
inside an arm (the torso) is culled from collision. Rim triangles of a part (open boundary) are never used to decide
inside/outside. Each part has its own BVH, refit per frame.

| Grown-on tee, Accurate | outer-hull penetration without culling | with culling |
|---|---|---|
| Walk | 23.5 mm | 7.9 mm |
| Mandiya | 30.6 mm | 8.0 mm |

Cost: the first version (part filter on the whole-body BVH) took 200 ms/frame; with per-part BVHs 4-5 ms/frame.
Coverage is deliberately conservative: at arms 80 deg, 18 of 13776 triangles are culled while 378 edges pierce;
most intersecting surface lies in the protected junction band. Narrowing the band (15% / 35%) culled up to 313
triangles but made the set-in tee's Moonwalk seam opening worse (41 -> 55 mm), so 2% was kept.

## 4. The residual ~8 mm equals the collision thickness
With culling, the worst depth stays at 7.9-8.0 mm. Halving the thickness to 4 mm halves it to 3.9-4.0 mm (walk,
Mandiya). The residual is cloth offset `thickness` from one surface of a crease narrower than 2 x thickness, landing
inside the facing surface (armpit/side creases); the 8 mm thickness was kept for comparability.

## Remaining blockers
Removing the overlap itself needs a body model change (e.g. collision-aware pose correction or a different body
model for strong adduction); not attempted. Body self-collision handling is not implemented.
