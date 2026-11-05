# Garment Rendering Implementation

Fabric-specific shading, plus stitch, seam and hardware details that are rendered but **never simulated**.

## 1. Fabric shading (`cpp/rendering/CharacterShaders.h`, cloth mode only)
Garment UVs are pattern coordinates in metres: `SewnGarmentBuilder` copies the pattern point into `uvs`, with y along
the lengthwise grain. The cloth fragment shader applies a procedural weave in that space (`applyWeave`), selected by
`u_WeaveType` from the fabric preset.

| Weave | Pattern | Preset |
|---|---|---|
| Knit | vertical wales | jersey |
| Twill (3/1) | diagonal warp floats; the undyed weft shows between ridges; plus centimetre-scale warp slub (yarn-thickness mottling, two noise octaves stretched along the warp) | denim |
| Plain | over-under checker | blouse |

- **Anti-aliasing.** Thread-scale detail fades with `fwidth`: full detail at ≥ 8 px per weave repeat, none below about 3 px. The first version faded too late and produced moiré diamonds at normal viewing distance (seen in a desktop screenshot, then fixed). The slub stays visible at distance and carries the denim look.
- **No regression of existing rendering:**
  - Weave is applied only when `u_WeaveType > 0` and only in cloth mode (`u_Mode == 0`).
  - The skin path, the normal/flat debug modes and the avatar material (`weaveType` 0) are unchanged.
  - The legacy shell keeps its original material.
  - Tees and skirts use the jersey preset, whose colour, roughness and sheen equal the previous desktop defaults; the only visible change is a subtle knit (strength 0.10) at close range.
- **Colour.** Base colour is sRGB and linearised once, as before. Roughness and colour come from the preset and can be edited in the UI.

## 2. Render-only details (`cpp/fitting/GarmentDetails.h`)
| Kind | Geometry | Material |
|---|---|---|
| Topstitching | dashed ribbons, 1.2 mm wide, 3 mm stitch / 1.5 mm gap | thread colour of the preset |
| Seam lines | continuous 0.9 mm ribbons on every seam | fabric colour × 0.55 |
| Buttons, rivets | 14-segment discs with a rim, standing on the surface | hardware (brass for denim, pearl for the blouse) |
| Belt loops | raised strips 11 mm wide, 2.5 mm high | the cloth material |

**Embedding.**
- Every detail point is defined in a panel's pattern space. `GarmentDetails::anchor` finds the triangle of that panel's flat rest mesh containing it, so details follow the simulated cloth exactly.
- Points slightly outside the panel snap to the nearest triangle with clamped weights; points more than a few mm outside are rejected and counted (`anchorsMissed`). Tests require 0 misses: jeans 2590 anchors, shorts 2318, blouse 1163.
- Each frame, `build()` evaluates the anchors on the current cloth positions and normals and lifts the geometry 1 mm along the cloth normal. Tests check that every detail vertex is finite and within 25 mm of a cloth vertex.

**Separation from the simulation.**
- Details live in `AvatarGarment::details`, outside the sewn mesh. They add no particles (tested: solver particle count = sewn mesh vertex count), no constraints and no collision.
- They are drawn into their own render slots (one per material), after the cloth.
- The UI labels them "render-only details" and has a toggle.

**Specs.**
- Jeans and shorts (`TrouserGarments::addDetails`): seam lines, hem double topstitch, flat-felled-look inseams (back panels), seat seam, waistband rows, J-stitched fly, scoop front pockets with two rivets each, pentagonal back patch pockets, seven belt loops, and the waistband button.
- Blouse (`BlouseGarments::addDetails`): seam lines, hem, sleeve-hem and neckline (facing) topstitching, placket stitching parallel to both front edges, and six pearl buttons on the right front at the sewn button positions.

## 3. Desktop
`ViewportRenderer` builds the cloth material from the preset (`FabricPresets::renderMaterial`). The Garment →
Material section has:
- preset selector (re-fits the garment);
- colour;
- roughness;
- details toggle.

Screenshots, all real desktop renders (`--view3d --wait-fit --screenshot`, `--frame` for close-ups):

![Jeans close-up front](images/jeans_closeup_front.png)
![Jeans close-up back: patch pockets, seat seam, loops](images/jeans_closeup_back.png)
![Blouse close-up: buttons, placket stitching](images/blouse_closeup_front.png)

## Limitations
- No normal or bump mapping: weave is colour modulation only.
- No shadowing of the details on the cloth.
- Twill direction follows the pattern space. Mirrored panels are cut "face up" from the same fabric frame, so the twill is consistent in fabric terms.
- Buttonholes are not drawn.
- The blouse placket overlap is not simulated (the edges abut), so gaping between buttons can show the body (see BLOUSE_PATTERN_AND_FITTING.md).
