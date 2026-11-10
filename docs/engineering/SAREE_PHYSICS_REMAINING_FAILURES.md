# Saree Physics: Remaining Failures (2026-11-07)

Accurate quality, layered outfit, **12 constraint iterations** (production since this phase), every metric every frame. Full tables: `PHASE_FINAL_VALIDATION.md`. **8 of 16 cases are within every limit.**

| Case | Exceeds (limit) | Classification of under-blouse at its worst frame (crossing / opening / outside / ambiguous) | Cause (evidence) |
|---|---|---|---|
| Nivi Jump | under blouse 73 (70) | 17 / 1 / 36 / 19 | Mostly proximity outside the blouse surface where the blouse stands off the body; genuine crossings at the skin-pinned pallu band (`SAREE_BLOUSE_TRUE_CROSSING_ANALYSIS.md`) |
| Nivi Spin | under blouse 155 (70) | 33 / 9 / 60 / 53 | Same; the stiffer saree (12 iterations) presses the pallu onto the blouse during the turn (at 6 iterations: 123) |
| Nivi Dance mandiya | saree p95 21.5% (20%), under blouse 112 | 34 / 3 / 39 / 36 | Stretch in the pleats below the tuck, weft (vertical), under inertial load: iteration-limited (31.9% at 6 iterations) |
| Nivi Pop hits | under blouse 134 (70) | 29 / 10 / 58 / 37 | As Jump |
| Kandyan Jump | saree p95 24.2%, under blouse 138 (116) | 31 / 4 / 53 / 50 | Stretch in the gathered layer below the frill-fold tuck, weft, on landing (33.9% at 6 iterations) |
| Kandyan Spin | penetration depth 17.82 mm (15 mm); 22 / 5824 particles inside the body (within the 2%) | — | New at 12 iterations (6 iterations: within). Deepest particles not yet localised |
| Kandyan Dance mandiya | saree p95 27.9%, under blouse 123 (116) | 25 / 9 / 50 / 39 | As Kandyan Jump (37.2% at 6 iterations) |
| Kandyan Dance turn | saree p95 24.0% | — | As Kandyan Jump (29.8% at 6 iterations) |

## Resolved since the previous matrix
**Nivi Squat.** The failing metric was **tuck stretch p95 32%** at 2.45 s (limit 30%), not the under-blouse count (65, within). At 12 iterations: tuck 24%, within every limit.

**Nivi Walk and Dance turn, blouse seam gap 16.07 mm.** This appeared after the 10 mm tuck-vertex initial-position fix; within at 12 iterations (0.58 mm). The motion results are sensitive to initial conditions: a single vertex starting 10 mm differently changed Nivi Spin from 20.8% / 81 to 22.6% / 123. Single-clip threshold crossings are therefore weak evidence, and decisions were made on the full matrix.

**test_layered_outfit, section `layered`.** The initial-penetration march no longer moves cloth-attached particles (`GarmentSimulation::setupSewn`).

## High speeds (isolated peaks explained)
The reported maximum speed covers every particle of the outfit. Over the 12-iteration matrix it reaches 76.2 m/s (Nivi) and 66.6 m/s (Kandyan).

Per layer (current source):

| Clip | Blouse peak | Petticoat peak | Saree peak |
|---|---|---|---|
| Nivi Dance turn | 7.6 m/s | **76.2 m/s** at 3.10 s | 56.5 m/s |
| Nivi Dance mandiya | 20.0 m/s | **75.8 m/s** at 3.67 s | 25.5 m/s |
| Kandyan Dance turn | 10.1 m/s | **56.1 m/s** at 0.62 s | 49.9 m/s |

Peak details:
- **Petticoat peaks:** particles at thigh / knee height (y = 0.32–0.57 m), 7.9–8.6 mm from the body (the body-collision thickness), moving at 0.3–5.9 m/s one frame earlier.
- **Saree peaks:** a hem already moving at 37.2 m/s (Nivi), and a particle at 8.3 mm from the body accelerating from 0.3 m/s (Kandyan).

**Cause:** the fast-moving legs sweep through the narrow petticoat tube and the hem, and the body projection moves the contacting particles in one substep. The velocity derived from positions carries that move. This is the body-collision response shared by every garment, not saree jitter.

Saree-only peaks without leg contact are free-hem whips: for example 21.7 m/s at the hem in Nivi Dance turn at 6 iterations, with no saree particle above 30 m/s in that clip.

Not changed: changing the body-projection velocity handling would alter every garment's validated results and needs its own validation.

## Open (not solved in this phase)
- **Under-blouse proximity:** caused by the blouse fit (34% of blouse particles more than 2 cm off the body, `BLOUSE_COLLISION_GEOMETRY.md`) and the kinematic skin pin. It needs a blouse pattern change and a two-way pin coupling.
- **Remaining stretch** in the four fast clips: more iterations reduce it further (24 iterations: Nivi Spin 13.2%) at a proportional cost.
- **Kandyan Spin penetration depth.**
- **Shawl Spin retention, and knife / box pleat motion:** not addressed in this phase (`GENERALIZED_DRAPING_VALIDATION.md`).
