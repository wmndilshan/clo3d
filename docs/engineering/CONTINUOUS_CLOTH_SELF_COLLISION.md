# Triangle-Based Cloth Collision (2026-11-06)

Module: `cpp/physics/ClothTriangleCollision.h`
Tests: `cpp/physics/tests/test_cloth_triangle_collision.cpp` (`test_cloth_triangle_collision`)

## Why particle collision was not enough
The solver's existing self-collision (`XPBDClothSolver::resolveSelfCollisions`) keeps particles at least 2 r apart. With the saree's 5 cm grid, two layers 9 mm apart can still cross between the particles: a particle passes through the interior of another layer's triangle, or two edges pass through each other. The earlier outfit layer test (`ClothSimSettings::layerSplit`) had a different gap: it was face-only, so saree particles slipped through the blouse wherever the closest point lay on a triangle edge or vertex.

## What is implemented
A position-based collision stage on the cloth triangles. It runs inside the XPBD substep, after body projection, through the `GarmentSimulation` substep hook. It is configured by an explicit collision matrix (`ClothCollisionConfig`) over per-vertex layers (`SewnGarment::vertexLayer`).

| Component | Method |
|---|---|
| Broad phase | Flat hashed grid, rebuilt every pass by counting sort, with no per-cell allocations. Triangles and edges are inserted over their **swept** boxes (substep start and end positions) plus thickness, so a pair that crossed within the substep is still a candidate. Boxes spanning more than 32 cells are clamped, so cost stays bounded for runaway input. |
| Layer collision (inner → outer, one-way) | Outer particles are kept at least `thickness` outside the inner layer. The closest point may be in a face, on an interior edge or at an interior vertex. The side is measured along the inner layer's smooth (vertex-interpolated, outward-oriented) normal. Closest points on the inner layer's **boundary** (neckline, hem, openings) are skipped, so cloth may pass around an edge. |
| Continuous test | Segment from substep start to end against the triangles; catches crossings deeper than the proximity search. |
| Layer response | Inelastic: the particle moves onto the surface, and its inward normal velocity is removed. |
| Self-collision, vertex–triangle | The side comes from the start-of-substep configuration. It is used only if the vertex projected inside the same triangle then and the triangle did not flip; otherwise a sign change of the plane distance means the vertex passed *beside* the triangle. |
| Self-collision, edge–edge | Edge-pair normal. Near-parallel pairs (under about 10°) are skipped because their closest points are ill-defined. Interior closest points only. History side as for vertex–triangle. |
| Topology-aware exclusion | Elements sharing a vertex never collide. Same-panel elements closer than `restExclusion` (2 cm) in the flat pattern never collide: folds and neighbouring triangles bring them together legitimately. |
| Initial-contact exemption | Pairs in contact in the setup state are exempt, and are released once they separate beyond 2 × thickness. An initial drape is not intersection-free (about 650 edge pairs of the Nivi drape start within 3 mm). |
| Response cap | Each participant's displacement is capped at the contact depth. With an immovable participant (a kinematic tuck particle) and a small barycentric weight on the movable one, the exact mass-weighted solution moves that particle by depth / weight; measured 400 m/s spikes before the cap. |
| Contact-constraint mode (`selfInIterations`) | Contacts are detected once per substep after prediction (`XPBDClothSolver::contactDetectHook`) and solved after every constraint iteration (`contactSolveHook`), interleaved with stretch and bending. Both hooks are empty by default, so existing solver behaviour is unchanged. |

## Unit validation (all with a disabled-collision control run)
Every case was run with collision on and off. The off run shows the crossing really happens; the on run shows it is prevented.

| Scenario | Collision off | Collision on |
|---|---|---|
| Sheet falling at 6 m/s onto a fixed layer | 49 / 49 particles below, −480 mm | 0 below, min 6.00 mm (thickness) |
| Particle onto an interior **edge** / **vertex** (the face-only test's gap) | — | final height 6.00 mm in all three cases |
| Particle crossing in one substep at 40 m/s (beyond the proximity search) | — | caught by the continuous test (1 crossing), 6.00 mm |
| Particle beside the inner layer's boundary | passes around (not caught on the boundary) | same, by design |
| Folded strip (same panel, far apart in the pattern), 4 m/s | −318 mm | min 3.00 mm (vertex–triangle) |
| Two thin triangles crossing as an X, 3 m/s (only edge–edge can catch it) | −115 mm | 3.00 mm (3 edge–edge contacts) |
| Flat sheet at rest | — | 0 contacts, 0 movement (no false contacts) |
| Sharp fold within / beyond the exclusion distance | — | 0 contacts at 0.25 m exclusion; 43 contacts with exclusion 0 |
| Determinism | — | bit-identical repeated runs |

## Results on the saree outfit (measured, not assumed)
**Layer collision (blouse → saree, petticoat → saree)** is on in the layered outfit. During the Nivi settle it handles about 340,000 contacts and 600–900 continuous crossings, at about 4.7 ms per substep.

**Saree self-collision** is implemented and switchable (Outfit tab, `OutfitDefinition::sareeSelfCollision`) but **off by default**. The measured reason (Nivi, Accurate, Spin clip, petticoat tuck):

| Configuration | Saree stretch p95 | Tuck stretch p95 | Saree under the blouse | Step time |
|---|---|---|---|---|
| Self-collision off | 20.8% | 22% | 81 | 401 ms |
| Vertex–triangle, interleaved (best self-collision configuration) | 28.7% | 35% | 133 | 508 ms |

Settle-phase variants (stretch p95 after 30 fitting steps; no self-collision gives 8%):

| Self-collision variant | p95 |
|---|---|
| Vertex–triangle + edge–edge, after the iterations | 21% |
| … without the crossing response | 17% |
| Vertex–triangle only, after the iterations | 18% |
| Vertex–triangle, interleaved, no crossing response, no margin | 12–14% |
| All contacts interleaved, 50% detection margin | 97% (rejected) |

**Root cause.** The saree's layers rest on each other: wraps, pleats and the folded pallu give 1,000–5,000 resting contacts per substep. With 6 Gauss–Seidel iterations, the position-based contacts and the stretch constraints do not converge together, so every contact leaves stretch behind. Enabling self-collision trades stretch for layer separation and pushes the pallu further into the blouse.

**What this needs.** More iterations or a contact-aware solve, plus friction between layers. Neither was done in this phase.

## Development history (measured failures)
1. **Runaway contacts.** About 70,000 vertex–triangle and 150,000 edge–edge contacts per substep. Cause: an edge–edge direction taken from ill-defined closest points of near-parallel edges, and plane-sign "crossings" of vertices passing beside a triangle. Fixed with the pair normal, the parallel skip and history validity.
2. **Settle explosion at 60 m/s,** even without self-collision. Cause: two-way point–triangle attachments with offsets up to 9 cm. The gradient ignores the normal's rotation, which dominates at offsets several times the 2.5 cm triangle size. Fixed with kinematic cloth attachments (see `PETTICOAT_AND_SAREE_TUCK.md`).
3. **400 m/s spikes.** The barycentric push blow-up; fixed by the displacement cap.
4. **Tangled initial drape.** Fixed by the initial-contact exemption and by keeping the pallu hang outside the wrap layers.

## Performance
Self-collision is detected once per substep and solved in every iteration. In the settle it handles about 1.2 million vertex–triangle contacts and costs 13.4 s of the 65 s settle (Nivi, layered outfit). Layer-only collision costs about 4.7 s over the same settle.
