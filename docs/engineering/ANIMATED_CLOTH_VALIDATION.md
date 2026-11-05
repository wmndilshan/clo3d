# Animated Cloth Validation

## Protocol

`test_animated_cloth_validation` imports the real CC0 Antonia avatar, creates the existing default T-shirt mesh, initializes the existing CPU `XPBDClothSolver`, pins the same upper garment region as the desktop path, and runs 16 frames at 30 Hz for each scenario. Each scenario is run twice from identical initial state.

Scenarios:

- idle-to-walking transition;
- continuous walking;
- squat;
- fast arms-up motion.

Each frame evaluates motion, deforms the body, updates pinned garment targets, advances XPBD, projects outside the updated body query, and records finite-state, attachment, penetration, and velocity metrics.

## Measured results

| Scenario | Max attachment error (m) | RMS attachment error (m) | Max penetration (m) | Penetrating samples | Max speed (m/s) | Repeat error (m) |
|---|---:|---:|---:|---:|---:|---:|
| idle-to-walking | 0.00000000 | 0.00000000 | 0.00000000 | 0 / 44,704 | 9.17290211 | 0.00000000 |
| walking | 0.00000000 | 0.00000000 | 0.00094295 | 1 / 44,704 | 6.86584139 | 0.00000000 |
| squat | 0.00000000 | 0.00000000 | 0.00000000 | 0 / 44,704 | 9.30013561 | 0.00000000 |
| arms-up fast | 0.00000000 | 0.00000000 | 0.00125535 | 2 / 44,704 | 9.95134449 | 0.00000000 |

## Interpretation

The tested CPU path is finite and bitwise-repeatable at the reported position tolerance. Pinned targets do not detach because they are explicitly updated before each solver step. Small residual penetration remains near moving/high-curvature body regions; it is observed evidence, not a claim of perfect collision. The current nearest-vertex body query is also computationally expensive and should be replaced or accelerated before production-scale motion validation.

GPU deforming-body collision is not part of this result.
