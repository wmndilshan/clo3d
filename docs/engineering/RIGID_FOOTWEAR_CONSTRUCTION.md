# Rigid and Hybrid Footwear Construction

Every product is composed by `FootwearFactory` from the reusable primitives in `FootwearGeometry.h`, built from the measured foot in its own frame. Nothing is an imported asset.

## 1. Primitives

| Primitive | What it builds |
|---|---|
| `SoleOutline` | Plan outline: measured sections with a ±1.5 cm envelope, clearances, margin, rounded heel, blunt toe |
| `buildSole` | Closed solid: footbed following the foot's underside, outsole with real chevron tread, side wall in outsole and midsole bands |
| `hugPath` | A control polyline pulled onto the actual foot surface at a clearance, with anchored ends |
| `addStrap` | Rectangular section swept along a path; sections too near the foot are lifted whole |
| `addTube`, `addBox`, `addFrame` | Toe post, laces, eyelets, collar bindings, buckle |
| `addStitches` | Dashed render-only ribbon on a surface path |
| `SurfaceGrid` | A grid pushed clear of the foot with smoothing passes |
| `splitByField` | Cuts triangles along a scalar field, so region borders are clean lines |

Strap construction is shared: a new strap design is a control polyline, not new mesh code.

## 2. Products

| Product | Construction | Parts |
|---|---|---|
| Flip-flops | Sole, Y-strap anchored on the rim, toe post rooted in the sole | Outsole, midsole, footbed, strap, toe post |
| House slippers | Sole, vamp grid over the forefoot from 47 % of the length, open back, rolled mouth binding | Adds upper, collar, stitching |
| Sandals | Sole, forefoot strap, instep strap with buckle, heel strap (optional), loop on the medial toe area | Adds strap, buckle, stitching |
| School shoes | Closed upper, low collar, leather-like, heel-block arch recess | Adds toe cap, heel counter, collar, tongue, laces, eyelets |
| Casual shoes | The same upper with a lower collar, synthetic leather, contrast sole and laces | As above |
| Sneaker-style | The same upper with a higher collar, canvas, thick sole, deeper tread, rubber toe cap | As above |

## 3. Closed upper

The upper is an **annulus**: row 0 follows the sole rim and the last row is the collar loop. This is the real topology of a shoe opening, not a capped surface.

1. The collar loop comes from rays in the collar plane, stopped at `ankleClearance` from the actual leg, and smoothed.
2. Each rim point joins a collar point at the same angle about the opening's centre.
3. Ahead of the opening, rows start above the measured foot. Starting inside the thin toes sent the closest-surface push out through the underside: the first version had toes through the toe cap, which the winding-number check caught.
4. The grid is pushed clear of the foot and smoothed.
5. A reverse pass pushes any facet a foot vertex still reaches, because a coarse foot vertex can touch a facet between grid vertices.
6. Toe cap and heel counter are cut along their own curves.

## 4. Representation choices

- **Rigid body dynamics:** none. Footwear is a pure function of the pose, which is the simplest thing that meets the requirements.
- **Hybrid:** the sole and lower shell follow the foot bones; the collar, tongue and top of the upper follow the skin. It is kinematic: no deformable shoe simulation exists, and no shoe material mechanics are claimed.
- **Render-only (no collision):** laces, eyelets, buckle, stitching.
- **Real geometry:** sole tread, straps, toe post, collar binding.

## 5. Known visual limits

- The tongue reads as a slightly blocky flap above the collar.
- Sandal straps show mild faceting from the foot's coarse surface.
- The upper has soft creases over the vamp where the foot's facets show through its clearance.
- Shapes are geometric approximations, not lasts. No manufacturing accuracy is claimed.

Captures: `images/footwear/` (see the implementation report).
