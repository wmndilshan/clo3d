# School Uniform Fitting

Code: `cpp/fitting/SchoolUniformGarments.h`. Test: `test_school_uniform_fitting`. Pattern and parameters: `SCHOOL_UNIFORM_PATTERN_DESIGN.md`.

## Result

Fitted on the SMPL neutral body, A-pose, with the default configuration and the tie:

| Metric | Measured | Test limit |
|---|---|---|
| Worst seam gap | 0.044 mm | below 4 mm |
| Waist / sleeve / collar / other seams | 0.012 / 0.020 / 0.022 / 0.044 mm | |
| Stretch p95 | 7.95% | below 10% |
| Stretch max | 123.0% | reported |
| Particles inside the body | 0 of 3,796 | 0 |
| Tie crossings at rest | 0 of 42 blade particles | 0 |
| Fit time | 75.0 s, with tests sharing the machine | reported |

Without the tie: gap 0.027 mm, p95 7.70%, max 81.0%, 0 of 3,754 inside the body.

The fit runs its full budget of 420 steps and does not report convergence. The 10% p95 limit is one set for this test, not a general project limit.

## Sizing on this body

| Quantity | Value |
|---|---|
| Natural waist height | 1.1075 m |
| Bodice hem height (waist seam) | 1.0975 m (natural waist − 1 cm) |
| Natural waist girth | 0.8624 m |
| Bodice hem girth | 0.9817 m |
| Armpit girth | 1.1690 m |
| Chest width (pattern) | 1.0170 m |
| Skirt length (pattern) | 0.6756 m |
| Knee height | 0.4719 m |

The sizes come from body measurements and the ease values in `SchoolUniformConfig`. There is no arbitrary scale.

**The garment rises on the fit.** The centre-front neck moves from 1.4082 m in the pattern to 1.4495 m when fitted, about 4.1 cm. The cause was not isolated; the block has no darts, so the bust is a likely contributor. The hem rises with it: the planned 5 cm below the knee becomes a fitted lowest point of 0.452 m, about 2 cm below the knee joint.

## Stages

1. **Placement.** The bodice panels are placed on the body as the blouse is. The skirt starts with radial folds at the waist that blend over 6 cm onto the hanging column, and the fold depth is solved so each fold's arc length equals the pattern it carries. The tie is placed 1.2 cm in front of the frock, and below the waist seam it also clears the skirt folds.
2. **Fit.** The `GarmentSimulation` fit stage with the existing XPBD solver. Every sewing pair closes during the fit; no seam is rescaled.
3. **Iterations.** The uniform uses 12 constraint iterations per substep. The global default stays 6. This is a per-garment setting, as for the saree.

## Decisions made from measurements

These values are from intermediate versions of the garment, so they compare the options at that stage and are not final results.

**Iterations.** Fitted stretch depends on the iteration count. At one stage, p95 was 10.6% with 6 iterations, 7.5% with 12 and 6.2% with 24. 12 was chosen because it passes the limit and doubling it again gained little. The cost is a slower step, which is reported in `SCHOOL_UNIFORM_MOTION_VALIDATION.md`.

**Fold depth.** An earlier closed-form fold amplitude gave only about 1.4× arc length at a gather of 2, so the skirt started compressed. It was replaced by an exact bisection (`foldDepth`).

**Waist material band.** A softer material around the waist seam (2% stiffness) had no useful effect on stretch and also reduced bending. Removed.

**Waist seam construction.** Three constructions were built:

| Construction | Measured | Decision |
|---|---|---|
| All waist pairs sewn | Gap 0.13-0.19 mm at that stage (now 0.012 mm). Hem edge puckers to about 1.5× rest length | **Kept** |
| Gathering stitches (every second pair sewn) | **The seam was visibly open, with skin showing, in screenshots.** The seam-gap metric did not detect it, because it measures only sewn pairs | Rejected |
| Kinematic waist seam | Seam closed, but the skirt bunched up, the hem rose to 0.488 m, gaps were 29.5 mm and 11.7 mm, and the tie was pushed inside | Rejected |

The hem pucker was first treated as a defect. A gathered seam does draw its edge in, so it is now accepted and documented as a property of the construction. The fit metrics include it.

**Front placket.** Three constructions were measured, and the placket is now closed from the top button down. Sewing only at the buttons, as the blouse does, let the tie pass through the gap in motion. Sewing above the top button as well, inside the collar's V, held the fit gap at 2.889 mm, against 0.044 mm without those pairs. The comparison is in `SCHOOL_UNIFORM_MOTION_VALIDATION.md`.

**A lesson for the seam metric.** The seam-gap metric only sees sewn pairs. Removing pairs improves the number while the garment is visibly worse. Any future change to the seam pairing has to be judged by eye as well.

## Limitations

- **The fit is good; motion is not.** A clean fit says nothing about the roll-up and other failures in `SCHOOL_UNIFORM_MOTION_VALIDATION.md`.
- **The arm-side rule** (`SCHOOL_UNIFORM_ROLLUP_ROOT_CAUSE.md`) is active during the fit as well. The fit results are the same to the printed precision with it on and off: gap 0.044 mm, p95 7.95%, 0 of 3,796 inside the body.
- **The exterior collision (default since the second 2026-11-08 phase) changes the fit.** It is the second post-collision seam pass that does it (`SCHOOL_UNIFORM_UNIFIED_COLLISION_DESIGN.md`, section 6): worst gap 0.002 mm, stretch p95 **9.29%** (was 7.95%), 0 of 3,796 inside the body. With one seam pass it is 0.044 mm and 7.88%. p95 stays under this test's 10%, with less margin. The tables above are from the earlier configuration.

- The bodice hem edge is at about 1.5× rest length after the fit, which is part of the reported stretch.
- The collar panels and the bodice neck row carry high fitted stretch, inherited from the blouse neckline shaping.
- The bodice rises about 4.1 cm on this body, and the hem with it.
- Validated on one body, the SMPL neutral. No other sizes were run.
- Only the A-pose fit was tested. The fabric values are estimates (`FABRIC_MATERIAL_PRESETS.md`), and the fit is not compared with any real garment.
