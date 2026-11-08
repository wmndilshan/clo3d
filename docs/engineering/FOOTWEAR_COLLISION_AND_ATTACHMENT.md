# Footwear Collision and Attachment

> **Superseded in part (2026-11-08).** New since this was written: exact cloth-to-footwear contact for garments and socks (`FootwearContact.h`), and the posed-foot attachment for heels (inverse-skinning store, joint overlay). See FOOTWEAR_COLLISION_INTEGRATION.md.

No global body-collision behaviour, threshold or solver default changes for footwear. Everything footwear-specific is isolated in `cpp/footwear/`.

## 1. Rigid and hybrid attachment

Every vertex carries LBS influences and is evaluated from the current pose, so footwear is a pure function of the pose: deterministic, with nothing accumulating between frames (tested).

| Mode | Regions | Influences |
|---|---|---|
| Segmented | Outsole, midsole, footbed, shell, toe post | Ankle and Foot joints only, by a profile along the foot |
| Blend to skin | Upper near the collar | Segmented low, skin transfer high |
| Skin transfer | Straps, collar, tongue | The avatar's weights at the closest leg surface point |

### Why the sole is not one rigid plate

Measured, in the order it was found:

1. SMPL's own Ankle-to-Foot blend runs over about 20 cm, nearly the whole foot.
2. A plate on the Ankle joint is crossed whenever the ball joint turns (up to 60°).
3. So the sole has a rigid heel seat (to 59 mm) and a rigid toe segment (from 228 mm) with the skin's own profile between them, clamped at shares of 0.03 and 0.93. Distances within each segment are preserved exactly (tested).

### Pose correctives on worn surfaces

Changing that flex zone did not change the worst foot-through-sole depth at all, which ruled it out. The worst vertices were on the heel pad, 97 % Ankle-weighted: **SMPL's pose blend shapes** move the heel pad down about 10 mm when the ball joint bends, and raise the toes.

So worn surfaces (footbed, upper, toe cap, heel counter, collar, tongue, straps, details) carry the same corrective displacement, interpolated from the closest body triangle. The outsole and midsole do not, so the sole's bottom and outline stay rigid and the foot presses into the footbed. Effect across all six products and 11 clips:

| Metric | Worst before | Worst after | Limit |
|---|---|---|---|
| Foot through footbed | 11.79 mm | 1.91 mm | 6 mm |
| Foot outside closed shell | 9.31 mm | 0.55 mm | 6 mm |
| Shell or strap under the leg | 13.80 mm | 6.07 mm | 12 mm |
| Attachment displacement | 20.86 mm | 14.94 mm | 20 mm |

## 2. Socks

**Collision:** the existing `DeformableBodyCollider` with its own instance, at an offset of 1.5 mm (about a sock's thickness). The 3 mm tried first raised stretch p95 from 0.074 to 0.23 (measured at 1 mm and 3 mm, other settings equal).

**Retention (`SockRetention`):** particle-against-body collision alone cannot hold a closed sock on a foot. Measured on Walk without it: toes pierce the cloth between particles and the whole foot leaves the sock within a second (slip 437 mm). The toes are a thin wedge, and a particle crossing their medial axis is projected out of the wrong side.

A knit in tension barely slips, so each free particle keeps an anchor on the skin it was fitted over:

- It must stay on the outer side of its anchor's surface.
- It must stay within a slip radius: 8 mm on the foot and cuff band, up to 16 mm up the leg.
- Inside that radius it is free cloth.

**This bounds slip by design**, so the slip metric checks the mechanism rather than proving a result. It is estimated, not derived from material data. Mean offset change of 1–8 mm during motion shows the sock is not a skinned surface (`mean_free_mm`, gated above 0.5 mm). It installs through the solver's existing substep hook and changes no solver code.

**Cuff:** the top edge is bound to the body surface with the existing band mechanism (framed), like a waistband. Everything below it is free.

**Ground:** `floorCollision` is off for socks because the sock's sole is under the foot. The floor is lowered by the sock's offset.

## 3. Measures (`FootwearCollision.h`, read-only)

| Measure | Method |
|---|---|
| Shell or strap in the leg | Closest leg surface, signed by interpolated normal |
| Foot through sole | Foot vertices against the footbed, with depth compared to sole thickness |
| Foot outside closed shell | Sign as a candidate, confirmed by the **generalized winding number** over shell and footbed. The sign alone misreads vertices under the open collar |
| Ground excess | How much further the sole goes below the footwear's ground than the bare foot goes below y = 0 |
| Attachment displacement | Change of the distance from sampled footwear points to their nearest foot vertices |

`test_footwear_collision` checks these against constructed failures: a sunk foot (6.59 mm found for an 8 mm shift), a sunk upper, a foot pushed through the toe cap. Winding number: 0.985 inside, −0.001 outside.

## 4. Not modelled

- **Toe post:** passes through the toe relief by up to 13.8 mm, because the template has no toe gap. Exempt from the shell measure and reported separately.
- **Sock and shoe:** do not collide. The shoe's interior clearance includes the sock's offset. Under motion this has been seen to work in captures and the smoke test, but it has no per-frame measure.
- **Garments and footwear:** do not collide. A trouser hem can pass through a shoe.
- **Left and right footwear:** no mutual collision. Skinned feet that cross would intersect.
- **Ground reaction:** the ground does not move anything. Sole contact is measured, not enforced; no IK.
