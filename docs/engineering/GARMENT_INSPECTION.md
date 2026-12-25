# Fit inspection

Source: [GarmentInspector.h](../../cpp/fitting/GarmentInspector.h). Added in Phase 17. Used by the desktop ("Fit check"), by `document_fit` (`inspection`), and by the assistant's design loop.

The inspector reads a fitted garment and lists what is wrong, on which piece, where on the body and, where the design has one, which property acts on it. It moves nothing and does not replace any acceptance test.

| Code | Measured by | Minor from | Serious from |
|---|---|---|---|
| `SKIN_THROUGH` | cloth triangles that intersect the body surface | any | 1 % of the piece |
| `PARTICLES_INSIDE` | the production penetration metric | - | any |
| `OPEN_SEAM` | distance between sewn points | 2 mm | 4 mm |
| `STRETCHED` | edge strain against the flat pattern, 95th percentile per piece, split into across and along | 6 % | 10 % |
| `CLOTH_THROUGH_CLOTH` | cloth triangles that intersect other cloth, neighbours excluded | 0.5 % of the piece | 3 % |
| `SLIPPED` | how far a piece settled below its arrangement | 30 mm | 60 mm |
| `SHARP_FOLDS` | edges folded by more than 120 degrees | 3 % | - |
| `NOT_SETTLED` | the fit reached its step limit while the cloth still moved | yes | - |

The 4 mm and 10 % levels are the registered garments' fit gates. The others are engineering choices, not physical limits.

`penalty` is a weighted sum of these measures. It exists only to say which of two versions of the same design fits better. Its value has no meaning on its own and must not be compared between garments.

Findings describe a simulation on the neutral avatar with estimated fabrics. They do not predict how a sewn garment fits.
