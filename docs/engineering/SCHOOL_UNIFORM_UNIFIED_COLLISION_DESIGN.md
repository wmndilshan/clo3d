# School Uniform: Unified Body Collision Design

Status on 2026-11-08. This replaces the arm-side workaround (`ArmSideRule` mode 2) as the school uniform's default. The old rule is kept as `SchoolUniformConfig::Collision::ArmSideRule` for comparison, and the legacy hull as `Collision::Legacy`. Other garments are unchanged: everything below is opt-in through `ClothSimSettings`.

Code: `DeformableBodyCollider` (`cpp/scene/DeformableBodyCollider.h`): `setExteriorHull`, `insideBody`/`rayWinding`, `setVertexRegions`, `ArmSideRule` mode 4, `setSubstepFrictionReference`. Wiring: `ClothSimSettings::bodyExteriorHull`, `armSideMode`, `bodyFrictionSubstepReference` (`cpp/fitting/GarmentSimulation.h`), and the garment in `SchoolUniformGarments::build`. Diagnostics: `diagnostic_body_collision_geometry`, `diagnostic_school_uniform_motion`. Unit tests: `test_body_collision_contacts`.

## 1. The body mesh

Measured by `diagnostic_body_collision_geometry` on the SMPL neutral proxy (the whole render mesh):

| Property | Result |
|---|---|
| Vertices / triangles / edges | 6,890 / 13,776 / 20,664 |
| Boundary edges | 0: closed |
| Non-manifold edges | 0 |
| Inconsistently oriented edges | 0 |
| Connected components | 1 (Euler characteristic 2) |
| Signed volume | +74.8 l: outward normals |
| Mean edge | 16.2 mm (torso 22.2, arms 12.0-12.5, legs 26.1, head 10.2), longest 62 mm |

So the mesh is a valid closed surface, **but it intersects itself in every clip**:

| Clip | Arm vertices inside the torso, deepest | Torso vertices inside an arm | Hand inside a leg |
|---|---|---|---|
| Walk | 31.1 mm | 34.7 mm | 0 |
| Jump | 24.4 | 31.1 | 0 |
| Squat | 33.4 | 36.4 | 0 |
| Spin | 51.6 | 43.6 | 0 |
| Dance step | 18.0 | 28.9 | 0 |
| Dance mandiya | 51.0 | 42.1 | **80.0 at frame 44** |
| Dance turn | 18.2 | 28.3 | 0 |
| Moonwalk | 35.6 | 37.9 | 0.9 |
| Pop hits | 28.3 | 35.2 | 0 |
| Pose point | 31.9 | 35.6 | 0 |
| Toe stand | 24.9 | 37.1 | 0 |

Arm vertices with any torso skin weight (the blend zone at the shoulder) are excluded from the arm column. Points whose nearest surface point lies on a part's open boundary are skipped: the sign is not defined there.

Cloth cannot be "between" an arm and a torso that overlap by 3-5 cm. Any collision method must decide where such cloth goes.

## 2. What was wrong with the existing hull

The legacy "overlap-aware" hull (`configureOverlapParts` / `updateOverlapMask`) culls torso and arm triangles whose centroid is inside the other part, by that part's interpolated normals. Two measured defects:

**Buried surface stays exposed.** The junction band (vertices with more than 2% foreign skin weight) is never culled, and partly buried triangles are judged by their centroid. Torso/arm triangles that the hull keeps although their centroid is more than 2 mm inside the other part: 234-326 per clip, up to 52 mm deep.

**Signs are wrong inside the overlap.** Validated against a reference union boundary: dense samples of the torso and arm surfaces, kept where they are not inside the other part. Grid points within 20 mm of that boundary around the deepest arm-in-torso vertex:

| Clip, frame | Points inside the body | Called outside by the hull | Inside depth error p95 / max | Outside distance error max | Normal angle p95 |
|---|---|---|---|---|---|
| Dance mandiya, 46 | 1,975 | 562 (28%) | 28.3 / 39.5 mm | 0.67 mm | 27.6° |
| Spin, 72 | 1,116 | 260 (23%) | 31.2 / 41.7 mm | 2.97 mm | 51.7° |
| Walk, 199 | 2,522 | 992 (39%) | 30.7 / 39.0 mm | 0.43 mm | 26.4° |

Outside the body the hull is exact. Inside, a quarter to a third of the points are classified outside.

**The penetration metric uses this hull, so it under-reported.** A reference measure was added to the diagnostic, independent of the collider mode under test: inside if the winding number of the posed body is at least 1, depth = distance to the exterior hull (section 3). On the same runs:

| Accurate | Metric (legacy hull) | Reference |
|---|---|---|
| Dance mandiya, legacy collision | 7.51 mm, 14 particles | 45.97 mm, 73 particles |
| Dance mandiya, arm-side rule | 36.85 mm, 29 | 37.87 mm, 80 (first reference definition) |
| Walk, arm-side rule | 36.19 mm | 45.04 mm |
| Moonwalk, arm-side rule | 33.54 mm | 46.23 mm |
| Spin, arm-side rule | 35.14 mm | 46.33 mm |

The metric's definition in the tests was not changed (it measures against the collider the cloth uses). For the exterior hull that collider is the corrected surface, so the gated metric is more accurate there. Both numbers are reported (`SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md`).

## 3. The exterior hull

**Inside test: winding number.** The proxy is closed and consistently oriented, so the winding number is 0 outside and at least 1 inside, 2 where two parts overlap. It is computed exactly by the signed crossings of a ray (+1 leaving through a face, -1 entering), using the BVH with a slab test and Moller-Trumbore in double precision. One ray is exact unless it passes within 1e-6 (barycentric) of an edge; only then are three rays polled. Cost about 2.3 µs per point.

**Exterior surface.** Per frame, at the end-of-frame pose as before, a triangle is culled when the point 1 mm outside its centroid, or outside any of its corners along the vertex normal, is inside the body. This is a union boundary without part labels, and the junction band is no longer special.

- *Conservative:* a partly buried triangle is culled whole. Keeping it was measured to leave particles exactly one collision thickness (8.00 mm) inside the other part at creases. The cost is a gap of at most one triangle along each crease (arm edges about 12 mm, torso about 22 mm).
- *Prefilter:* `setVertexRegions` (the SMPL skinning segment per vertex). A vertex is tested only if it lies inside the bounding box of a region other than its own. This is exact for overlap between regions. Folds of skin within one segment are not culled; measured, these are 115 triangles at the toes and 12 at the head, none near the dress.

| Per-frame hull update | Time | Culled triangles (Walk, frame 60) |
|---|---|---|
| Legacy overlap mask | 4.0-4.4 ms | 25 |
| Exterior, all vertices tested | 37-41 ms | 741 |
| Exterior, region prefilter (production) | 12-14 ms | 614 |

**Signs near overlap.** Exterior triangles within 4 vertex rings of a culled one form the overlap neighbourhood. There a point can be inside a part whose own surface nearby is culled: an arm closer than a collision thickness to the torso, or a hand sunk in the thigh. For contacts on those triangles, `closest()` takes the sign from the winding number. A point inside the body that is in front of its nearest exterior face is retargeted to the nearest exterior face it is behind. For a point inside the union, the true nearest boundary point always has the point on its inner side.

| Mandiya, exterior hull + mode 4 | Reference depth | Worst seam gap |
|---|---|---|
| Normal signs only, centroid culling | 8.00 mm (exactly the thickness) | 1.6 mm |
| + conservative culling | 8.00 mm | 3.0 mm |
| + winding signs over 4 rings + behind-face target | 3.73 mm | 6.9 mm |
| same, Walk / Moonwalk, without the behind-face target | 19.0 / 20.9 mm | 20.5 / 8.7 mm |

**Crease projection.** At a concave crease the free space outside the body is locally the intersection of two half-spaces, which is convex. After the first push, up to 4 alternating projections place the particle `thickness` from the then-nearest exterior point, along the closest-point direction.

`test_body_collision_contacts` checks the inside test (winding 2 in the overlap), that no exposed triangle is inside the other body (analytic ellipsoids, 2 mm margin: 0 of 8,574), and crease signs.

## 4. The exterior hull alone does not stop the roll-up

| Dance mandiya, Accurate | Waist rise |
|---|---|
| Legacy hull | 224.2 mm |
| Exterior hull, ordinary nearest-point projection | 216.4 / 221.3 / 226.6 / 220.6 mm (four builds during development) |

A correct union boundary still expels trunk cloth inside the arm to the *nearest* exterior point, which is often the arm's outer face. The roll-up is a question of which side, not of which surface.

## 5. Side-keeping projection (ArmSideRule mode 4)

For particles flagged as trunk cloth (as before: the skirt, and the bodice more than 4 cm below the armpit):

- Projection is the ordinary exterior-hull projection, except when the particle is inside the body and its nearest exterior point is an **outer arm face**. Then the target is the nearest exterior point that is not one: the crease, or the arm's torso side. The particle leaves the body on the side it came from.
- An outer arm face is an exterior arm triangle whose normal faces away from the rest of the body: normal · (direction to the nearest non-arm surface point within 15 cm) <= the facing threshold. It is classified per frame against a BVH of the non-arm triangles.
- There is no push limit, and nothing is left inside the arm.

`test_body_collision_contacts`: a point inside the arm whose nearest exterior point is the outer face goes over the arm with the ordinary projection (x = 0.218) and to the crease with mode 4 (x = 0.152), outside both bodies.

Facing threshold sweep, Accurate Dance mandiya, exterior hull:

| Facing | Waist rise | Particles inside | Worst gap |
|---|---|---|---|
| -0.6 | 87.8 mm, then **219.5 mm** after a later change: unstable | 23 | 36.3 mm |
| -0.3 | 38.5 | 10 | 7.2 |
| **0.0 (chosen)** | 38.5 | 13 | 3.0 |
| 0.3 | 38.5 | 15 | 5.1 |
| 0.5 | 38.5 | 73 | 11.9 |
| 1.01 (every arm face) | 38.5 | 86 (2.3%, over the 2% limit) | 1.4 |

With 0.0, only arm faces that face the body (above sideways) are a way out for trunk cloth.

## 6. Armpit seams

With the exterior hull the underarm point, where the side seams and the sleeve-cap seams meet, sits in the crease. Sewn partners there were projected onto the two faces for a frame or two: Walk 17.5 mm and Moonwalk 18.9 mm worst seam gap (seams 3-7, flat x ±292 mm, y 1,208 mm). The garment already used one post-collision seam pass (re-solve sewing, then re-project). Two passes:

| | One pass | Two passes |
|---|---|---|
| Walk worst gap | 8.1-17.5 mm (varied between builds) | 1.6 mm |
| Moonwalk worst gap | 11.2-18.9 mm | 1.7 mm |

This is the existing per-garment setting, used for the armpit pinch by every sewn garment. Global defaults are unchanged.

## 7. Alternatives considered

- **Signed distance field of the union.** It has the same side problem as section 4: inside the overlap, its gradient points to the nearest exit, which is the outer arm. A voxel field also needs a resolution well under the 12 mm arm edges near the armpit, rebuilt per frame. The winding number gives the same inside/outside exactly, at 2.3 µs per point, with no grid.
- **Capsules and spheres on the bones.** These are useful as a broad phase, but the BVH over the mesh already is one, refitted per frame. As the contact surface they would replace the measured body with an approximation 1-2 cm off at the armpit, and they also overlap at every joint, so the side question remains.
- **Interleaved contact solve for body projection.** `XPBDClothSolver` exposes in-iteration contact hooks. They are used for the triangle contacts (`SCHOOL_UNIFORM_TRIANGLE_CONTACT_IMPLEMENTATION.md`). Body projection stays once per substep, after the iterations, as for every garment.

## 8. Limits

- The hull is rebuilt per frame at the end-of-frame pose, as the legacy mask was. Substeps interpolate the vertices linearly; the chord error is measured in `SCHOOL_UNIFORM_SPIN_ROOT_CAUSE.md`.
- Crease gap: at most one triangle wide. Particles there are placed on the neighbouring exterior faces.
- Skin folds within one SMPL segment are not culled (toes, head).
- The trunk flags are per garment: cloth that encloses a limb (sleeves) uses the ordinary projection.
- Cost: Accurate step time rises from about 370-410 ms to about 540-600 ms per frame under test load (hull update, winding signs near overlap, crease projections, the second seam pass, head contacts). Measured per clip in the final validation.
- Validated on the SMPL neutral body only.
