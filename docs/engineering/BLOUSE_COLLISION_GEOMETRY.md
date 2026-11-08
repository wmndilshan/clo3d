# Blouse Collision Geometry (2026-11-06)

## Representation
The saree collides with the **simulated blouse mesh itself** (layer 0 of the layered outfit). There is no separate proxy.

| Property | Value |
|---|---|
| Collision surface | The blouse triangles at their current, deformed positions |
| Normals | Smooth, recomputed every pass |
| Contact thickness | 6 mm |
| Search radius | 12 mm; recovery to 9 mm behind the surface |
| Open boundaries | Neckline, armholes, sleeve hems and blouse hem are boundary edges and are skipped by design. Sewn seams are interior |

Render and collision geometry are therefore identical, so there is no proxy-to-render error to measure. A coarser proxy was not introduced: the measured problems are not resolution errors of the surface (below).

## Stand-off from the body (settled Nivi outfit)
Body distance of every blouse particle:

| Zone (height) | < 1 cm | 1–2 cm | 2–4 cm | > 4 cm |
|---|---|---|---|---|
| Back, 1.10–1.20 m (lower back) | 17 | 11 | 93 | 59 |
| Back, 1.25–1.45 m | 221 | 72 | 35 | 3 |
| Front, 1.15–1.30 m (under the bust) | 77 | 80 | 98 | 18 |
| Front, 1.35–1.45 m | 106 | 12 | 0 | 0 |
| Sides, 1.15–1.25 m | 9 | 15 | 37 | 10 |

362 of 1,062 particles (34%) are more than 2 cm off the body.

## Causes
- **Lower back:** the blouse hangs straight from the shoulder blades across the lumbar hollow.
- **Under the bust:** the blouse bridges the concavity below the bust.

Both are pattern shaping. `SareeBlouseGarments::parameters` limits the waist suppression taken by the darts or princess seams to `clamp(0.5 × (armpitX − waistX), 0, 0.03)`, at most 3 cm per side, while the measured chest-to-waist half-girth difference of the SMPL body is larger. This ease is intended for a regular-fit blouse, and the default `Fitted` type adds 6% chest ease on top.

## Effect on the metrics
Where the blouse stands off, the original under-blouse proximity test flags saree particles that lie *outside* the blouse surface ("outside" category: 46–60 of the counted particles in Nivi Jump, Pop hits and Spin). Genuine crossings are elsewhere (`UNDER_BLOUSE_CLASSIFICATION_ANALYSIS.md` §4).

## Not changed in this phase
Tightening the blouse (more suppression, back shaping) is a garment-geometry change. It would alter `test_saree_blouse` and the blouse's validated fit, and must be designed as a pattern change with its own fit validation, not as a collision offset. It is recorded here as the root cause of the proximity detections.
