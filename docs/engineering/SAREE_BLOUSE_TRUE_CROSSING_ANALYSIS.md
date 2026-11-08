# Saree–Blouse True Crossing Analysis (2026-11-06)

"True crossing" is the `Crossing` category of `LayerPenetrationClassifier`: a saree particle on the body side of the closed (interior) blouse surface by more than 1 mm (`UNDER_BLOUSE_CLASSIFICATION_ANALYSIS.md`). The original under-blouse metric is unchanged and reported separately.

## Where they occur
In the per-particle records at the worst frame (Nivi Jump), 12 of the 13 genuine crossings are on the pallu hang just behind the shoulder:
- fabric u = 3.95–4.10 m, i.e. the pallu-pin columns and their neighbours;
- heights 1.33–1.42 m;
- 1.4–3.5 mm deep, with one at 14.8 mm.

Normal agreement between the blouse face and the body there is 0.32–0.55, which is the curve over the shoulder. The deepest crossing over whole clips is 26–30 mm in every Nivi motion clip (Idle 21 mm). Particles reaching that depth are rare: at most 23–31 crossings in any frame.

## Mechanism
The pallu pin is a framed attachment to the skin at about 3.5 cm from it, so its particles are kinematic. The blouse shoulder deforms with the arm and the blouse surface moves past the pinned band. Layer collision can only move the saree particle, and a kinematic particle cannot be moved, so the free neighbours tied to the pinned band are held under the blouse by their stiff constraints.

## Corrections evaluated (Accurate, identical starts; Nivi Jump unless noted)
| Variant | Original metric | Crossings at worst | Max crossings | Other effects | Decision |
|---|---|---|---|---|---|
| Production: pin on the skin (framed), recovery 0.75 × 12 mm | 84 | 13 | 23 | — | **kept** |
| Deeper recovery: 1.0 × 25 mm | 647 | 264 | 264 | tuck p95 23% → 75%, saree p95 32% | rejected |
| Pin on the blouse bodice shoulder (kinematic, triangles inside the shoulder joints) | 245 | 68 | 79 | pallu 0.21 m (limit 0.15), tuck 44%, 60 m/s; Spin: pallu 0.35 m, 108 m/s | rejected |
| Pin on the nearest blouse triangles, sleeve included (earlier phase) | Spin 146–169 | — | — | Spin pallu 0.37 m | rejected |
| Layer contacts in the iterations (XPBD, unilateral) | Spin 139 (prod. 123) | — | — | Kandyan Jump 199 (prod. 39) | not adopted |
| 12 solver iterations | Spin 155 (prod. 123) | 33 | 42 | saree p95 22.6% → 16.2% | see `PHASE_FINAL_VALIDATION.md` |

## Findings
- Pinning the pallu to the blouse moves the pin with a garment that itself slides on the shoulder: retention fails and the crossings triple. A skin pin is the stable anchor available.
- Recovering deeper particles pushes fabric that is legitimately inside other saree layers. The 9 mm recovery depth is a safety limit, not a tuning parameter.
- Genuine crossings are 0–1% of the saree particles in the production configuration. The original metric's exceedances are dominated by proximity outside the blouse surface (blouse stand-off, `BLOUSE_COLLISION_GEOMETRY.md`) and by ambiguous near-surface cases.

## Remaining
A crossing-free shoulder needs one of two changes:
- a two-way coupling, so the blouse yields to the pinned band (the stable formulation is open: the previous two-way attachment was unstable at large offsets);
- or a pin that is a cloth-cloth constraint stable under blouse sliding.

Neither was achieved in this phase.
