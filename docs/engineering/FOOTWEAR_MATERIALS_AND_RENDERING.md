# Footwear Materials and Rendering

> **Superseded in part (2026-11-08).** Footwear now has its own fragment shader (`FootwearShaders.h`) with finishes (cloth, rubber, leather, suede, patent, metal) and relief, applied only to footwear draws through `RenderPipeline::setSurfaceShaderOverride`. The skin and garment shaders are unchanged. Region slots are foot 100–131, sock 140–149, detail 150, marker 155. New presets: suede, patent leather, woven strap, brushed metal, heel resin.

**All values are estimated engineering and visual presets. Nothing was measured, and no physical calibration is claimed.** Every preset says so in its name and provenance field (tested).

## 1. Physical and render data are separate

`FootwearMaterialPreset` holds a `FootwearPhysicalMaterial` and a `FootwearRenderMaterial`. Region overrides (colour, roughness offset, texture scale) reach only the render side.

| Preset | Density kg/m² | Stretch N/m | Bending N·m | Friction | Simulated |
|---|---|---|---|---|---|
| Cotton knit | 0.26 | 900 | 6e-6 | 0.25 | Yes |
| Cotton-elastane knit (sock default) | 0.24 | 600 | 5e-6 | 0.30 | Yes |
| Sports synthetic knit | 0.22 | 1100 | 5e-6 | 0.20 | Yes |
| Rubber, EVA, leather-like, synthetic leather, canvas, textile strap, metal, cord, thread, lining | Nominal | – | – | – | No |

Rigid materials have no dynamics. Their density is informational and nothing reads it.

Knit stiffnesses are an ordering, and measurements showed they barely affect the fit: raising stiffness fivefold left stretch p95 unchanged at about 0.23 under the conditions tested, because collision projection and solver iterations dominate. `friction` is the solver's slip damping, not a Coulomb coefficient.

**Sock band ratios (estimated):** cuff stretch ×2 and bending ×2.5; heel and toe density ×1.25, stretch ×1.3, bending ×1.5.

**Limitation:** XPBD distance constraints are isotropic, so a knit's different course and wale behaviour is not represented. No solver extension was added.

## 2. Rendering

`FootwearRenderer` adds no shader and changes no existing one. Each region is a mesh in its own renderer slot with its own material, using the cloth shading model and its procedural weave. The skin shader is not used for footwear, and the avatar outside the footwear renders pixel-identically with it present (tested above the shoe line).

| Surface | How |
|---|---|
| Rubber, EVA foam | Rough, almost no sheen, no weave. Foam is the most matte |
| Leather-like | Low roughness, the only glossy non-metal; synthetic leather is rougher and brown |
| Canvas, lining | Plain weave |
| Textile strap | Twill weave |
| Knit | Knit weave |
| Ribbed cuff | The knit weave at 2.6× scale and 3.2× strength on the firmer band: shading, not simulated ribs |
| Heel and toe | Own colour and stronger knit |
| Stripes | A render region, cut cleanly along the sock |
| Sole tread, edges | Real geometry |
| Stitching, laces, eyelets, buckle | Render-only geometry; no collision and no particles |

Left and right share one material table by default. Slots 100–146 are reserved for footwear.

### Socks: render state differs from physics

- **Display lift of 3 mm:** the physical offset of 1.5 mm is smaller than the avatar's facets, so unlifted cloth shows skin through it. Display vertices are lifted along the cloth's normal. The solver never sees this, so a sock renders slightly fuller than its collision surface.
- **Display regions:** physical materials are per triangle, which draws a staircase at region borders. Display meshes are cut along the borders, with every vertex a point on an edge of the cloth mesh, so they follow the simulated cloth.

## 3. Known visual limits

- **Sock toe:** the closed end looks slightly pinched at the seam, and small skin spots remain at the tip in some views and poses.
- **Rib:** visible only close up; the shader fades weave detail below about 3 pixels per repeat.
- **Sole detail:** tread is real geometry, but on a dark outsole under the studio lights it reads faintly.
