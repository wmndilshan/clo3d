# Under-Blouse Classification Analysis (2026-11-06)

## 1. The original metric (unchanged)
Defined in `SareeMotionHarness::measure` (`cpp/fitting/tests/SareeMotionHarness.h`). It is evaluated every frame, and its limit is 2% of the saree particles (70 Nivi, 116 Kandyan).

A saree particle counts if all three hold:
- it is within **3 cm** of a blouse *particle*;
- it lies more than **5 mm beneath** that particle along the particle's outward body normal;
- its own body distance is smaller than that blouse particle's.

The per-frame count is aggregated as the clip maximum.

Particle population, distances, normal test, aggregation and limit are all untouched. It is a proximity test against blouse *particles*, not against the blouse *surface*.

## 2. Supplemental classification (reported, never subtracted)
Module: `cpp/physics/LayerPenetrationClassifier.h`. Each particle counted by the original metric is classified against the blouse surface:

1. Closest point q on the blouse, by exact point–triangle distance over all blouse triangles, with its region (face, edge or vertex).
2. Face normal of that triangle, oriented by the body normal at q.
3. Signed distance `side = dot(p − q, n)`.

| Category | Definition |
|---|---|
| **Crossing** | q interior (face, interior edge, interior vertex) and side < −1 mm: on the body side of the closed surface, a genuine penetration |
| **Opening** | q on an open boundary: a boundary edge (both ends boundary vertices) or a boundary vertex. Sewn seam vertices are interior. These are necklines, armholes and the hem |
| **Outside** | q interior and side > +1 mm: outside the blouse surface; counted by the proximity metric because of the blouse geometry |
| **Ambiguous** | \|side\| ≤ 1 mm, or the oriented face normal agrees with the body normal by less than 0.3 (folded triangle, normal tangent to the body), or no triangle found |

The harness also reports, per clip:
- the categories at the original metric's worst frame;
- the maximum crossing, opening and outside counts over all frames, with their times;
- the deepest crossing and the number of counted particles next to blouse areas more than 2 cm off the body.

For every counted particle at the worst frame it records the particle, triangle, region, closest point, signed distance, distance and normal agreement (`SareeMotionResult::ubRecords`).

**Desktop:** Outfit tab → Inspection → "Collision diagnostics (saree / blouse)", or `--collision-diagnostics`. Off by default. It shows crossings in red, openings in yellow, outside / ambiguous in blue and blouse open-boundary vertices in white, with the counts.

## 3. Classifier tests (`test_layer_penetration_classifier`, known geometry)
All 12 cases classify as expected:
- above a face → outside;
- below a face, below an interior edge, below an interior vertex → crossing;
- beside an open boundary edge or beyond an open corner → opening;
- 0.5 mm below → ambiguous;
- outward reference tangent to the surface → ambiguous;
- below an unsewn panel edge → opening, but **below the same edge sewn** → crossing;
- above / below a bent sheet → outside / crossing (follows the current positions);
- repeated classification → identical.

## 4. Measurements (Nivi, Accurate, current production configuration)
Classification of the original metric's particles at its worst frame:

| Clip | Original (limit 70) | Crossing | Opening | Outside | Ambiguous | Max crossings in clip | Deepest crossing |
|---|---|---|---|---|---|---|---|
| Jump | 84 | 13 | 4 | 46 | 21 | 23 @ 1.77 s | 29.8 mm |
| Pop hits | 100 | 18 | 9 | 48 | 25 | 31 @ 1.73 s | 28.5 mm |
| Spin, 12 iterations (experiment) | 155 | 33 | 9 | 60 | 53 | 42 @ 3.82 s | 29.4 mm |

The first classifier version (before the ambiguous category) reported, for Jump, Squat and Pop hits:

| Clip | Original | Crossing | Opening | Outside |
|---|---|---|---|---|
| Jump | 84 | 26 | 4 | 54 |
| Squat | 65 | 16 | 15 | 34 |
| Pop hits | 100 | 37 | 9 | 54 |

The ambiguous category now holds the near-surface and folded-normal cases that were previously forced into crossing or outside.

**Where the genuine crossings are** (Nivi Jump, worst frame, per-particle records):
- 12 of 13 are on the pallu hang just behind the shoulder: fabric u = 3.95–4.10 m, the pallu-pin columns (±1 around the shoulder at u ≈ 4.0) and their neighbours, at heights 1.33–1.42 m.
- Most are 1.4–3.5 mm deep, with low normal agreement (0.32–0.55, the shoulder curve).

**Root cause:** the pin was a framed attachment to the *skin*, so the pinned band is kinematic. When the blouse shoulder deforms with the arm, the blouse surface rises past the pinned band, and collision cannot move kinematic particles. This is a kinematic-attachment / deforming-layer interaction, not a collision-detection gap. Fix under evaluation: pin to the blouse *bodice* shoulder (§6).

**Where the "outside" detections come from:** the blouse stands off the body. Settled Nivi outfit: 362 of 1,062 blouse particles (34%) are more than 2 cm from the body, mostly in two places:
- lower back, y = 1.10–1.20 m: 102 of 140 beyond 2 cm, 59 beyond 4 cm;
- under the bust, front y = 1.15–1.30 m: about half beyond 2 cm.

The proximity test then flags saree particles lying on the blouse there. Cause: pattern shaping. Waist suppression in the darts is limited to 3 cm per side (`SareeBlouseGarments::parameters`), so the lower blouse hangs straight from the shoulder blades and the bust (`BLOUSE_COLLISION_GEOMETRY.md`).

## 5. Rejected: deeper recovery
Recovering particles up to the full search radius of 2.5 cm (instead of 0.75 × 1.2 cm), Nivi Jump:
- original metric 84 → **647**;
- crossings 13 → 264;
- tuck stretch 23% → 75%.

Projecting deep particles along the blouse normal also catches fabric that is legitimately inside the outer layers. The recovery depth is now configurable (`ClothCollisionConfig::layerRecoveryDepth`); the default of 0.75 is unchanged.

## 6. Bodice-shoulder pallu pin (evaluation)
Results in `SAREE_BLOUSE_TRUE_CROSSING_ANALYSIS.md`.
