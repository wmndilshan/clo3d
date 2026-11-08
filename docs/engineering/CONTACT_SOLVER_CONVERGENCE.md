# Contact Solver Convergence (2026-11-06)

## Question
Do collision contacts and the stretch / bending constraints fail to converge together with 6 Gauss–Seidel iterations, and is that what leaves the saree overstretched in fast motions?

## Solver structure (`cpp/physics/XPBDClothSolver.h`)
Per substep:
1. Predict.
2. Run 6 iterations of distance, bending, sewing, attachment and tether constraints, plus an optional contact solve (`contactSolveHook`; before stretch with `contactSolveFirst`).
3. Particle self-collision.
4. Substep hook: body attachments, body projection, layer collision, floor.
5. Velocity update.

Multipliers are reset every substep (no warm start). Body projection and the original layer collision act after the iterations.

## Implemented (opt-in, `ClothCollisionConfig`; defaults reproduce the earlier behaviour exactly)
| Option | Behaviour |
|---|---|
| `layerInIterations` | Layer contacts (outer particle against the inner triangle point, smooth normal, barycentric point fixed for the substep, inner layer treated as immovable) detected once per substep after prediction and solved in every iteration. The post-iteration pass keeps only the continuous crossing test and deep recovery |
| `contactSolve = XPBD` | Unilateral XPBD contacts `C = d − thickness ≥ 0` with an accumulated multiplier clamped at λ ≥ 0: a push can be released in later iterations. Optional `contactCompliance`, position-based Coulomb friction (`ClothLayerPair::friction`, `selfFriction`), and the displacement cap |
| `contactBeforeStretch` | Contacts solved before the stretch constraints in each iteration |
| `ClothSimSettings::tetherLayers` / `tetherSlack` | Long-range attachments: a unilateral distance limit from each free particle to its nearest attached particle (flat distance × (1 + slack)) |
| `ClothSimSettings::iterations` | Unchanged default of 6; per-garment setting |

**Unit test (`test_contact_aware_xpbd`).** A 1 m sheet falls onto a fixed bumpy layer:

| Mode | Stretch p95 | Particles below the layer (away from its border) |
|---|---|---|
| Post-iteration projection (original) | 0.40% | 3, up to 42 mm |
| In-iteration projection | 0.24% | 0 |
| In-iteration XPBD | 0.29% | 0 |

The unilateral property is checked (a separated contact never pulls), friction reduces sliding, and runs are deterministic.

## Saree measurements (Accurate, identical starts)
**Contact-aware variants:**

| Variant | Nivi Spin p95 | Nivi under-blouse | Kandyan Jump p95 | Kandyan under-blouse |
|---|---|---|---|---|
| Production | 22.6% | 123 | 33.9% | 39 |
| Layer contacts in iterations, XPBD | 22.4% | 139 | 32.6% | 199 |
| + contacts before stretch | 22.3% | 118 | 42.9% | 50 |
| + saree self-collision (XPBD) | 219% (diverged) | — | — | — |

**Tethers:**

| Variant | Nivi Spin p95 (tuck) | Nivi Dance mandiya p95 | Kandyan Jump p95 |
|---|---|---|---|
| Production | 22.6% (25%) | 30.3% | 33.9% |
| Tethers, 5% slack | 27.5% (**57%**) | 26.3% | 28.8% |
| Tethers, 15% slack | 21.3% (28%) | — | 33.6% |

**Iterations:**

| Iterations | Nivi Spin p95 | Kandyan Jump p95 | Nivi Spin step | Kandyan Jump step |
|---|---|---|---|---|
| 6 (production) | 22.6% | 33.9% | ≈ 400 ms | ≈ 500 ms |
| 12 | **16.2%** | **24.2%** | 530 ms | 705 ms |
| 24 | 13.2% | — | 805 ms | — |

## Where the stretch is (worst frames, constraints over 20%)
- **Nivi Spin, 1.72 s:** 583 of 10,313, mostly **pleats below the tuck**, weft (vertical) at 0.8–1.0 m.
- **Kandyan Jump, 1.00 s:** 1,385 of 17,001, the **gathered layer below the frill-fold tuck**, weft at 0.4–0.8 m.
- **Nivi Dance mandiya, 3.60 s:** pleats at 0.2–0.6 m, weft and warp.

All three are vertical extension of fabric hanging from the tuck under inertial (turning / landing) load.

## Conclusions
1. The saree stretch failures are **not** caused by the contact ordering. Moving the layer contacts into the iterations, with or without XPBD multipliers, leaves stretch p95 within ±1.5 points. These options stay opt-in.
2. They **are** iteration-limited: the same clip drops from 22.6% to 16.2% at 12 iterations and 13.2% at 24. A tall, light, stiff hanging sheet does not converge in 6 Gauss–Seidel iterations under fast load.
3. More iterations also raise the under-blouse count and the genuine crossings (Nivi Spin: 123 → 155, crossings 33). The stiffer saree is pressed harder against the blouse. The full-matrix comparison of 6 vs 12 iterations decides (`PHASE_FINAL_VALIDATION.md`).
4. Tethers trade stretch in one place for stretch at the tuck. They are not adopted.
5. Saree self-collision with XPBD contacts diverges on the dense resting contacts. It stays off.
