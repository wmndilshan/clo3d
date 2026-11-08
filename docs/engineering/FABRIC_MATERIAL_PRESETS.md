# Fabric Material Presets

`cpp/fitting/FabricPresets.h`. Ten presets, each holding simulation parameters and render appearance.

**These are ESTIMATED SIMULATION PRESETS, NOT CALIBRATED.** No fabric in this table was measured, and none of the
values comes from a laboratory record. The project's measured-calibration path (`cpp/physics/FabricCalibration*`,
`test_fabric_measurement_ingestion`) requires provenance-checked lab data and is not used by these presets. The UI
shows "Estimated simulation preset - not calibrated" under the preset selector.

| Preset | Density | Stretch | Bending | Friction | Used by |
|---|---|---|---|---|---|
| Cotton jersey (estimated) | 0.16 kg/m² | 1500 N/m | 4e-6 N·m | 0.30 | tees, skirts (= previous defaults) |
| Denim, 12 oz (estimated) | 0.40 kg/m² | 6000 N/m | 4e-5 N·m | 0.10 | jeans, shorts |
| Lightweight woven blouse fabric (estimated) | 0.10 kg/m² | 3000 N/m | 2e-6 N·m | 0.25 | blouse |
| White school-uniform cotton (estimated) | 0.13 kg/m² | 3500 N/m | 6e-6 N·m | 0.30 | school frock |
| Woven tie fabric with interlining (estimated) | 0.20 kg/m² | 6000 N/m | 4e-5 N·m | 0.30 | school tie |

The tables list these five. The saree-family presets are in `cpp/fitting/FabricPresets.h`.

## Where the numbers come from
- **Density:** the typical areal mass of the fabric class. 12 oz/yd² = 0.407 kg/m² is a unit conversion (denim is sold by oz/yd²); jersey around 160 g/m²; a light blouse woven around 100 g/m².
- **Stretch and bending stiffness:** a relative ordering only (woven > knit in stretch; denim ≫ blouse > jersey in bending). These are not measured moduli. With 6 Gauss–Seidel iterations the solver's effective stretch stiffness saturates well below these values. Measured on an intermediate jeans block: fit stretch p95 was 9.8% at 1500 N/m and 9.9% at 6000 N/m. Stretch results therefore depend more on iterations and substeps than on this number.
- **Friction:** this is the solver's slip damping, the fraction of tangential slip removed per substep in contact. It is not a Coulomb coefficient. The denim value was chosen by measurement on the jeans (Walk at 8 substeps: 0.4 → stretch p95 22.9%, 0.1 → 19.7%); a tight leg tube must be able to slide over the skinned surface.

## Rules
- `FabricPresets::apply` sets only density, stretch, bending and friction. Collision thickness, iterations, substeps and the post-collision seam pass are left as they are.
- No XPBD equation and no solver default changed. The jersey preset equals the `ClothSimSettings` defaults, so garments that used the defaults (both tees, both skirts) behave exactly as before; their matrix results reproduce the previous milestone.
- Choosing another preset in the desktop rebuilds and re-fits the garment, because new simulation parameters need a new fit.

## Appearance (render only)
| Preset | Colour (sRGB) | Roughness | Sheen | Procedural weave | Thread |
|---|---|---|---|---|---|
| Jersey | 0.16, 0.30, 0.62 | 0.85 | 0.35 | knit wales, 1.2 mm, strength 0.10 | blue |
| Denim | 0.11, 0.18, 0.32 (indigo) | 0.92 | 0.12 | 3/1 twill, 2.2 mm, strength 0.35, plus warp slub | gold 0.83, 0.58, 0.24 |
| Blouse | 0.90, 0.88, 0.84 | 0.70 | 0.30 | plain weave, 0.8 mm, strength 0.12 | off-white |
| School cotton | 0.93, 0.93, 0.91 | 0.86 | 0.18 | plain weave, 0.6 mm, strength 0.10 (the uniform's render style uses 0.35: `WHITE_FABRIC_RENDERING.md`) | off-white |
| Tie woven | 0.08, 0.16, 0.42 (the uniform's render style uses its own navy) | 0.55 | 0.30 | twill, 0.8 mm, strength 0.15 | navy |

Colour and roughness are editable in the desktop (Garment → Material); the preset supplies the starting values.
