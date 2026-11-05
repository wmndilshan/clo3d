# Saree Pattern Design Engine

Decoration is separate from everything physical. Each concern lives in its own place:

| Concern | Where |
|---|---|
| Physical fabric geometry | `SareeFabricPanel` (grid, folds) and `SareeDrapeConfiguration` |
| Fabric material | `FabricPresets` (simulation + base appearance) |
| Decorative design | `SareeDesign` (`cpp/rendering/SareeDesign.h`): pattern family, colours, borders, pallu design, motifs, seed |
| Evaluation | the cloth fragment shader (`sareeSurface` in `CharacterShaders.h`), procedurally, in the fabric's own (u, v) metres |

Changing colours, borders, motifs or the seed never touches the cloth mesh or the simulation: it is a uniform update, live in the desktop (Outfit → Saree design).

![Pattern inspection: the continuous fabric laid out flat](images/saree_pattern_inspection.png)
![Border close-up on the draped cloth](images/saree_border_closeup.png)

## Families (data-driven presets, `SareeDesign::preset`)
| Family | Body | Border | Pallu |
|---|---|---|---|
| Traditional zari border | base colour with sparse zari butis (diamond motifs on a seeded subset of cells) | contrasting colour, zari temple-tooth band plus two zari lines; thin inner zari border | pallu colour, dense zari motifs, decorative end border |
| Floral | five-petal flowers and teardrop (mango-like) motifs, half-drop repeat, zari centres | floral vine on the border colour | large flowers |
| Geometric | diamond lattice lines plus diamonds (mirror symmetry) | zari chevrons | lattice of blocks |
| Plain with contrast border | single colour | solid contrast border with one zari line | zari stripes |
| Contemporary | gradient along the length, abstract rings (seeded position and size) | bold two-tone stripes | gradient plus stripes |

Every colour, width, scale and spacing is editable; families only set starting values. Motifs are text-free ornaments.

## Layout
- **Borders:** along both long edges (`borderWidth`), plus an optional thin inner border (`innerBorderWidth` at `innerBorderGap`). The upper border is not drawn where the drape tucks that edge in (`tuckedTopUntil`, from the drape).
- **Pallu:** u ≥ L − `palluLength` (pallu colour and design), plus the end border (`palluEndBorder`). The pallu is part of the same continuous cloth, not a separate panel.
- **Motif grid:** pitch `motifSpacing`, motif size `motifScale`; symmetry none, mirror (x mirrored per cell) or half-drop (odd columns offset half a pitch).
- **Per-cell variation:** an integer-seeded hash of the cell index (`seed`), giving a deterministic, repeatable pattern.

## Attachment to the cloth (no swimming, no flicker)
- The pattern is a pure function of the cloth's UV (u, v), and UVs never change during simulation (tested: render-mesh UVs identical before and after settling).
- The decoration therefore moves exactly with the fabric through folding, pleating and draping, and border UVs stay correct on every layer.
- There is no time input and no random state: the same seed gives the same pattern.

## Quality
Masks are anti-aliased with `fwidth`-based smoothstep, the same approach as the fabric weave. That avoids moiré and shimmer at viewing distance, and keeps contrast moderate so folds stay readable.

## CPU reference and tests
`SareePatternLayout` (in `SareeDesign.h`) implements the same region and motif-cell formulas as the shader, for tests and tools. `test_saree_outfit` checks:
- region classification: border, tucked upper edge hidden, visible upper edge, inner border, pallu, pallu end border, borders toggled off;
- determinism (same inputs give the same cell and hash);
- repeat continuity (one pitch is one cell);
- seed dependence (seed 1 vs 7 changes 100 / 100 sampled cell hashes).

`test_character_shaders` renders a flat saree patch in the real GL context and reads back pixels:
- the border renders in the border colour (26, 26, 236) and the body in the body colour (242, 241, 70), so the layout is mapped by UV;
- with borders hidden, the border pixel equals the body;
- after saree draws, the skin render is bit-identical (no skin-shader regression).

## Inspection
Outfit → Inspection → "Pattern inspection" (or `--inspect`) shows the continuous fabric laid out flat as a wall, rendered with the same design. Overlays:
- lines at the drape phase boundaries (pleats, outer wrap, pallu rise, shoulder);
- the decorated pallu start;
- markers on the tuck and pin vertices.

Toggles: show or hide borders, motifs, seams/details and attachments.
