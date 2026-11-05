# Jeans: Pattern and Fitting

Full-length, regular-fit jeans sized from the SMPL body, built with the same pipeline as every other garment:
pattern → panels → sewing → 3D placement → fit → XPBD simulation → rendering. This is a simplified block derived from
body measurements. It is not a professionally graded or validated pattern; no pattern maker has reviewed it.

Code:
- `cpp/pattern/TrouserPatternGenerator.h`: the block.
- `cpp/fitting/TrouserGarments.h`: `TrouserStyle::jeans()`, sizing, placement and details.
- Tests: `test_trouser_garments`, `test_jeans_motion_cloth`.
- Desktop: Garment tab → "Jeans", or `--garment jeans`.

![Jeans fitted, front](images/jeans_fitted_front.png)
![Jeans close-up: fly, button, scoop pocket, rivet, loops, twill shading](images/jeans_closeup_front.png)

## Construction (simulated)
Five panels: front left, front right, back left, back right, waistband. Thirteen seams:

| Seam | Panels |
|---|---|
| Centre front (upper) + front crotch | FL ↔ FR |
| Centre back (upper) + back crotch | BL ↔ BR |
| Inseams (2) | front ↔ back, each leg |
| Outseams (2) | front ↔ back, each leg |
| Waist (4) | each leg panel ↔ its quarter of the waistband |
| Waistband ends | at centre front (the fly closure) |

Hems are free edges.

Each leg panel, in its own frame:
- The outseam is the straight line x = 0, from the waist (y = 0) to the hem.
- The inner boundary follows the measured width profile: waist edge, centre seam (polyline), crotch curve (cubic Bezier, vertical where it leaves the centre seam, horizontal at the crotch point), inseam (polyline), hem.
- Back panels rise 4 cm at centre back (sloped waist edge); the waistband follows the slope.
- Right panels are mirror images. All panels are counter-clockwise (tested).

Seam-length compatibility holds by construction, and the test checks every pair to < 1 mm with equal sample counts:
- Outseams are equal straight lines.
- Centre seams and crotch curves are mirror pairs.
- Front and back inseams have identical shapes: back leg width = front leg width + a constant 8 cm. A varying offset made the inseams differ by 2.4 cm, so it was rejected.
- The waistband's lower segments equal the four waist edges.

## Sizing from the body (`BodyLandmarks`)
Pattern girth at depth d below the waist = body girth × (1 + wearing ease) + collision allowance.

The **collision allowance** is 2π × 8 mm = 5.0 cm. The cloth rests one collision thickness (8 mm) off the skin, which adds 5 cm to every girth it wraps. Without the allowance the thigh had 1% effective ease, and bent knees overstretched.

| Quantity | Body | Pattern | Rule |
|---|---|---|---|
| Waist (y = waistband − 2 cm) | 0.950 m | 1.038 m | +4% + allowance |
| Hip / seat | 1.032 m | 1.149 m | +6% + allowance, held below the fullest girth |
| Thigh (2 cm below crotch) | 0.643 m | 0.748 m | +16% + allowance |
| Knee | 0.361 m | 0.52 m | at least 0.52 m (0.47 m of real cloth) |
| Opening | – | 0.46 m | straight leg below the knee (0.41 m real) |
| Rise (waist to crotch point) | – | 0.236 m | body rise + 4.5 cm |
| Crotch length (front + back rise) | 0.599 m (fitting pose) | 0.629 m | |
| Crotch extension | – | front 6.2 cm, back 10.8 cm | |
| Length (outseam) | – | 0.887 m | hem 11 cm above the floor |

- **Measurements:** girths come from convex-hull perimeters of exact mesh-plane sections. The fabric bridges concavities, so the hull is the right measure.
- **Body crotch length:** measured on the midline section in the fitting pose, convex.
- **Front/back split:** front 47% / back 53% at the trunk.

Two changes to the block were driven by measurement:
1. **Back rise and back extension.** The first version had a 0.532 m crotch length. Its back rise was 0.258 m, short against both the body and typical jeans, which stretched the CB/CF region by 35–43% in the fit. The CB raise, a larger back extension and the lower crotch point brought it to 0.629 m.
2. **Knee and opening.** At a 0.47 m knee, Jump and Squat exceeded the stretch limit at the bent knee. A 0.52 m knee (still regular fit once the allowance is removed) brought Jump to 19.5%.

## Fitting
- **Fitting pose: `MotionController::kTrouserFitClip`.** Both hips are abducted 0.25 rad (14°); the arms stay as in the bind pose. In the bind pose the inner thighs touch from the crotch to about 12 cm below it. Measured midline clearance:

  | Pose | y 0.78 | y 0.74 | y 0.70 |
  |---|---|---|---|
  | Bind | −0.3 mm | −0.6 mm | 2.8 mm |
  | 0.15 rad abduction | 2.0 mm | 12.1 mm | 20.8 mm |
  | 0.25 rad abduction | 3.8 mm | 19.2 mm | 32.1 mm |

  0.25 rad clears the 16 mm setup threshold (two cloth thicknesses) below y ≈ 0.75. The motion runs crossfade from this pose into each clip (0.5 s), as the tee does from the A-pose.
- **Placement.**
  - Trunk region: a superellipse (exponent 2.5) through the measured section extents plus 2 cm, parameterised by arc length. An angle parameterisation stretched the waistband 90% at CF/CB.
  - Leg region: an ellipse around the measured leg centre with the pattern girth as its perimeter. The front panel covers the arc fraction w_front / C, so the placement is isometric.
  - Crotch zone: wraps under along an outward-bulged arc rather than a chord through the body.
  - Leg-region points are rotated about the hip joint into the fitting pose, with a weight blending from the hip joint down to 4 cm below the crotch.
- **Initial-penetration direction.** Setup marches vertices within two cloth thicknesses of the body along `placedMesh.normals`. Under the crotch (|x| < 2 cm) the trouser factory sets that direction straight down. The garment normal there points across the midline, and marching along it carried vertices through the other thigh (crotch seams then started 430 mm apart). Data-only change; no shared code changed.
- **Waistband bound at the start** (`FitSettings::bindBandAtStart`, opt-in). Bound only after sewing (the skirt's behaviour), the loose waistband slid about 22 cm onto the hips during sewing.

Fit result (`test_trouser_garments`):
- 2128 particles (51 attached at the waistband top), 420 steps.
- Max seam gap 0.14 mm; stretch p95 8.7%; 0 particles inside the body.
- Waistband stays at y 1.048; mean hem at y 0.113.

## Simulation settings (per garment, not solver defaults)
- **Fabric:** the denim preset (estimated, `FABRIC_MATERIAL_PRESETS.md`).
- **Post-collision seam pass:** one, as both tees. It closes the inseam where the thighs pinch it: Walk inseam gap 20.8 → 0.0 mm, Spin 25.4 → 0.0 mm.
- **Slip damping (`friction`):** 0.1. This is the fraction of tangential slip removed per substep, not a Coulomb coefficient. At 0.4 a tight leg tube cannot slide over the skinned surface and stretches with it.

  | Friction | Walk stretch p95 | Spin stretch p95 |
  |---|---|---|
  | 0.4 | 22.9% | 30.0% |
  | 0.2 | 21.5% | 26.8% |
  | 0.1 | 19.7% | 23.7% |
  | 0.0 | 19.1% | 22.3% |

## Motion results (Accurate, 8 substeps; all metrics every frame; MULTI_GARMENT_VALIDATION.md)
Within all limits in 6 of 11 clips: Walk, Jump, Moonwalk, Pop hits, Pose point, Toe stand.
- Seam gap ≤ 0.73 mm in every clip.
- Penetration depth ≤ 7.9 mm (limit 15 mm), penetrating fraction ≤ 1% (limit 2%).
- No non-finite values.

The remaining clips exceed **only** the 20% stretch-p95 limit. They are recorded as known limitations; seam and penetration limits stay gated:

| Clip | Stretch p95 | Worst frame | Pose at worst frame |
|---|---|---|---|
| Squat | 20.6% | 1.48 s | thighs ~54° from vertical |
| Spin | 20.8% | 0.90 s | |
| Dance step | 33.3% | 3.58 s | wide deep plié: knees 0.57 m apart, thighs 52° |
| Dance mandiya | 33.5% | 3.58 s | knees 0.62 m apart, thighs 57° |
| Dance turn | 31.6% | 3.08 s | |

- **Where the dance stretch sits:** the front of the bent knee and the shin, plus the inner thigh and seat.
- **What was tried:** none of these moved it materially (Dance mandiya 33.1–36.8%):
  - wider knee (0.47 → 0.52 m) and opening (0.42 → 0.50 m);
  - more thigh/hip ease (16–20%, 8–10%);
  - lower or higher hem (0.11–0.16 m);
  - friction 0.05–0.4.
- **Interpretation:** a full-length woven trouser cannot provide that much front-of-knee length in a deep plié without stretch (real denim would strain or ride up).
- **Interactive (4 substeps):** 2 of 11 within limits (reported, not gated). Stretch is higher at 4 substeps; seams ≤ 0.7 mm and penetration within limits in all 11.

## Render-only details (`GarmentDetails`, not simulated)
- Seam lines on all 13 seams.
- Topstitching (gold thread, dashed):
  - hems: double row at 10 / 16 mm;
  - back-panel inseams: double row at 6 / 12 mm (flat-felled look);
  - seat seam: double row;
  - waistband: top, bottom and segments.
- J-stitched fly, 3.5 cm from CF.
- Scoop front pockets, double stitched, with two rivets each.
- Pentagonal back patch pockets (outline plus double topstitch).
- Seven belt loops; waistband button.

All points are anchored in the flat rest mesh by barycentric coordinates (2590 anchors, 0 missed) and follow the simulated cloth. They have no mass, constraints or collision, and the particle count is unchanged (tested).

## Limitations
- **Dance clips:** stretch exceeds the limit as above.
- **Rise and crotch:** no fly overlap or zip geometry in the simulated topology (the fly is a render-only stitch line). No yoke, darts or pocket bags.
- **Pattern scope:** sizing is from this one SMPL body. The rules (ease, allowance, offsets) are documented but not graded across sizes.
