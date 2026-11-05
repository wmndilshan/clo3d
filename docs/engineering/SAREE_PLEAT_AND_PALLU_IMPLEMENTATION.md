# Saree Pleats, Waist Tuck and Pallu

All three are made of the saree's own cloth: no render-only geometry, and no separately simulated panel.

![Front pleats close-up](images/saree_pleats_closeup.png)
![Pallu over the shoulder](images/saree_pallu_closeup.png)

## Front pleats (Nivi, Custom)
**Geometry.**
- `count` pleats = 2 × count Z-fold segments, each of face width `width`.
- In the fabric, every segment is a stretch of u; the fold lines (`uB + k × width`) get extra grid columns at ±8 mm.
- When placed, segment k runs across the pleat block at the front centre: even segments toward the wearer's right, odd toward the left. The fabric therefore reverses direction at each fold.
- Layer index and fan shift grow continuously with u, so the stack builds outward with no jump at the folds:
  - **layer offset:** 3 mm per layer at the tuck rows (those are attached, so the spacing may be below 2r), growing to 9 mm (≥ 2 × the 4 mm self-collision radius) within 12 cm below the tuck;
  - **fan distribution:** each layer shifts sideways by `fanSpread` (16 mm) × layer × depth fraction, so the pleats fan open toward the hem in the `direction` chosen.
- **Test:** along a mid-height row of the placed cloth, x reverses 9 times for 5 pleats (≥ 2 × count − 1 required).
- **Physical meaning:** the pleat tops are part of the tuck (attached); below the tuck the pleats are free cloth, held only by their own continuity, gravity and collision. Bending rest state is flat, so pleats open under motion as real unpressed pleats do (measured as pleat spread, SAREE_OUTFIT_VALIDATION.md).

**Honest limitation.** Real pressed silk pleats stack to about 1–2 cm. Here the stack of 10 layers is about 9 cm at the hem, because particle self-collision needs layers ≥ 2r apart. A thinner stack would need triangle-based (continuous) self-collision.

## Waist tuck
- **Tuck region:** the top `rows` grid rows (2 = 10 cm of fabric) of the inner wrap, the pleats and, if `tuckOuterWrap`, the outer wrap up to 10 cm before the pallu rise.
- **Position:** `waistBandY + heightOffset`.
- **Attachment:** these vertices are bound to the body surface (barycentric attachment to the collider triangle, offset along its normal), the role a petticoat waistband plays. Only vertices that binding moves by less than 3 mm are kept (SAREE_DRAPING_ARCHITECTURE.md).
- **Nivi:** 144 of 3538 vertices.
- **Everything else is free.**
- **Measurement:** the stretch of constraints touching the tuck is measured every frame. Its 50% limit detects fabric tearing away from the tuck.
- **Visual:** the upper border is not drawn where the edge is tucked (`SareeDesign::tuckedTopUntil`, set from the drape). Elsewhere the upper border shows (pallu, Kandyan frill).

## Pallu
- **Spine:** Catmull-Rom through key points from the end of the outer wrap at the front-right hip, across the chest, to the chosen shoulder top (between the neck and the shoulder joint), then down the back (Nivi) or the front (`hangFront`, Kandyan). Every sample is snapped to the pallu clearance (3.5 cm) above the body, over the blouse.
- **Lengthwise folds:** the width W is concertina-folded along u into `folds` layers of width W / folds, stacked outward. The fold lines get extra grid rows. Over the last 0.6 m of the outer wrap the width already folds up (the lower border rises around the right hip), so the rise starts as a folded band hanging from the waist. It rotates to cross the chest over the first 80% of the rise, crosses the shoulder folded, and opens to the full width along the hang.
- **Pin (optional):** the band columns at the shoulder, attached like the tuck (Nivi 15 vertices after filtering).
- **Behaviour:** the hanging pallu is free cloth (gravity, inertia, collision with body and blouse). Pallu retention (distance of the shoulder band to the shoulder joint) is measured every frame: 0.118 m settled, limit 0.15 m.
- **Configurable:** shoulder (left or right; the whole drape mirrors), folds, pin, front or back hang, length (it is the remainder of the fabric length after the other phases), decorated pallu length.

## Kandyan / Osariya-inspired drape (separate configuration)
![Kandyan-inspired drape](images/saree_kandyan_front.png)

Its own phases, not a recoloured Nivi:
1. **Inner wrap:** one full turn, no front pleat stack.
2. **Gathered outer wrap with a waist frill (`SareeRegion::Frill`):** 0.9 of the perimeter covered by 1.8 × as much fabric, gathered by a radial triangle wave (10 cm of fabric per wave, amplitude solved so the gathered length matches). Its top 20 cm (`frillDepth`) is folded **outward** over the gathered layer and hangs from the waist fold as a flounce. The inner part of the gathered layer is correspondingly shorter, ending 20 cm above the hem.
3. **Pallu:** rises across the **back** to the left shoulder and hangs in **front**, 3 lengthwise folds.
4. **Example length:** 4.5 m.

**Assumptions** (documented here and in the code):
- single inner wrap;
- a gathered outer layer with an outward waist frill (the characteristic flounce);
- pallu brought across the back over the left shoulder and hanging in front.

These come from general descriptions of the Osariya, not from a pattern specification or a cultural-costume expert. The configuration is a geometric approximation and does **not** claim historical or cultural accuracy; all values are configurable.

Tested:
- no pleat region;
- frill region present;
- pallu in front;
- pin at the left shoulder;
- settles finite with 0 penetrating and 14 saree particles under the blouse.
