# Denim Shorts: Pattern and Fitting

Denim shorts built independently from the jeans: their own `TrouserStyle::shorts()` with their own length, ease and
leg-opening rule. They share only the generic five-panel trouser construction (`TrouserPatternGenerator`), the same
way the two tees share the sewing pipeline. This is a simplified block from body measurements, not a professionally
validated pattern.

Code:
- `cpp/fitting/TrouserGarments.h` (`TrouserStyle::shorts`).
- Tests: `test_trouser_garments`, `test_shorts_motion_cloth`.
- Desktop: "Denim shorts", or `--garment shorts`.

![Denim shorts fitted, front](images/shorts_fitted_front.png)

## Construction
Same topology as the jeans (see JEANS_PATTERN_AND_FITTING.md):
- Four leg panels plus a waistband; 13 seams.
- CB raise, crotch curves, and a constant 8 cm back-leg offset, so the inseams are identical in shape and length (tested to < 1 mm).
- All panels counter-clockwise.

The leg is defined differently:
- **Inseam length:** 15 cm below the crotch point (hem at y ≈ 0.61, mid-thigh).
- **Leg width:** thigh girth × (1 + 20%) + collision allowance, widening linearly to the flared opening = leg girth at the hem × (1 + 24%) + allowance. No knee or straight-leg rule.
- **Hip:** ease 8% (jeans 6%); waist ease 4%, as the jeans.

| Quantity | Body | Pattern |
|---|---|---|
| Waist | 0.950 m | 1.038 m |
| Hip | 1.032 m | 1.169 m |
| Thigh (2 cm below crotch) | 0.643 m | 0.810 m |
| Hem opening | – | 0.655 m |
| Rise / length | – | 0.236 m / 0.386 m |
| Crotch extension | – | front 10.3 cm, back 14.8 cm |

## Fitting and settings
Same as the jeans:
- trouser fitting pose (hips abducted 0.25 rad);
- waistband bound at the start of the fit;
- under-crotch march direction set downward;
- denim preset (estimated), slip damping 0.1, one post-collision seam pass.

Fit (`test_trouser_garments`):
- 1172 particles (51 attached), 420 steps.
- Max seam gap 0.14 mm; stretch p95 8.6%; 0 particles inside the body.

Render-only details (same spec as the jeans: hems, inseams, seat seam, waistband, fly, pockets, rivets, loops, button):
2318 anchors, 0 missed.

## Motion results (Accurate, every frame; MULTI_GARMENT_VALIDATION.md)
Within all limits in 9 of 11 clips. Seam gap ≤ 0.51 mm and penetration depth ≤ 7.7 mm in every clip; no non-finite
values. Known limitations (each waives only the metric named):

| Clip | Exceeds | Value | Limit |
|---|---|---|---|
| Dance mandiya | stretch p95 | 26.0% at 1.58 s (seat) | 20% |
| Spin | penetrating fraction | 28/1121 = 2.5% at 0.70 s (end of the crossfade from the fitting pose) | 2% (depth 7.7 mm vs 15 mm stays gated) |

Interactive (4 substeps): 6 of 11 within limits (reported, not gated); seams ≤ 1.4 mm in all clips.

## Limitations
- Hem is a straight cut with render-only double topstitching; no rolled cuff.
- Same body-specific sizing caveats as the jeans.
