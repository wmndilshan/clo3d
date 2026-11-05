# Saree Draping Architecture

## Representation: one continuous textile
`cpp/garment/SareeFabric.h`: `SareeDefinition`, `SareeFabricPanel`. The saree is one rectangular grid:

- **Size:** length L (warp, u) × width W (weft, v). Example defaults are 5.0 × 0.95 m; both are editable.
- **Not a skirt plus a scarf:** no panels and no seams. One connected component (tested), with no duplicated vertices.
- **UVs:** (u, v) in metres, the same pattern-space convention as every garment, so decoration is attached to the cloth.
- **Boundaries:**
  - v = 0: lower hem (border)
  - v = W: upper edge (border; tucked at the waist)
  - u = 0: inner end
  - u = L: pallu end
- **Pallu region:** the last `palluLength` of u (decorative).
- **Resolution:** uniform 5 cm grid, plus extra columns at pleat fold lines and rows at pallu fold lines (±8 mm), so the drape can lay sharp folds without changing the topology. Nivi default: 3538 particles (122 × 29).

## Simulation: the existing solver, cloth and collision
`cpp/fitting/SareeOutfit.h`. Workflow (`SareeOutfit::build`):

1. Build the saree blouse from its pattern and fit it alone (A-pose, seams closed).
2. Initialise the drape (`SareeDrapeInitializer`) around the posed body, with the pallu over the fitted blouse.
3. Merge both into **one** `SewnGarment` / `GarmentSimulation`:
   - blouse vertices first, at their fitted positions, flagged `settled` (setup does not move them);
   - then the saree grid.
4. Settle with `GarmentSimulation::fit`:
   - the tuck rows (and the pallu pin) are bound to the body at the start (`bindBandAtStart`, `bandMaxOffset` 0.2 m because pleat layers sit far out);
   - gravity ramps in;
   - 300 steps.
5. Then normal dynamic simulation (desktop Start, or the motion tests).

The same XPBD solver, equations and defaults are used. One solver means one material: the saree fabric preset (the blouse is built from the same silk-like preset).

**Collision:**
- **Body:** the overlap-aware body collider, unchanged.
- **Saree–saree:** the solver's particle self-collision. Particle radius 4 mm in the outfit; drape layers are laid ≥ 2r apart.
- **Saree–blouse:** an explicit layer collision, opt-in through `ClothSimSettings::layerSplit`, off for every other garment.
  - Every substep, after body projection, saree particles closer than 6 mm to (or behind) a blouse triangle within 2 cm are pushed out along that triangle's outward normal (spatial hash of the blouse triangles, closest point on triangle).
  - Why it is needed: particle self-collision alone let the pallu sink through the 2.5 cm blouse mesh during settling. 113 saree particles ended under the blouse; with the layer collision, about 14 (0.4%, within a few mm).
  - The contact is inelastic: a pushed particle keeps its tangential velocity and any outward normal velocity, and loses only the inward normal part.
  - It is face-only: the closest point must be the orthogonal projection onto the triangle, within 1.5 cm behind it.
  - Measured with the body static, 120 frames after settling:

    | Layer-collision version | Saree particle-frames above 5 m/s | Peak speed |
    |---|---|---|
    | First version: plain push (position change became velocity) | 7807 | 16 m/s |
    | Previous position moved with the push | 4183 | 13 m/s (gravity accumulated inward velocity against the layer) |
    | Inelastic, face contacts included edge contacts | 4183 | 13 m/s (edge contacts at the neckline and hem teleported particles sideways) |
    | Final: inelastic, face-only | 1 | 5.05 m/s |

    Without layer collision: 0 fast particle-frames, but the pallu sinks through the blouse.

**Attachments:**
- **Tuck:** the top rows of the tucked drape phases (2 rows = tuck depth).
- **Pin:** the pallu band columns at the shoulder.
- **What is filtered out:** binding places a vertex at its closest body point plus an offset along that point's normal. Where the closest point lies on a mesh edge or vertex (shoulder top, stacked layers) that moves the vertex. Measured: up to 9.6 cm, freezing 1100% strain at the pin. Only vertices that binding moves by < 3 mm are attached.
- **Result:** Nivi 144 tuck + 15 pin of 3538 particles (4.5%). Nothing else is attached; the saree is never pinned to the skeleton.

## Drape initialiser (`cpp/fitting/SareeDrape.h`)
Configuration types:

| Type | Fields |
|---|---|
| `SareeDrapeConfiguration` | style, fabric |
| `SareePleatConfiguration` | count, width, fan spread, direction, position |
| `SareeTuckConfiguration` | height offset, rows, tuck the outer wrap |
| `SareePalluConfiguration` | shoulder, folds, pin, hang front |
| shared | clearance (tightness), layer spacing (below / at the tuck), pallu clearance, Kandyan frill depth and gather |

A style is a sequence of phases along u. Each grid column is laid on the phase's path:

- **Lower-body column:** superellipse sections through the trunk extents, a running maximum from the tuck down (the fabric hangs straight from the fullest girth), constant below the crotch, plus the clearance. Arc position runs from the front centre toward the wearer's right.
- **Pallu spine:** Catmull-Rom through key points (waist → chest → shoulder top → down the back or front), each sample snapped to the pallu clearance above the body via the collider. Normals are smoothed, and the across-direction is kept continuous along the spine.

**Nivi phases** (Nivi default, u in m):

| Phase | u range | Content |
|---|---|---|
| A inner wrap | 0 – 1.17 | front centre → right → back → left → pleat block |
| B pleats | 1.17 – 2.27 | 10 Z-fold segments |
| C outer wrap | 2.27 – 3.32 | left → back → right hip; the width folds into the pallu layers over its last 0.6 m |
| D pallu rise | 3.32 – 3.93 | across the front to the left shoulder |
| E pallu hang | 3.93 – 5.0 | down the back |

**Kandyan-inspired phases:** A inner wrap; K gathered outer wrap with a waist frill; D rise across the back; E hang in front (SAREE_PLEAT_AND_PALLU_IMPLEMENTATION.md).

**Custom:** the Nivi phases with every parameter exposed in the UI.

A right-shoulder pallu mirrors the whole drape (tested: the pin moves to x < 0).

Error handling:
- If the width exceeds the tuck height above the floor, the initialiser reports it (no petticoat is modelled, so the width must fit the drop).
- If the length cannot complete the drape, the initialiser reports it.

## Placement quality
Measured worst placement strain before settling, Nivi:

| Region | Worst strain | Where it sits |
|---|---|---|
| Inner wrap | 13% | |
| Pleats | 118% | fold columns |
| Outer wrap | 165% | the fold-up |
| Pallu rise | 146% | |
| Pallu hang | 180% | |

These occur in thin strips at transitions. The settle relaxes them: settled saree stretch p95 18.4% (Nivi) / 15.8% (Kandyan), no particle inside the body.

Three development fixes are recorded here because each removed a several-hundred-percent strain:
- pleat layer and fan shift made continuous in u (were stepped at every fold);
- the outer wrap folds its width into the pallu band (instead of a 0.95 m sheet swinging into a band in 30 cm);
- the final spine point snapped to the clearance surface.

## Persistence (`OutfitDefinition`, JSON)
`SareeOutfit::save` / `load` / `toJson` / `fromJson`. The file is the design configuration only:
- blouse style and parameters;
- saree dimensions, drape style, pleats, tuck, pallu, clearances;
- fabric preset;
- design (colours, borders, motifs, deterministic seed).

Transient simulation state is not serialised. Rebuilding from a saved file gives a bit-identical drape (tested); an invalid file is rejected with a message.

Desktop: Outfit → Save / load outfit. CLI: `--outfit FILE`.
