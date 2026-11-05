# Multi-Garment Architecture Audit (2026-11-05)

Audit of the garment pipeline before adding jeans, denim shorts and a blouse, and the module plan that followed
from it.

## Pipeline as found
| Stage | Module | Notes |
|---|---|---|
| Body measurements | `cpp/avatar/BodyLandmarks.h` | Upper-body measurements, waistband girth and hip girth. No crotch height, no leg or trunk girth profile, no natural waist. |
| Pattern | `cpp/pattern/*PatternGenerator.h` | One header per garment. Panels are made of semantic edges, one `Curve2D` per edge (line, Bezier, arc). No polyline curve, so measured width profiles could not form a single edge. |
| Sewing and meshing | `cpp/garment/SewnGarmentBuilder.h` | Generic. Arc-length resampling with equal counts per seam pair, Delaunay meshing, custom `mapping` / `outwardHint` placement, same-panel seams, pairing direction chosen by placement proximity. Garment-independent. |
| Fitting and simulation | `cpp/fitting/GarmentSimulation.h` | Generic XPBD fit (progressive seam closing, gravity ramp, band edges bound once the seams have closed). Garment-independent. |
| Garment factories | `cpp/fitting/AvatarGarments.h` | Tees and skirts in one header, plus `GarmentKind`. |
| Fitting poses | `ProceduralClips` / `MotionController` | Bind (T-)pose, plus an A-pose for set-in sleeves. |
| Rendering | `cpp/rendering/*` | One cloth material for all garments. `FabricRenderMaterial.weaveScale` was passed to the shader but never used. No detail geometry. |
| Desktop | `apps/desktop/src` | Garment radio list, fit and simulate controls, quality, diagnostics; `--garment setin|tee|skirt|aline|shell`. |
| Fabric | `ClothSimSettings` defaults | One set of values (light jersey) for every garment. The calibration framework (`cpp/physics/FabricCalibration*`) is separate and holds no measured fabrics. |

## Gaps that blocked lower-body garments
1. **No lower-body measurements.** Trousers need the crotch height and girth at every depth of the trunk and leg. Added to `BodyLandmarks`:
   - `crotchY`.
   - `GirthProfile trunk` and `leftLeg`: convex-hull girth, centre and half-extents every 1 cm, from exact mesh-plane sections.
   - `naturalWaistY` / `naturalWaistGirth`.
2. **No polyline edge type.** Added `PolylineCurve2D` (arc-length parameterised) so that centre-front/back and inseam edges can follow measured profiles as single edges.
3. **Thigh–thigh contact in the bind pose.** The SMPL inner thighs touch from the crotch down to about y 0.68 (midline clearance under 1 mm, measured), leaving no room for the inseam. Added a second fitting pose, `MotionController::kTrouserFitClip` (both hips abducted 0.25 rad), appended after the existing clips so their indices and names are unchanged.
4. **Band binding only after sewing.** A loose waistband slid about 22 cm down onto the hips during the gravity-free sewing phase. Added the opt-in `FitSettings::bindBandAtStart` (default off: existing garments unchanged).
5. **One fabric for every garment.** Added `cpp/fitting/FabricPresets.h`, which holds estimated presets (simulation plus appearance). The jersey preset equals the previous defaults.
6. **No garment-specific rendering.** Added a procedural weave (`u_WeaveType`, applied only when > 0) and render-only detail geometry (`cpp/fitting/GarmentDetails.h`).

## Module plan (implemented)
| Module | Content |
|---|---|
| `cpp/pattern/TrouserPatternGenerator.h` | Generic 5-panel trouser block (4 leg panels plus waistband, 13 seams) driven by width profiles |
| `cpp/fitting/TrouserGarments.h` | Jeans and shorts styles: width profiles from the body, 3D placement, fitting pose, details |
| `cpp/pattern/BlousePatternGenerator.h` | Blouse block reusing the set-in tee armscye, cap and sleeve |
| `cpp/fitting/BlouseGarments.h` | Blouse sizing, A-pose placement, button-only front opening, details |
| `cpp/fitting/FabricPresets.h` | Estimated fabric presets |
| `cpp/fitting/GarmentDetails.h` | Render-only details embedded in the cloth by barycentric coordinates |
| `cpp/fitting/tests/multi_garment_validation.cpp` | Validation matrix tool |

`AvatarGarments.h` was kept small. It only gained `GarmentKind` values and the `AvatarGarment::fitPoseClip` and `details` fields.

## Preserved
- SMPL pose correctives.
- All 11 ZD_ECN motions.
- Seam closing and the overlap-aware collider.
- The revised skirt and both tees: same factories and settings, so the matrix reproduces their previous results.
- XPBD equations and solver defaults: unchanged. No iteration count, substep count or collision setting was changed.

The changes to shared code are additive and opt-in:
- `bindBandAtStart` (default off).
- A new clip index (appended).
- An unused-before material field.
- New harness metrics.
- The tee generator's `private:` building blocks made public; no code changes.
