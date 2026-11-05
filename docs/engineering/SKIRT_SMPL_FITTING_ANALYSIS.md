# Skirt Fitting with SMPL Pose Correctives: Analysis and Reconstruction

## Problem
With SMPL pose correctives on, the original A-line skirt (`BasicSkirtPatternGenerator` via `AvatarGarments::skirt`)
exceeded the 20% stretch-p95 limit in deep poses (previous report: Dance step 21.0%, Mandiya 23.8%).

## Diagnosis (measured, probes in the session scratchpad: skirtdiag.cpp, girth.cpp)
1. **When and where.** In both failing clips the stretch jumps at t = 0.58-0.62 s (p95 0.11 -> 0.23 within 2
   frames), when the clip leaves its idle padding and the knees spread. The edges above 20% stretch sit 30-55 cm below
   the waist (towards the hem), not at the hips: Mandiya frame 35, 269 of 3426 edges, of which 253 are >= 25 cm below
   the waist.
2. **Required girth.** For each depth d below the waistband (moving with the pelvis), the convex-hull perimeter (xz)
   of the body section (pelvis, waist, thighs, shins) in a 2 cm band, maximised over every frame (30 Hz) of each clip.
   A closed skirt cross-section enclosing the legs cannot be shorter than this hull, so it is a geometric lower bound
   for a skirt hanging vertically (a skirt that flares outward reaches a given depth at a smaller slant distance, so the
   bound is conservative).

   | depth below waistband | bind pose | max over 11 clips, correctives on | (off) | old skirt girth |
   |---|---|---|---|---|
   | 0.00 m | 0.926 | 1.022 (Jump) | 0.944 | **0.894** |
   | 0.10 m | 1.016 | 1.542 (Mandiya) | 1.333 | **0.974** |
   | 0.15 m | 1.029 | 1.806 (Mandiya) | 1.683 | 1.014 |
   | 0.25 m | 0.980 | 2.023 (Mandiya) | 1.897 | 1.094 |
   | 0.40 m | 0.835 | 1.889 (Mandiya) | 1.785 | 1.214 |
   | 0.55 m | 0.745 | 1.544 (Dance turn) | 1.449 | 1.334 |

   Dance step, Mandiya and Dance turn need 1.5-2.0 m of girth 10-40 cm below the waist; the other eight clips need at
   most 1.29 m.
3. **Root causes.**
   - *Waist sized from a width, not a girth*: `waistWidth = 2 (hipHalfWidth + 3 cm)` gives a 0.894 m waist for a
     0.926 m body section; the skirt was 3.5% too small at the waist and 4% too small 10 cm lower **in the bind pose**
     (same defect class as the earlier tee bodice).
   - *Flat trapezoid panels cannot provide the girth wide stances need*: at 25 cm depth the old skirt has 1.09 m
     against a requirement of up to 2.02 m. Pose correctives raise the requirement by 5-15% (thigh/hip volume), which
     is why the skirt crossed the limit when they were enabled.
   - Not the cause: rest-pose selection (fitting in the bind pose passes), seam construction (side seams pair 1:1),
     cloth initialisation (fit stretch p95 3%), solver.

## Reconstruction (`cpp/pattern/CircleSkirtPatternGenerator.h`, `AvatarGarments::circleSkirt`)
Circle-cut skirt, two panels (front/back annular sectors), two side seams, waistband edge bound to the body during
fitting (unchanged mechanism). For a sweep s (fraction of a full circle): waist radius r = W / (2 pi s); girth at
slant d = W + 2 pi s d. Waist W = measured waistband girth x 1.05 (5% ease; `BodyLandmarks::waistGirth`, new).
Arrangement: a cone around the measured waist ellipse, isometric to the pattern around the girth
(x = (ax + s d) sin theta, z = cz + (az + s d) cos theta, y = waistBandY - d sqrt(1 - s^2)).

Sweep chosen by measurement (Accurate, correctives on, overlap-aware collider, all metrics every frame):

| sweep | particles | Dance step p95 | Mandiya p95 | Dance turn p95 | step (3 runs in parallel) |
|---|---|---|---|---|---|
| 0.35 | 1708 | 11.2% | 13.1% | 9.9% | 122 ms |
| **0.50 (half circle)** | 1988 | 6.4% | 11.4% | 7.7% | 147-161 ms |
| 0.75 | 2436 | 10.9% | 12.1% | 13.0% | 174-204 ms |
| 1.00 (full circle) | 2902 | 10.2% | 10.3% | 10.8% | 201-239 ms |

More flare does not reduce stretch beyond the half circle (more mass, more self-contact). The half circle is a
standard cut, passes with the largest margin among the cheaper options, and is the shipped revised skirt; 0.35 also
passed the three hard clips and is recorded as the smallest tested passing cut.

## Results (half circle, production configuration, probe runs)
Fit: 420 steps, seam gap 0.00 mm, 0 / 1940 free particles inside, stretch p95 3.2%, 48 waistband attachments.
All 11 clips at Accurate within limits: stretch p95 1.8-11.4%, seam gap <= 2.1 mm, inside <= 9 particles, depth
<= 7.9 mm. The gated test is `test_revised_skirt_motion_cloth` (FULL_REGRESSION_STATUS.md has the run); the old
A-line skirt is kept unchanged as the regression reference (`test_zdecn_motion_cloth`, plain LBS body) and reported
in the new test under the production configuration.

## Limitations
No waistband piece, darts or seam allowance; length fixed at 0.55 m; the waistband is bound to the body rather than
modelled as elastic. The half-circle skirt has more fabric than the A-line (1988 vs 1216 particles).
