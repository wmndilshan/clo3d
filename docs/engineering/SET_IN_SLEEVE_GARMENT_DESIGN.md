# Set-In Sleeve Garment Design

## Pattern (`cpp/pattern/SetInSleeveTeePatternGenerator.h`)
Four panels built with the existing Garment / Panel / Edge / Seam architecture and meshed by `SewnGarmentBuilder`:

| Panel | Edges (CCW) |
|---|---|
| Front, Back bodice | hem, left side, left armscye, left shoulder, neckline, right shoulder, right armscye, right side |
| Left sleeve (right = mirror image) | sleeve hem, underarm B, cap front, cap back, underarm A |

Ten seams: shoulders (2), sides (2), front armscye <-> cap front (2), back armscye <-> cap back (2), sleeve underarm
A <-> B (2, same panel). The builder already supported same-panel seams and forces equal sample counts per seam.

Geometry from body measurements (`BodyLandmarks`, SMPL bind pose):

| Quantity | Rule | SMPL value |
|---|---|---|
| Bodice half width at armpit | chest girth x (1 + 12% ease) / 4; girth = convex-hull perimeter of the chest cross-section 12-22 cm below the shoulder joint | 0.285 m |
| Armhole depth | 18 cm below the shoulder joint | |
| Shoulder point | shoulder joint x + 3.5 cm; joint y + arm radius + 1.2 cm | (0.207, 1.451) |
| Armscye | cubic Bezier, scooped inward 2.5 cm | 0.284 m |
| Sleeve width (biceps line) | 2 pi x arm radius x 1.25 | 0.40 m |
| Cap height | solved by bisection so each cap half = armscye x (1 + 4% cap ease) | cap half 0.295 m |
| Sleeve underarm length / hem width | 0.14 m / 92% of sleeve width | |
| Hem | hip half width + 9 cm, 3 cm below the hip joints | |

Assumptions and limits: a simplified block, no seam allowance, darts, grading or measured fabric parameters; the
same outline for front and back except neck depth; not a production pattern.

Iterations driven by measurement:
- Bodice sized from torso half-width (0.178 m + ease) was ~13% below chest girth: tension dragged the underarm
  junction 4.5 cm up into the armpit crease and fit stretch p95 was 9-11%. Sizing from girth: p95 5.7%.
- Underarm junction stayed 16.4 mm open: traced to self-collision between non-adjacent members of the 4-panel
  junction (see TEE_JUMP_SEAM_FAILURE_ANALYSIS.md); fixed by sewn-cluster exclusion -> 0.78 mm (later 0.03 mm with
  the post-collision seam pass).
- Two hypotheses tested and rejected by measurement (and reverted): a deeper armhole and moving the sleeve 4 cm
  down the arm (no change); a thinner collision layer (no change).

## Fitting pose and arrangement (`AvatarGarments::setInSleeveTee`)
Fitted in a static A-pose (built-in clip "A-Pose (fit)", shoulders 45 deg down), the lowest tested arm angle with zero
arm/torso self-intersection. Bodice panels: curved planes in front of / behind the torso. Sleeves: each panel wrapped
on a cylinder around its upper-arm axis (radius max(arm radius + 2.5 cm, sleeve width / 2 pi)), cap top over the
shoulder, underarm seam under the arm; panel winding is chosen from an outward hint so normals face outward. Then
the standard fitting simulation: seams close with gravity off, gravity ramps in, overlap-aware collider.

## Construction checks (`test_garment_fitting`)
10 seams, 0 missing boundary segments, cap/armscye ratio 1.040 on all four armhole seams, other seams 1.000, mirrored
sleeves equal area, 15 of 1722 arranged vertices within 2 x thickness of the body, 132 sewing constraints, 4
junction self-collision exclusions.

## Desktop
Garment tab: "Set-in sleeve T-shirt (4 panels, 10 seams, A-pose fit)" (default), next to the grown-on tee, skirt and
legacy shell; selecting it holds the A-pose and fits; `--garment setin|tee|skirt|shell`. Screenshots (current
build): `images/smpl_setin_tee_apose_fit.png`, `images/smpl_setin_tee_mandiya.png` (Interactive, t = 2.5 s),
`images/smpl_setin_tee_moonwalk_accurate.png`.

## Known visual issues
- Small peaks at the shoulder points where shoulder seam and cap top meet.
- A build before the junction self-collision fix and the post-collision seam pass showed the shirt riding up and
  bunching in the Mandiya deep squat; the current build's Mandiya frame does not, but this was checked visually on
  single frames only, not measured.
