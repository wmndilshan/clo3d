# Per-Garment and Per-Panel Materials (2026-11-06)

## What changed
The combined outfit used one cloth material, the saree fabric, for every particle. Each part of the outfit now has its own **physical** material and its own **render** material. The two are kept separate.

| Part | Physical preset (default) | Render material |
|---|---|---|
| Blouse | `SilkLike` (`OutfitDefinition::blouseFabric`) | Blouse preset, colour and roughness from the UI |
| Petticoat | `CottonPetticoat` (`PetticoatConfig::fabric`) | Petticoat preset colour and roughness |
| Saree body | `SilkLike` (`OutfitDefinition::fabric`) | Saree preset + UV-anchored `SareeDesign` |
| Saree border (both long edges, `design.borderWidth`) | `ZariBorder` (`borderFabric`) | Same saree design (border drawn by the pattern engine) |
| Saree pallu (last `palluLength` of u) | `SilkLike` (`palluFabric`) | Same saree design (pallu artwork) |
| Accessory (dupatta / shawl) | Its definition's preset | Its preset + its own `SareeDesign` layout |

New presets, appended (existing ids unchanged, `kFabricPresetCount` = 8):
- `CottonPetticoat`: 0.11 kg/m², 3500 N/m, 4e-6 N·m.
- `ZariBorder`: 0.12 kg/m², 3500 N/m, 4e-6 N·m.

Both are **estimated**, assumed heavier and stiffer than the body silk. They are not calibrated, and no measured textile is represented.

## Physical model
- `SewnGarment::triangleMaterial` (per triangle) indexes `ClothSimSettings::materials`. In `GarmentSimulation::applyTriangleMaterials`, run right after the solver is initialised from the flat mesh:
  - **Mass:** each vertex gets one third of the area × density of every triangle that uses it.
  - **Stretch:** edge compliance = L² / Σ(K_t × A_t) over the edge's tributary triangles. This is the solver's own formula L² / (K × A_tributary), with K × A summed per material.
  - **Bending:** compliance scaled by B_base / mean(B of the two hinge triangles). Bending compliance is proportional to 1 / B in the solver's formula.
- The XPBD equations are unchanged; only the per-constraint compliances and masses differ.
- Body-collision thickness and friction remain per outfit (taken from the saree fabric preset).
- **Backward compatible:** without a material list the function is a no-op, so every existing garment is bit-identical. With a single-entry list it reproduces the single-material solver: measured mass difference 0, compliance difference at most 3e-7 relative (floating-point summation order).

## Rendering
`ViewportRenderer` draws the outfit layer by layer from one cloth state, using index ranges per layer (`SimulationSession::{blouse,petticoat,saree,accessory}Indices`):
- **Physical parameters** (density, stretch, bending) do not feed any render parameter.
- **Render parameters** (base colour, roughness, sheen, weave type and scale) do not feed the solver.
- **Decoration** (`SareeDesign`) is a third, render-only layer.
- A test checks that a render material built from a preset with a UI colour and roughness keeps exactly those values.

## Tests (`test_layered_outfit materials`)
- **Mass per layer:** equals the density × flat area sum to 0.1% (blouse 0.0392 kg, petticoat 0.1148 kg, saree 0.4200 kg).
- **Per-vertex mass:** for every non-kinematic particle, equals its triangles' share to 0.1%.
- **Border stiffness:** 2,783 saree edges checked. Edges inside the border carry the zari stiffness (3500 N/m) and edges in the body the silk stiffness (2500 N/m), each within 2%.
- **Backward compatibility,** as above.

## UI
Outfit tab → Fabric material: saree body, blouse, saree border, saree pallu and petticoat presets (each labelled estimated). They apply on the next "Initialise drape".
