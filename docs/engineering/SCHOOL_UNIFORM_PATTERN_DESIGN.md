# School Uniform Pattern Design

Code: `cpp/pattern/SchoolUniformPatternGenerator.h` (pattern), `cpp/fitting/SchoolUniformGarments.h` (sizing, arrangement, sewing, materials). Tests: `test_school_uniform_pattern`, `test_school_uniform_tie`.

This is a Sri Lankan-*style* school frock built from body measurements. It is a simplified block, not a professionally graded or validated pattern, and not an official uniform specification. School uniforms differ between schools; colours and the tie are configuration, not fixed claims.

## Construction

The frock is one garment: bodice, gathered skirt, stand collar and an optional tie, all on one sewn mesh. The bodice is the existing women's blouse block (`BlousePatternGenerator`: front left, front right, back, two set-in sleeves, front opening), with the hem moved to the waist seam. Unlike the blouse, the front opening is closed by default.

| # | Panel | Pattern shape |
|---|---|---|
| 0, 1 | Front Left / Front Right | blouse fronts, hem = waist seam |
| 2 | Back | blouse back, hem = waist seam |
| 3, 4 | Left / Right Sleeve | set-in short sleeve (cap, underarm seam, hem) |
| 5, 6 | Skirt Front Left / Right | rectangle, width = gather × bodice half-front hem |
| 7 | Skirt Back | rectangle, width = gather × bodice back hem |
| 8 | Collar Back | band, length = back neckline arc length, height `collarHeight` |
| 9, 10 | Collar Front Left / Right | band, length = front neckline arc length |
| 11 | Tie (optional) | one closed outline: knot, flare, blade, pointed tip |

| Seams | Edges |
|---|---|
| 0-9 | blouse: shoulders, sides, armscyes (cap front / back), sleeve underarms |
| 10 | front placket: sewn from the top button down, open above it (the collar's V). `closedPlacket = false`: sewn at the button positions only |
| 11-13 | waist: bodice hem (FL, FR, back) to skirt waist, gathered |
| 14, 15 | skirt side seams |
| 16 | skirt centre front (the skirt is closed below the placket) |
| 17-19 | collar to neckline (back, front left, front right) |
| 20, 21 | collar back to collar fronts at the shoulders |

Pattern coordinates: y is height in metres (pattern y = world height at placement), and +x is the wearer's left. The front-right panels are the left ones mirrored with reversed traversal, so a front-right edge runs in the opposite direction. The collar front-right placement uses the reversed neckline parameter (`t = -x / l`). Before that fix the front-right collar seam was measured open by 24 mm after placement.

## Parameters

From the body (`SchoolUniformGarments::parameters`), checked by `test_school_uniform_fitting`:

- Chest (armpit width): chest circumference × (1 + chest ease 0.10) plus the collision allowance 2π × 8 mm.
- Bodice hem (the waist seam): natural waist height + waist offset (default −1 cm). Hem girth = natural waist girth × (1 + waist ease 0.08) + allowance.
- Skirt length (default 0 = automatic): from the waist seam to 5 cm below the knee joint.
- Sleeve: blouse sleeve width with sleeve ease 0.35, length 9 cm (short sleeve).
- Neckline: half width 7.5 cm, front depth 7.5 cm. Shoulder width: blouse shoulder plus a delta (default 0).
- Collar height 3.2 cm. Buttons: 5, from 2 cm below the front neck to 5 cm above the waist seam.
- Tie placed angle: default 0 (`SCHOOL_UNIFORM_TIE_IMPLEMENTATION.md`).
- Tie: length 32 cm (the tip ends near the fitted waist seam; see `SCHOOL_UNIFORM_MOTION_VALIDATION.md`), blade width 7.5 cm, knot width 3.8 cm, knot length 4.5 cm.

All are fields of `SchoolUniformConfig`, and the desktop exposes them (Garment tab).

## Gathering

Each skirt waist edge is `gather` times as long as the bodice hem edge it is sewn to (default 2.0). No seam is rescaled. `SewnGarmentBuilder` samples both edges of a seam with the same number of points (the larger edge's count), so pairing by curve parameter maps the long edge uniformly onto the short one: an even gathering distribution.

Measured (`test_school_uniform_pattern`):

| gather | waist ratio front / back | waist pairs, front left | ratio per pair interval | bodice spacing between pairs |
|---|---|---|---|---|
| 1.0 | 1.0000 / 1.0000 | 13 | 1.000 | 20.5 mm |
| 1.6 | 1.6000 / 1.6000 | 20 | 1.600 | 12.9 mm |
| 2.0 | 2.0000 / 2.0000 | 25 | 2.000 | 10.2 mm |
| 2.6 | 2.6000 / 2.6000 | 32 | 2.600 | 7.9 mm |

Side seams and the centre front are matched exactly (ratio 1.0000). The collar matches the back neckline exactly, and the Bezier front neckline within 0.04% (0.9996).

**Every waist pair is sewn.** The bodice hem therefore puckers where it follows the gathered skirt row, as a gathered seam does. That is a known, measured property (hem edge about 1.5x its rest length after the fit), and two alternatives that avoided it were built, measured and rejected because they were worse (`SCHOOL_UNIFORM_FITTING.md`).

**Placed folds.** The skirt is placed with radial folds rather than as a flat cylinder. Near the waist, the skirt point is the bodice hem point at x / gather, and it blends over 6 cm onto the lower-body hanging column (`drape::BodyColumn`). The fold profile `D (1 − cos(2π s / λ)) / 2` has its depth D solved (`SchoolUniformGarments::foldDepth`) so that each fold's arc length equals the pattern width it carries. An earlier closed-form estimate gave folds with only about 1.4× arc length at a compression of 2, so the placed skirt started compressed. A fold carries `foldWave` = 16 cm of pattern, at least 4 mesh spacings. The folds are geometry, not shading; the fit and the solver move them.

## Tie

One panel with a single closed polyline outline:

- top edge at the knot (knot width);
- straight knot section (knot length);
- flare to the blade width over min(12 cm, 0.35 × length);
- straight blade;
- pointed tip at the full length.

It has no seams. It is placed in front of the bodice centre front, 1.2 cm off the front panel surface. Details in `SCHOOL_UNIFORM_TIE_IMPLEMENTATION.md`.

## Validation (`test_school_uniform_pattern`)

- 12 panels and 22 seams; every panel counter-clockwise (positive signed area).
- Boundary continuity: consecutive edge end and start points within 0.1 mm.
- No degenerate edge: shortest edge 32 mm.
- Gathering ratio exact at 1.0, 1.6, 2.0 and 2.6, constant over every interval between waist pairs, with every skirt waist vertex sewn.
- All 22 seams built with no warnings.
- An invalid seam (an edge id that does not exist) is reported as a warning and not built.
- Deterministic construction: two builds give identical vertices and indices.

## Limitations

- The bodice is the blouse block with its known neckline shaping. The collar panels and the bodice neck row carry the highest fitted stretch (see the fitting document).
- No darts, interfacing, separate placket band or pocket. The placket band and buttons are render-only details on the front panels: with the closed placket, the buttons fasten nothing.
- The tie is a single layer. The knot is a narrow attached section, not a tied knot of folded cloth.
