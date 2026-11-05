# Blouse: Pattern and Fitting

A women's blouse with set-in elbow-length sleeves, a buttoned front opening and waist shaping, sized from the SMPL
body. It is a simplified block from body measurements, not a professionally graded or validated pattern. The avatar
is the SMPL neutral body; the blouse block is not adapted to a bust (no bust darts or cup shaping).

Code:
- `cpp/pattern/BlousePatternGenerator.h`.
- `cpp/fitting/BlouseGarments.h`.
- Tests: `test_blouse_garment`, `test_blouse_motion_cloth`.
- Desktop: "Blouse", or `--garment blouse`.

![Blouse fitted (A-pose)](images/blouse_fitted_front.png)
![Blouse close-up: buttons, placket stitching](images/blouse_closeup_front.png)
![Blouse in Dance mandiya, Accurate](images/blouse_mandiya_accurate.png)

## Construction (simulated)
Five panels: front left, front right, back, left sleeve, right sleeve. Eleven seams:
- shoulders (2);
- sides (2);
- front armscye ↔ cap front, back armscye ↔ cap back (4);
- sleeve underarms (2);
- the front opening (1).

Details of the construction:
- **Sleeves and armscyes:** the set-in tee's construction (`SetInSleeveTeePatternGenerator::armscye`, `capHalf`, `solveCapHeight`, `makeSleeve`). The cap height is solved so that each cap half is 4% longer than its armscye (sleeve-cap ease; tested: 0.3000 vs 0.2888 m).
- **Waist shaping by pattern geometry, no darts.** Each side seam runs hem → natural waist → armpit through a smooth curve whose narrowest point is the measured natural-waist girth plus ease (tested: no side-seam point inside the waist half-width). Front and back side seams are the same curve, so they have equal length.
- **Front opening.** The front is split at centre front. The two "Front Edge" edges are paired by the builder; `BlouseGarments` then keeps only the sewing pair nearest each of six button heights (tested: 6 pairs). Between buttons the edges are free, so the front can gape, as a real buttoned front does. The edges abut: there is no simulated placket overlap.
- **Neckline:** front neckline 10 cm deep (the tee's neckline Bezier at blouse depth, split exactly at CF); back 2 cm. Neckline finishing is render-only topstitching (a facing look), not a simulated band.
- **Winding:** all panels counter-clockwise; every non-cap seam pair equal to < 1 mm (tested).

## Sizing
Pattern girth = body girth × (1 + ease) + collision allowance (2π × 8 mm = 5.0 cm, see the jeans doc). Split equally
between the back and the two front halves.

| Quantity | Body | Pattern (half-width) | Ease |
|---|---|---|---|
| Chest (`chestCircumference`) | 1.017 m | 0.292 m | 10% |
| Natural waist (trunk-profile minimum, y 1.107) | 0.862 m | 0.250 m | 10% |
| Hip at the hem (hip joint − 5 cm) | trunk profile | 0.289 m | 8% |

- **Sleeve:** width = upper-arm circumference × 1.35. Length is solved so that cap + underarm reach 2 cm past the elbow joint (reach 0.300 m vs shoulder–elbow 0.261 m).

## Fitting
- Arranged and fitted in the A-pose (`MotionController::kAPoseClip`), with the set-in tee's arrangement: curved planes for the bodice, cylinders around the arms for the sleeves.
- One post-collision seam pass, as the tees.
- Woven-blouse preset (estimated).

Fit: 1676 particles, 420 steps, max seam gap 0.02 mm, stretch p95 7.8%, 0 inside the body.

Front opening after the fit: the edges part by up to 27 mm (mean 11 mm) between buttons; the body shows through.
Nine buttons reduce this to 18 / 8 mm but raised Accurate Jump stretch p95 from 16.4% to 20.2%, over the limit. Six
buttons were kept so that every clip stays within limits. A real placket overlap would hide the gap; it is not
modelled.

## Motion results (MULTI_GARMENT_VALIDATION.md)
- **Accurate (8 substeps), gated:** 11 of 11 within all limits. Worst stretch p95 17.5% (Dance mandiya), worst seam gap 2.03 mm, max depth 7.99 mm, penetrating fraction ≤ 1.3%; no non-finite values.
- **Interactive (4 substeps), reported:** 7 of 11. Exceedances: Walk seam gap 16.7 mm, Toe stand seam gap 15.7 mm, Jump stretch 29.0%, Dance mandiya stretch 23.5%.

## Render-only details
- Seam lines.
- Hem (8 mm), sleeve-hem (10 mm) and neckline (6 mm) topstitching.
- Placket stitching at 3 and 22 mm from both front edges.
- Six pearl buttons on the right front (women's closure: right over left) at the sewn button heights.

Not simulated. 1163 anchors, 0 missed; `test_blouse_garment` requires 0 missed.

## Limitations
- No placket overlap, collar band, cuffs or darts.
- Gaping between buttons, as measured above.
- Interactive quality exceeds limits in 4 clips.
