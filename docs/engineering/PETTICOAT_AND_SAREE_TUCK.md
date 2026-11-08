# Petticoat and Saree Tuck (2026-11-06)

## 1. Root cause of the tuck stretch (measured)
A diagnostic probe records, at the frame with the worst tuck p95, every constraint between a tuck vertex and a free vertex that is stretched by more than 30%.

**Nivi, Dance turn (tuck p95 61%):** 18 of 223 tuck constraints are above 30%. 12 of them are **8 mm horizontal edges at pleat-fold columns, inside the tuck band** (v = 0.90 and 0.95).
- Those vertices were tuck vertices left free by the old attachment filter. The filter kept only vertices that binding moved by less than 3 mm.
- Binding put a vertex at the closest body point plus a normal offset, which moves vertices whose closest point is on a mesh edge, such as the stacked pleat layers.
- The result was holes in the tuck band, and an 8 mm constraint across a hole reaches 100% strain at 8 mm of displacement.

**Kandyan-inspired, Walk / Spin (tuck p95 104% / 107%):** 65–69 of 640 tuck constraints are above 30%, all in the frill.
- They are **8 mm fold-resolution constraints** at the frill fold row (v = 0.742–0.758) and at the gather-fold columns.
- The old tuck held the fold row and the row 8 mm below it, so its boundary ran through the 8 mm fold-resolution grid.

## 2. Fixes
| Fix | Where | Effect |
|---|---|---|
| **Framed attachments**: a band vertex keeps its exact offset from the closest body point as a vector in the surface's local frame (`DeformableBodyCollider::surfaceFrame`), so nothing moves when it is attached and **no attachment filter is needed**: no holes | `FitSettings::framedBandAttachment`, `GarmentSimulation::Attachment::local` | Nivi Spin tuck p95 46% → 16% (framed body tuck) |
| **Kandyan: hold the whole frill fold** (fold row and the fold-resolution rows either side), so the tuck boundary lies on regular grid rows (42–50 mm constraints) | `SareeTuckConfiguration::holdFoldRows` | Kandyan Walk tuck p95 104% → 17% |
| **Petticoat underlayer** carrying the tuck | `PetticoatGarments`, `SareeOutfit::buildLayered` | Nivi Spin saree stretch p95 27.2% (body tuck) → 20.8% |

## 3. Petticoat construction (`cpp/pattern/PetticoatPatternGenerator.h`, `cpp/fitting/PetticoatGarments.h`)
- **Panels:** front and back skirt; front and back waistband. Seams: 2 skirt side seams, 2 band side seams, 2 band-to-skirt waist seams (6 in all).
- **Sizing (measurement driven):** the skirt follows the lower-body hanging column (`drape::BodyColumn`, running maximum of the trunk extents) at 8 mm clearance. Its panel width at each depth is half the column girth there. The band is cut to the girth at its waist seam (2 cm below the tuck line).
  - So the petticoat hangs straight from the hips like the saree, and stays inside the saree's inner wrap (saree 22 mm from the column, petticoat 8 mm).
  - A flared circle skirt would pass through the saree below the hips.
- **Fit:** fitted alone in the A-pose. The band top (drawstring edge) is bound to the body with framed attachments at the start; seams close in 30 steps.
  - Measured: 2,046 vertices (1,470 at the outfit's 3 cm spacing), placed seam gap 0.000 mm, fitted seam gap 0.63 mm, stretch p95 3.7%, 52 band attachments, 0 particles inside the body.
- **Material:** `CottonPetticoat` (estimated, 110 g/m², not calibrated).

## 4. Tuck attachment to the petticoat
- **Kinematic cloth attachments** (`SewnGarment::ClothPointAttachment::kinematic`, the default): each tuck vertex follows the closest petticoat triangle at its exact offset in that triangle's local frame (tangent = first edge, normal = face normal). The drape is reproduced at setup except where the initial-penetration pass has already moved a vertex. Measured: 1 of 172 Nivi tuck vertices is marched 10 mm before its offset is recorded, and `test_layered_outfit` fails on this (`PROJECT_STATE.md` §4).
- **Two-way XPBD attachments** (`XPBDAttachmentConstraintData`, offset along the normal) are implemented but **rejected for the tuck**. The tucked pleat layers sit up to 9 cm out from the petticoat, and the constraint gradient ignores the normal's rotation, which dominates at offsets several times the 2.5 cm triangle size.
  - Measured: 60 m/s particles in the settle.
  - Consequence of choosing kinematic: the petticoat does not feel the saree's weight. Petticoat stretch is reported (p95 13–16% in the motion runs) but carries no saree load.
- **Only the tuck rows are attached** (Nivi: 172 of 3,538 saree vertices; Kandyan: 521 of 5,824). Everything else is free cloth.
- **Layer order and collision:** body, blouse (layer 0), petticoat (1), saree (2), accessory (3). Every layer collides with the body. Petticoat → saree has 5 mm triangle layer collision; blouse → saree has 6 mm. Blouse / petticoat are not paired (they do not overlap). The petticoat is drawn with its own material; the Outfit tab's "Show saree" switch hides the saree for layer inspection.

## 5. Controlled comparison (Accurate, 8 substeps; every metric every frame)
Saree under the blouse is counted in particles, and the limit is 2% of the saree particles (70 for Nivi, 116 for Kandyan).

| Drape / clip | Tuck anchor | Petticoat | Saree p95 | Tuck p95 | Under blouse | Blouse gap | Pallu |
|---|---|---|---|---|---|---|---|
| Nivi Spin | body, filtered (legacy, format v1) | no | 22.0% | 46% | 123 | ≤ 15 | ≤ 0.134 m |
| Nivi Spin | body, framed | no | 27.2% | 16% | 83 | 2.2 mm | 0.117 m |
| Nivi Spin | **petticoat, kinematic** | yes | **20.8%** | 22% | 81 | 1.4 mm | 0.117 m |
| Nivi Spin | petticoat; pallu pin on the blouse | yes | 32.1% | 34% | 169 | 0.6 mm | **0.368 m** |
| Nivi Jump | petticoat, kinematic | yes | 19.4% | 27% | 127 | 1.2 mm | 0.117 m |
| Kandyan Walk | body, filtered (legacy) | no | — | 104% | — | — | — |
| Kandyan Walk | **body, framed** | no | **16.5%** | **17%** | 36 | 16.1 mm | 0.113 m |
| Kandyan Walk | petticoat, kinematic | yes | 25.7% | 29% | 52 | 15.9 mm | 0.113 m |
| Kandyan Squat | petticoat, kinematic | yes | 24.4% | 21% | 21 | 2.0 mm (legacy 17.5) | 0.113 m |

**Defaults chosen from this table:**
- **Nivi:** tuck on the petticoat.
- **Kandyan-inspired:** tuck on the body with framed attachments, the petticoat staying as the underlayer (`SareeTuckConfiguration::anchorToPetticoat`). Its 521 frill-fold tuck vertices follow the soft petticoat skirt as the legs move it.
- **Pallu pin:** on the body (framed). Attached to the nearest blouse triangles it followed the sleeve cap and slipped 0.37 m off the shoulder.

Full results for every clip are in `GENERALIZED_DRAPING_VALIDATION.md`.

## 6. Limitations
- The tuck is held by the petticoat's surface (kinematic), not by friction between petticoat, saree and body; the tucked part inside the waistband is not simulated.
- The petticoat carries no load from the saree (see §4).
- Format version 1 files keep the original body tuck with the 3 mm filter (legacy engine) and reproduce the earlier results.
