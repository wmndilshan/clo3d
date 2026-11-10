# Footwear: collision integration

How footwear meets the avatar, the ground, socks and garments, what is enforced and what is only measured, and the measured results. Logs:
`build-footwear/logs/m2/LastTest_final_full.log` (final full suite) and `interaction_tables_final.md`.

## Relationships

| Pair | Enforced by | Measured by |
|---|---|---|
| avatar ↔ footwear | Construction: shell built at clearances from the measured foot, skinned with it (rigid rear/fore segments, skin transfer near the collar and straps, pose correctives) | `test_footwear_geometry`, `_heels`, `_roman`, `_motion`: shell in leg, foot through footbed, foot outside shell |
| shoe ↔ ground | Construction: lowest sole point on the ground plane in the build pose; heel bevel and toe spring | `ground_excess`, `tip_pen`, `outsole_pen` per frame |
| sock ↔ avatar | Body collider (cloth), `SockRetention` (anchor per particle, bounded radius) | `test_sock_motion`: inside fraction, depth, slip, skin distance, protrusion |
| sock ↔ shoe | `FootwearClothContact`: footbed projection; particles inside the shell at fit are kept inside it (winding number at fit, closest-point projection after) | `test_footwear_interaction sock`: crossings, particles out of the shell, below the footbed |
| garment ↔ shoe | `FootwearClothContact` outer projection, **closed shoes only**; none for open products (see below) | `test_footwear_interaction garment`: crossings, particles inside the outer surface |
| garment ↔ sock | The sock's display surface as an extra outside surface near the feet (desktop) | Not measured by a test (untested) |
| straps ↔ avatar | Construction at 2.6 mm clearance (`dropPath`, section lift to 1.4 mm) | `test_footwear_roman` (min clearance), `test_footwear_motion` (strap gap, shell in leg) |
| straps ↔ straps | Construction: X layers 1.5 mm + thickness apart, rings and lacing laid over each other | `test_footwear_roman` (exact, bind), `test_footwear_motion` (exact, every 6th frame) |

## Geometric definitions

- **Crossing pairs**: triangle pairs, one from each surface, that intersect, by an exact separating-axis triangle–triangle test (`trianglesIntersect`).
  This is an intersection measure. The worst frame over a clip and its time are reported. **Cloth triangles crossing** counts the cloth triangles involved.
- **Displayed-surface pairs**: the same test against the sock as rendered (lifted 3 mm along its normal).
- **Particles out of the shell**: sock particles that were inside the closed shell at fit, by generalized winding number ≥ 0.25, and that are now outside
  it. Depth is the distance to the shell.
- **Below the footbed**: sock particles near the footwear whose closest footbed point has them on the underside, within 50 mm.
- **Garment particles inside the outer surface**: sign of the closest point on the footwear's outer surface. This is a point-in-solid **estimate**, not a
  crossing. For open products the outer surface is empty (no contact, below), so this reads 0 for them and is **not a measurement** there. Use
  crossing pairs.
- **Shell in leg**: shell and strap vertices on the inside of the live leg surface (closest-point sign), with depth.
- **Ground excess**: sole penetration below the footwear ground beyond the bare foot's own penetration below y = 0 in the same frame.
- Proximity is never reported as intersection. The only proximity measures are strap gap and skin distance, and they are named as such.

## Garment contact: closed shoes only (decision from measurement)

Jeans over the sandal in Walk, three configurations:

| Footwear contact | Crossing pairs | Particles inside outer | Strain p95 |
|---|---|---|---|
| whole product as the outer surface (first version) | 10254 | 503 | 1.39 |
| sole solid only | 1455 | 2 | 0.81 |
| none | 22 | 27 | 0.178 |

A strap is a thin tube on the skin. Cloth between it and the foot finds the strap's inner face as its closest surface and was pushed toward the foot,
against the body collider. With the sole alone, the hem was pushed up the sole's side and over the straps. On a closed shoe, contact helps: jeans over the
school shoe in Walk give 116 crossing pairs and 1 particle inside with contact, against 357 and 8 without, at the same strain (0.178). So
`FootwearContactSurfaces::isOuter` keeps contact for closed shoes and uses none for open products. This changes no global collision behaviour: the hook
exists only when footwear is installed, and `test_footwear_contact` shows the solver is unchanged without it.

## Results, final run (11 clips each, Accurate, 8 substeps)

| Case | Crossing pairs, worst frame (clip, t) | Cloth triangles | Displayed-surface pairs | Out of shell / depth mm | Below footbed / depth mm | Inside outer / depth mm | Stretch p95 worst | Clips with 0 crossings |
|---|---|---|---|---|---|---|---|---|
| shorts over sneaker | 0 | 0 | — | — | — | 0 / 0 | 0.260 | 11/11 |
| skirt over school shoe | 8 (Spin, 1.28 s) | 1 | — | — | — | 1 / 3.10 | 0.137 | 10/11 |
| jeans over school shoe | 138 (Spin, 2.08 s) | 24 | — | — | — | 4 / 58.55 | 0.335 | 0/11 |
| jeans over sandal | 76 (Spin, 1.08 s) | 10 | — | — | — | not measured (open) | 0.335 | 9/11 |
| ankle sock in school shoe | 1099 (Dance turn, 1.95 s) | 268 | 2696 | 67 / 81.48 | 1 / 35.50 | — | 0.488 | 0/11 |
| crew sock in school shoe | 1172 (Dance turn, 1.97 s) | 292 | 2953 | 64 / 81.53 | 1 / 35.07 | — | 0.385 | 0/11 |
| ankle sock in casual shoe | 1092 (Dance turn, 1.98 s) | 300 | 3027 | 66 / 81.47 | 2 / 35.45 | — | 0.558 | 0/11 |
| crew sock in sneaker | 1157 (Dance turn, 1.97 s) | 275 | 2866 | 64 / 81.57 | 2 / 35.00 | — | 0.319 | 0/11 |
| ankle sock in sandal | 1274 (Toe stand, 1.22 s) | 291 | 2458 | 0 / 0 | 4 / 33.32 | — | 0.282 | 0/11 |
| crew sock in gladiator | 1489 (Toe stand, 1.05 s) | 325 | 3403 | 0 / 0 | 1 / 32.71 | — | 0.225 | 0/11 |

These tests gate only finiteness: they measure, and no interaction limit was declared before the runs. Classification is therefore by judgement against
the footwear and sock limits, stated here:

- **Shorts over sneaker: clean.** **Skirt over school shoe: one clip with 8 crossing pairs.**
- **Jeans over shoes: known failure.** Up to 138 crossing pairs on the school shoe and 76 on the sandal; 4 jeans particles inside the school shoe's outer
  surface up to 58.6 mm (by the estimate above).
- **Socks inside footwear: known failure, not fixed.** About 1,100–1,500 crossing pairs in every clip, already at the first frame. Per region (school shoe,
  ankle sock, Walk, first frame), 958 of 993 pairs are with the **collar** binding and 30 with the toe cap. 64–67 sock particles leave closed shells, up to
  81 mm. Stretch p95 is 0.23–0.56, against 0.165–0.190 for the same socks without shoes. Tried: clearing the collar binding from the sock layer (an extra
  sock allowance of clearance + 1.5 mm). The counts did not change (475 / 483 collar pairs per foot before and after), so it was reverted. The likely cause,
  not isolated, is that the sock floats well off the skin (skin distance p95 15–18 mm) and crosses the collar roll from outside, above the shell, where the
  containment contact does not act.

## Untested combinations

Garment ↔ sock (no test); jeans or skirt with socks and shoes together; trousers with heels; garments with Roman calf sandals; Interactive mode for every
interaction case. Saree and school uniform with footwear exist only in the integration copy: results are in FOOTWEAR_FINAL_VALIDATION.md §Integration.

## Diagnostics

`FOOTWEAR_INTERACTION_REGIONS=1 test_footwear_interaction sock …` prints crossing pairs per footwear region (first frame, or every frame with `all`).
`FOOTWEAR_MOTION_CLIP=<clip>` and `FOOTWEAR_MOTION_TRACE=1` restrict `test_footwear_motion` to one clip and trace the first frames.
