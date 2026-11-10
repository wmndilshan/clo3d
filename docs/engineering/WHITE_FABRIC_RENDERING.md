# White Fabric Rendering

Code: `cpp/rendering/CharacterShaders.h`, `cpp/rendering/PBRMaterial.h`, `SchoolUniformGarments::frockRenderMaterial` and `tieRenderMaterial`. Test: `test_school_uniform_rendering`. All of this is render-only: nothing here feeds the solver.

## Result

White does not clip. Weave and fold shading exist and are measured, but **the weave only shows up close, and fold contrast on lit white is weak.** Most of the visible form on the frock comes from the geometry and the lighting's falloff at the sides.

## Why white is hard

White cloth lit from the front reaches the tonemap's shoulder, where nearby values compress together. Fold shading that is clear on a mid-tone becomes hard to see, and a stronger albedo or light simply clips. The frock's albedo was therefore kept under pure white, at (0.93, 0.93, 0.91).

## What was added

| Feature | Value | Notes |
|---|---|---|
| Frock colour, roughness | (0.93, 0.93, 0.91), 0.86 | Editable in the Garment tab |
| Plain weave | 0.6 mm repeat, strength 0.35 | Fades below about 3 pixels per repeat, to avoid shimmer |
| Fold shading (`u_FoldShading`) | On by default; `--no-fold-shading` turns it off | Darkens creases only; zero effect on a flat surface |
| Construction details | Placket, buttons, stitch lines | Existing render-only detail geometry |
| Tie pattern | Plain, diagonal stripe, small check | Shader pattern on the tie's cloth (`u_ClothPattern*`) |

The `SchoolCotton` preset has weave strength 0.10. The uniform's style uses 0.35, because 0.10 was not visible: a close-up standard deviation of 0.20 at 0.10, against 0.90 at 0.35. The preset's value was left alone.

## Measurements

From `test_school_uniform_rendering`, on rendered test surfaces (8-bit sRGB):

| Check | Result |
|---|---|
| White mean | 243 / 242 / 242, max channel 243, not clipped |
| Weave at viewing distance | Standard deviation 0.00 (faded) |
| Weave close up | Standard deviation 0.90 with weave, 0.00 without |
| Fold shading in a crease | 242.4 off, 238.2 on |
| Fold shading on a flat surface | Maximum difference 0 |
| Skin render with these features | 0 bytes changed |

The weave's close-up threshold (above +0.5) was set in this new test after seeing the value. It is a regression check, not an independent target. A standard deviation of 0.90 out of 255 is a faint effect.

From the final application captures (viewport only; pixels with all channels at or above 190 and little colour):

| Capture | White pixels | Median | 5th-95th percentile | Max | At 255 | At 250 or above |
|---|---|---|---|---|---|---|
| Front | 43,243 | 238 | 213-245 | 247 | 0 | 0 |
| Left | 27,742 | 233 | 203-243 | 249 | 0 | 0 |
| Right | 24,128 | 210 | 194-240 | 248 | 0 | 0 |
| Back | 5,269 | 209 | 191-231 | 245 | 0 | 0 |
| Bodice and tie close-up | 268,921 | 243 | 222-246 | 247 | 0 | 0 |
| Collar close-up | 290,888 | 245 | 226-247 | 247 | 0 | 0 |
| Waist close-up | 422,133 | 241 | 216-245 | 247 | 0 | 0 |
| Waist close-up, no fold shading | 422,450 | 242 | 219-246 | 248 | 0 | 0 |
| Hem close-up | 292,210 | 240 | 225-242 | 243 | 0 | 0 |

No capture has a clipped white pixel. The back view has few pixels in this range because it is lit from the front and most of it reads as grey, below the 190 threshold. That is the existing lighting: it was not tuned for this garment.

## Limitations

- **Fold contrast is weak on lit white.** The waist close-ups with and without fold shading differ by about one level at the median, and by eye the difference is slight. A different lighting preset would show more. That was not done, and this document does not claim the frock has strong fold definition from the front.
- **Weave is close-up only.** At normal viewing distance the frock has no visible weave.
- **Faceted shading.** Skirt close-ups show mesh facets at folds, and the back view shows a regular diamond pattern in the skirt. The cause was not diagnosed, and it comes from the shaded surface rather than the weave, which has faded out at that distance.
- **Neck shading.** A dark red patch shows under the chin in close-ups. It comes from the existing skin rendering, which this work was required not to change.
- **Not physically calibrated.** The colours and strengths are chosen by eye, and they are not compared with measured fabric or a reference photograph.
