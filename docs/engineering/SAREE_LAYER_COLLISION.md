# Saree Layer Collision (2026-11-06)

## Collision matrix (layered outfit)
| Pair | Collision | Method |
|---|---|---|
| Body / every layer | Required | Overlap-aware body collider projection (unchanged) |
| Blouse (0) → saree (2) | Required | Triangle layer collision, 6 mm, edges and vertices included, continuous test |
| Petticoat (1) → saree (2) | Required | Triangle layer collision, 5 mm |
| Blouse (0) → accessory (3) | Required | 6 mm |
| Saree (2) → accessory (3) | Required | 6 mm |
| Blouse / petticoat | Off (configurable) | They do not overlap: blouse hem 1.10 m, petticoat band top at the tuck + 2 cm |
| Saree / itself, accessory / itself | Optional (off by default) | Vertex–triangle contacts interleaved with the iterations (`CONTINUOUS_CLOTH_SELF_COLLISION.md`) |
| Same cloth, nearby connected elements | Excluded | Shared vertex, or under 2 cm apart in the flat pattern |
| All particles (solver) | Unchanged | Particle self-collision, radius 2.8 mm in the layered outfit (4 mm legacy) |

Particles attached to a layer (kinematic tuck on the petticoat) are exempt from that layer's collision, since their offset is held by the attachment. Layer pairs are one-way (the inner layer is supported by the body). Nothing is moved outward arbitrarily: a particle is projected to `thickness` above the inner surface only when it is closer than that, or behind it within the recovery depth.

## Fix of the face-only gap
The previous test accepted only closest points strictly inside a triangle, and particles passed the blouse at triangle edges. Now:
- Interior edges and vertices are handled, with the side measured along the smooth vertex normal.
- Only the inner layer's boundary (openings) is skipped.
- A continuous segment test catches crossings deeper than the proximity search.

All three are unit-tested (`test_cloth_triangle_collision`).

## Effect on "saree under the blouse" (Accurate, under-blouse limit 70 / 3538 for Nivi)
| Clip | Legacy (face-only) | Layered |
|---|---|---|
| Nivi Jump | 85 | 127 |
| Nivi Spin | 123 | 81 |
| Nivi Dance mandiya | 169 | 125 |
| Nivi Pop hits | 124 | 100 |
| Nivi Squat | within | 80 (regression) |
| Kandyan Dance mandiya (limit 116) | 128 | 119 |

## Diagnosis of the remaining counts (Nivi Jump, worst frame 3.82 s, 127 particles)
- All 127 are above the blouse hem: 82 on the pallu rise across the front, 45 on the pallu hang down the back.
- 117 of them are matched to blouse particles more than 2 cm off the body, where the blouse bridges a concavity (front between the bust, upper back).
- Only 15 are next to a blouse opening.

The metric counts a saree particle within 3 cm of a blouse particle and more than 5 mm beneath it along the blouse particle's body normal. Where the blouse stands off the body the metric is sensitive to the blouse's own curvature. The layer collision keeps saree particles outside the blouse triangles, and the two disagree there.

**Not resolved:** the metric definition is kept unchanged, as required, and the counts are reported against the original limit. Separating genuine pass-through from bridging geometry would need a triangle-side test in the metric (a definition change, not made) or a blouse that follows the concavities.
