# Textile Draping Architecture (2026-11-06)

## Layers of the system
| Layer | Module | Role |
|---|---|---|
| Fabric | `cpp/garment/SareeFabric.h` (`SareeDefinition`, `SareeFabricPanel`) | One continuous rectangular textile: structured grid, UVs in metres (warp u, weft v), extra lines at fold lines. Used for every unstitched textile. |
| Primitives | `cpp/fitting/DrapePrimitives.h` (`drape::`) | Real-geometry placement operations (below). |
| Saree drape | `cpp/fitting/SareeDrape.h` (`SareeDrapeConfiguration`, `SareeDrapeInitializer`) | Phases along u (wrap, pleats, outer wrap and fold-up, pallu rise and hang, Kandyan frill), built on the primitives. |
| Generic draped textile | `cpp/fitting/DrapedTextile.h` (`DrapedTextileDefinition`, `DrapedTextileInitializer`) | Data-driven: fabric, body-anchored path, folds, opening profile, attachment regions, preset. Dupatta and shawl are definitions only. |
| Underlayer | `cpp/fitting/PetticoatGarments.h` | Sewn petticoat sized from the same body column. |
| Outfit | `cpp/fitting/SareeOutfit.h` | Layers, collision matrix, attachments, materials, JSON. |
| Build | `cpp/fitting/OutfitBuildJob.h` | Background preparation. |

## Primitives (`drape::`)
| Primitive | Operation |
|---|---|
| `BodyColumn` | Hanging-fabric surface around the lower body: superellipse sections through the running maximum of the trunk extents plus a clearance. Arc position from the front centre toward the wearer's right; `pointAt`, `section`, `pushOutside`. Used by wraps, pleats, the frill, the petticoat pattern and the pallu hang. |
| `DrapePath::through` | Catmull-Rom through key points, snapped to a clearance surface over the body, smoothed normals, continuous across-direction, optional adjust hook (for example keep outside the wrapped layers). |
| `DrapePath::band` | Saree pallu band: hangs from the path at the start, folds into m layers, crosses the apex folded, opens along the hang. |
| `DrapePath::foldedBand` | Band folded in m layers centred on the path, with an `open` factor (dupatta, shawl). |
| `foldAcross` | Lengthwise concertina fold of the width into m layers. |
| `PleatLayout` | Pleat fold types along u: **accordion** (Z-fold, fully stacked, the Nivi default and bit-compatible with the previous pleats), **knife** (face, return, underlay; advances one visible width per pleat), **box** (knife pairs facing away from each other). Count, width, depth ratio, direction, fan spread, offset; fold lines feed the grid. |
| Attachment regions | Tuck rows, pallu pin, shoulder pins: vertex sets attached to the body (framed) or to another cloth layer (kinematic). |

## Draping definitions
- **Nivi, Kandyan / Osariya-inspired, Custom** (`SareeDrapeConfiguration`): factories `nivi()` and `kandyan()`; Custom exposes every parameter. The Kandyan-inspired drape stays a **project-defined approximation**: one inner wrap, a gathered outer wrap with an outward-folded waist frill, the pallu across the back and down the front. It is not a validated reconstruction and no cultural accuracy is claimed. All of its geometry is configurable (frill depth, gather ratio, pallu shoulder and side, folds).
- **Dupatta** (`DrapedTextileDefinition::dupatta()`): 2.25 × 0.9 m (estimated), folded in four, centred behind the neck over both shoulders, ends hanging in front, pinned at both shoulders (framed body attachments).
- **Shawl** (`shawl()`): 2.0 × 0.7 m (estimated), two folds opening toward the ends, around the upper back and over both upper arms, ends in front, unpinned.

The saree's phase logic (transitions between wrap, pleats, fold-up and pallu) remains specific to the saree initializer. It is built entirely on the shared primitives, and its results are the same kind of data (panel, placed positions, regions, attachment sets) as the generic textiles'. Dupatta and shawl need no code of their own beyond their definitions.

## Outfit integration
Layers 0–3 are blouse, petticoat, saree and accessory. Every layer collides with the body. Layer pairs (blouse → saree, petticoat → saree, blouse → accessory, saree → accessory) use triangle layer collision. Self-collision per layer is optional (`CONTINUOUS_CLOTH_SELF_COLLISION.md`). Materials are per triangle (`PER_GARMENT_MATERIALS.md`).

**Format v2** stores the layered settings: engine, petticoat, tuck and pin anchors, materials, accessory, pleat type, fold rows. Version-1 files load into the legacy engine and reproduce the earlier results.

## Deterministic initialisation
Every initializer is a pure function of the definition, the landmarks / pose joints and the collider pose. This is tested: identical placed positions on repeated runs, and an identical synchronous vs background build.
