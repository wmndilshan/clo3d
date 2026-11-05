# Saree Blouse: Pattern Design

A configurable, fitted, waist-length saree blouse built from real 2D pattern pieces and sewing relationships, fitted
and simulated on the SMPL avatar like every other garment.

It is a simplified block from body measurements. It is not a professionally graded or validated pattern, and the
avatar is the SMPL neutral body (no bust shaping beyond what darts and princess seams give).

Code:
- `cpp/pattern/SareeBlousePatternGenerator.h`: geometry.
- `cpp/fitting/SareeBlouseGarments.h`: sizing, placement, closure, details.
- `cpp/fitting/BodiceArrangement.h`: the A-pose arrangement and fastener filter, shared with the existing blouse (moved code, not copied; the existing blouse fit is bit-identical: gap 0.018 mm, p95 0.0781).
- Test: `test_saree_blouse`.
- Desktop: Outfit tab → Blouse, or `--garment saree_blouse --blouse-style N`.

![Saree blouse front](images/saree_blouse_front.png)
![Saree blouse back: hook closure, back darts, U back neckline](images/saree_blouse_back.png)

## Styles: different construction, not different colours
| Style | Panels | Seams | Construction |
|---|---|---|---|
| Classic short sleeve | front, back L, back R, 2 sleeves | 15 | front and back waist darts (real wedges sewn closed), short set-in sleeves |
| Elbow sleeve | same | 15 | sleeve reaches 1 cm past the elbow; sleeve ease 30% (vs 22%); hem narrowed to 88% at the elbow; reinforced (double-stitched) sleeve hem detail |
| Sleeveless | front, back L, back R | 9 | no sleeves; shoulder cut in 3.5 cm, armhole raised 2 cm; armhole edges are finished free edges (topstitched) |
| Princess seam | centre front, side front L/R, back L/R, 2 sleeves | 17 | curved armhole-to-hem princess seams replace the front darts; back darts; the sleeve cap front is split where the front armscye is split |

Shared building blocks: the set-in tee's armscye curve, sleeve cap and cap-height solver.

Every edge in every style is a real curve:
- armscye, cap and princess: Bezier / polyline;
- necklines: round or U Bezier, or V;
- darts: straight legs to an apex.

There are no rectangle placeholders.

## Closure
- **Back** (default): the back is split at centre back. The "Back Edge" seam is sewn only at the hook positions (5 by default; `BodiceArrangement::keepFastenerPairs`), so between hooks the opening can part as a real hook closure does.
- **Front:** the front is split instead.

Hooks are drawn as render-only metal discs on both edges (hook and eye) at the sewn heights.

## Parameters (`SareeBlouseConfig`, serialised in the outfit file)
| Parameter | Default |
|---|---|
| Fit type | Fitted / Regular / Relaxed: 6 / 10 / 15% chest and waist ease (overridable) |
| Shoulder width delta | 0 |
| Hem relative to the natural waist | −1 cm |
| Sleeve length (cap top to hem along the arm) | style default |
| Sleeve ease | 22% short, 30% elbow |
| Front neckline | Round 9 cm / U 13 cm / V 15 cm deep (overridable) |
| Back neckline | Round 5 cm / U 14 cm / Deep U 21 cm (overridable) |
| Closure | back / front |
| Hooks | 5 |

## Sizing from SMPL measurements (no single-width circumferences, no arbitrary scale factors)
- **Chest:** pattern half-width at the armpit = ¼ × (chest girth × (1 + ease) + collision allowance). The chest girth is `BodyLandmarks::chestCircumference`. The allowance is 2π × 8 mm: the cloth rests 8 mm off the skin.
- **Waist (the hem):** the same rule with the trunk-profile girth at the target hem height (convex-hull section).
- **Suppression:** half of the chest-to-waist half-width difference (2.1 cm per half on this body) is taken by each dart or princess seam at the hem; the side seam takes the rest.
- **Darts:**
  - front darts: 65% of the bodice height long;
  - back darts: 60%;
  - both at ⅓ of the half-width;
  - the princess seam meets the hem at 36% of the half-width.
- **Drape-length allowance (measured):** with the pattern hem at the target, every style's fitted hem rose 4.6–5.6 cm, the sleeveless style included. The fabric drapes over the convex chest and back, which needs more length than the straight pattern height. The pattern is therefore cut 5 cm longer, with widths from the target height; fitted hems then land within 3 mm of the target in all five tested configurations.

## Seam compatibility (tested)
- Dart legs and princess seams are mirror pairs about their centre lines: equal length.
- Shoulders, sides and opening edges: equal to < 1 mm.
- Every cap half (including the split princess caps) is exactly 4% longer than its armscye (sleeve-cap ease). The test counts 4 cap pairs (6 for princess), 4 dart pairs (2 for princess) and 2 princess pairs.
- All panels are counter-clockwise, with edges chained end to start.

## Fit on SMPL (A-pose, overlap-aware collider, `test_saree_blouse`)
| Style / closure | Particles | Seam gap | Stretch p95 | Inside body | Hem vs target |
|---|---|---|---|---|---|
| Classic, back | 1062 | 0.12 mm | 9.2% | 0 | +0.000 m |
| Classic, front (round / deep-U back) | 1065 | 0.14 mm | 8.9% | 0 | −0.000 m |
| Elbow, back (V neck) | 1092 | 0.03 mm | 8.2% | 0 | +0.000 m |
| Sleeveless, back | 711 | 0.00 mm | 6.3% | 0 | −0.003 m |
| Princess, back | 1091 | 0.12 mm | 9.1% | 0 | −0.001 m |

Hook pairs close to < 4 mm.

Also checked:
- shoulder placement (seams on the shoulders, cap tops at the shoulder joints by construction);
- sleeve orientation (cylinder placement around the A-pose upper arm);
- armpit (seam pass);
- neckline centre depths (to 0.1 mm in the pattern);
- render-only details: 0 missed anchors.

Motion stability is measured as part of the outfit (SAREE_OUTFIT_VALIDATION.md).

## Limitations
- No bust darts or cups: the avatar is the SMPL neutral body.
- No collar, piping, lining or padding.
- Hooks are render-only geometry; the closure is the sewn pairs.
- Sizing rules are documented but derived for one body; not graded.
