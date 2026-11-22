# Accessories architecture

Status: **Designed** and **Implemented** (core, spectacles, wristwatch, ring, necklace, cap). Per-product status labels are in [ACCESSORIES_VALIDATION.md](ACCESSORIES_VALIDATION.md).

The subsystem lives in `cpp/accessories/`: a header-only `clo3d_accessories` INTERFACE library. It depends on `clo3d_avatar`, `clo3d_scene` and `clo3d_geometry` only. It does not include or modify footwear, fitting, garment, rendering, physics or the desktop app.

## 1. Taxonomy

Accessories are not garments. They are not cut from patterns, sewn, or run through the XPBD cloth solver.

| Category | Meaning | Products here |
|---|---|---|
| Rigid | One rigid frame moves all parts | Spectacles, ring, watch case, cap |
| Skinned | Each vertex carries the skin weights at its closest body point; deforms with the skin, no dynamics | Watch strap and buckle |
| Linked (Simulated) | Particles with exact-length constraints and body contact | Necklace chain and pendant |

The category is set per part (`AccessoryBinding`), so one product can mix kinds: a watch has a rigid case and a skinned strap.

## 2. Files

| File | Role |
|---|---|
| `AccessoryTypes.h` | Kinds, sides, anchors, keys |
| `AccessoryGeometry.h` | Procedural kernel: sweeps on rotation-minimising frames, convex extrusion, ellipsoid, box, superellipse. Validation: closed, manifold, consistently oriented, positive volume, no degenerate triangles. |
| `AccessoryMaterials.h` | Material presets with finish codes shared with the footwear shader; `transparent` flag |
| `AccessoryBodyMeasure.h` | Exact plane sections (loops, hull and path perimeter), ray casts, convex hull, offset/resample, minimum enclosing circle |
| `AccessoryAnchors.h` | `HeadLandmarks` (face profile, sellion, brow, ear tops, skull width, head circumference) |
| `AccessoryAttachment.h` | `BodyRegion` (region collider and weight transfer), `RigidBinding` (LBS / surface anchor / support matching), `SurfaceTracker` (attachment error) |
| `AccessoryInstance.h` | `AccessoryPart`, `AccessoryAssembly` (bind-space parts, binding, fit report, trackers) |
| `Spectacles.h`, `Wristwatch.h`, `Ring.h`, `Necklace.h`, `Cap.h` | Product construction and fit |
| `AccessoryDefinition.h` | Serialisable definition: kind, side, visibility, placement, per-kind parameters, three material slots |
| `AccessoryFactory.h` | `AccessoryFactory::build` and `WornAccessory::update` (the runtime) |
| `AccessorySerializer.h` | JSON persistence, standalone and embedded in an outfit |
| `cmake/IsolatedBuildHook.cmake` | Adds the module without editing the root `CMakeLists.txt` (§9) |

## 3. Definition, instance, assembly

- **`AccessoryDefinition`** holds parameters only: no geometry, no simulation state.
- **`AccessoryFactory::build(definition, bindBody, rig)`** measures the avatar, constructs geometry in bind space, fits it, and returns a `WornAccessory`. That contains the `AccessoryAssembly`, a contact `BodyRegion`, and the chain state for necklaces.
- **`WornAccessory::update(eval, posedBody, dt)`** runs once per frame after the avatar's `MotionController` has advanced. `posedBody` is the skinned body with pose correctives (`MotionController::deformMesh`).
  - Rigid and skinned parts are a pure function of the pose.
  - The necklace is stepped, and its state persists.

Coordinates: bind space is the SMPL T-pose, in metres, with +Y up, +Z forward and +X the avatar's left.

## 4. Anchor availability (measured)

Every anchor is derived from the bind-pose surface by an explicit measurement. None adds a joint.

| Anchor | Derivation | Availability on SMPL | Notes |
|---|---|---|---|
| Nose bridge (sellion) | Midline ray-cast profile at x = 0. The first height ≥ 1 cm above the nose tip where the dorsum slope flattens to \|dz/dy\| < 0.15 | Available: y 1.6184, z 0.1121 | The template has no nasal-root concavity, so "deepest point" is undefined (Research §1.2) |
| Brow | Most forward profile point 0–3 cm above the sellion | Available | Stands only 0.3 mm proud |
| Ear tops (L/R) | Highest height whose lateral surface stands > 4 mm proud of the skull (lateral ray casts over z ∈ [−5, 4] cm) | Available: y 1.606 / 1.605 | Coarse ear, about 1 cm protrusion |
| Head band line | Tilted plane section of the head above the brow | Available: hull 568 mm | |
| Wrist (L/R) | Plane section perpendicular to elbow→wrist, 25 mm proximal of the wrist joint, convex hull. Dorsal side = +v (palms down in the T-pose) | Available: 163 mm | Skin blends elbow 0.80 / wrist 0.19 |
| Ring finger (L/R) | Hand-axis section 34 mm past the hand joint; exactly 4 closed loops required; 3rd from the thumb side (+Z) | Available | Fingers are not articulated (§8) |
| Neck base | Neck section 4 cm above the Neck joint (chain start only); the chain then rests by contact | Available | |
| Ear lobe | — | **Not established** | Earrings deferred |
| Finger joints | — | **Absent** | No ring follows finger bending; none exists |

## 5. Attachment

`RigidBinding` has three modes. Each is a pure function of the pose:

1. **LBS.** The origin is skinned with the skin weights at the anchor. The rotation is the same weights' normalised quaternion blend of joint rotations. Used when no posed body is supplied.
2. **Surface anchor.** The origin is the posed body's own surface point at the anchor (render-vertex triangle and barycentric weights), so it includes SMPL pose correctives.
3. **Support matching** (takes precedence when there are ≥ 3 supports). This is the least-squares rigid transform of the accessory's support skin points from the fitted body to the posed body, after Müller et al. 2005. The rotation is extracted iteratively (Müller et al. 2016), starting from the joint-blend rotation.
   - Spectacles: both pad contacts, both ear rests, the sellion.
   - Watch: skin under the case centre and its 12/3/6/9 edges.
   - Ring: four directions at both band edges.
   - Cap: eight band points.

Why support matching: measured on spectacles in all 11 clips (Motion Matrix §2).

| Mode | Spectacles max penetration | Max support residual |
|---|---|---|
| LBS (plain-LBS body, diagnostic) | 0.00 mm | 2.30 mm |
| LBS (body with correctives) | 2.33 mm | 4.30 mm |
| Surface anchor at the sellion | 1.68 mm | 4.46 mm |
| **Support matching** | **0.38 mm** | **2.39 mm** |

SMPL pose correctives deform the face non-rigidly. A frame tied to the joint, or to one skin point, cannot sit on a nose and two ears at once; the best rigid fit to those three supports can.

**Skinned parts** (watch strap and buckle) carry per-vertex weights transferred from the closest forearm point, as footwear straps do.

**`SurfaceTracker`** pairs an accessory point with the skin point under it in the fitted state. Its error is the displacement of the accessory point relative to that skin point, expressed in the accessory frame. Under support matching, the trackers sit at the supports, so the error is the residual that no rigid frame can remove. Body penetration over every vertex is the independent check.

## 6. Necklace construction choice

Two approaches were compared:

| | Procedural drape curve | Particle chain (chosen) |
|---|---|---|
| Responds to motion | No (pose-attached curve) | Yes (gravity, inertia, contact) |
| Link integrity | Exact by construction | Exact-length constraints; measured strain ≤ 0.5 % settled |
| Body penetration | Must be designed out per pose | Contact push-out every sub-step against the interpolated deforming body |
| Cost | Negligible | ~76 particles × 8 sub-steps × 12 iterations per frame |

A full rigid-link simulation (6 DOF per link) was not built. Links are far shorter than the drape's radius of curvature, so a point chain keeps the same shape. Links are drawn as oval tori along consecutive particles, alternating by 90°.

The loop is closed and **nothing is pinned**: it is held only by contact. Follow-the-leader was rejected because a closed contact-held loop has no root. The pendant is one extra particle on a bail constraint.

## 7. Materials and rendering

Material presets are visual approximations for the existing preview renderer. Finish codes match the footwear surface shader, so integration can reuse that registered shader without new or changed shaders.

| Surface | Status |
|---|---|
| Acetate, steel, gold/silver/rose colour, leather, rubber, cotton twill, dial | Opaque finishes; renderable |
| Lenses, watch crystal, gemstone | Built and measured; `renderable = false`, `transparent = true`. The renderer has no blending, so they are not drawn by default. |

No physically accurate metal, optical glass or gem refraction is claimed.

## 8. Collision and fit per product

| Product | Requirement | Mechanism |
|---|---|---|
| Spectacles | Head/face clearance, stable temples | Front depth binary search to `frontClearance`; pads on nose flanks; temples pushed out to `templeClearance`; support matching |
| Watch | Wrist fit, strap containment | Case lift binary search to `caseClearance`; strap on the offset wrist hull, pushed out at centre and both edges; buckle on the strap's outer face |
| Ring | Finger fit | Minimum enclosing circle of three finger sections plus clearance (ISO 8653 size reported) |
| Necklace | Neck/chest contact, continuity | Contact push-out with friction, exact-length links |
| Cap | Head clearance | Crown = scalp above the band plane + ease (ray casts); sweatband inside the band |

Accessories are **not** layered against each other (Validation §7: cap vs spectacles in the combined outfit).

## 9. Build integration

The root `CMakeLists.txt` is shared with other workstreams, so it was not edited. The isolated build uses:

```
cmake -S . -B build -DCMAKE_PROJECT_CLO3DPlatform_INCLUDE=<repo>/cpp/accessories/cmake/IsolatedBuildHook.cmake
```

The hook adds `cpp/accessories` right after the root `project()` call (CMake does not allow a deferred `add_subdirectory`). In that mode only, the accessory targets get the root's C++20, `CLO3D_ASSET_DIR` and static-runtime options. Integration replaces the hook with one line in the root file ([ACCESSORIES_INTEGRATION.patch](ACCESSORIES_INTEGRATION.patch)).

## 10. Persistence

The accessories object is `{"format": "clo3d.accessories", "version": 1, "items": [...]}`, standalone or under the optional outfit key `"accessories"`. The `clo3d.saree_outfit` v1/v2 reader ignores unknown keys, so legacy files are unaffected.

- Missing fields take the product defaults.
- A malformed item is skipped with a warning; the other items still load.
- A newer version is refused as a whole.

Tested in `test_accessory_serialization`.

## 11. Desktop integration (designed, not applied)

The proposed integration is an **Accessories** tab in the Character & Garment Studio, with groups for Eyewear, Watches, Rings, Necklaces and Headwear (Bracelets and Earrings when built). It would hold a `std::vector<WornAccessory>` in `SimulationSession` and call `update()` after `MotionController::advance` and `deformMesh`.

A renderer would draw renderable parts in their own slot range, using the footwear surface shader's finish model. The shared files (`AppShell.cpp/.h`, `main.cpp`, `ViewportRenderer.h`, `RenderPipeline.h`, `MotionController.h`) were **not** modified. See [ACCESSORIES_IMPLEMENTATION_PLAN.md](ACCESSORIES_IMPLEMENTATION_PLAN.md) §4.

## 12. Second session (2026-11-12): layering, bangle, preview, corrections
All earlier sections stand except where this section corrects them.

### 12.1 Layering (`AccessoryLayering.h`)
**Measurement.** Every accessory part is a closed, consistently oriented mesh. Accessory-to-accessory penetration is therefore measured with the exact pseudo-normal signed distance (`TriangleMeshDistance`):

- every pair of worn accessories, every pair of their parts whose bounding boxes come within 10 mm, in both directions;
- it reports minimum distance, deepest penetration, intersecting part pairs, penetrating vertices, and query counts.

**Monitor (per frame).** Distance structures of rigid parts are built once in bind space, and query points are mapped through the inverse of the accessory's rigid transform, which is exact. Skinned and simulated parts are rebuilt when bounding boxes are near.

**Limitation:** an edge-on-edge crossing with no vertex of either part inside the other is not detected.

**Resolution by fit priority** (`AccessoryFactory::buildOutfit`, `AccessoryLayering::buildOutfit`). Each product keeps its own body fit; nothing is deformed silently.

| Pair | Rule | Recorded as | Notes |
|---|---|---|---|
| Spectacles → cap | Spectacles are fitted first. The cap gets the spectacles' temple, hinge and end-piece vertices as obstacles, and its band and crown take extra ease near them: `templeChannelDepth` 8 mm, fading over `templeChannelWidth` 16 mm. | Cap fit value `temple_channel_max_extra_ease` | Inactive when no obstacle is within the channel width (the default cap measures 0). |
| Watch → bangle (same wrist) | If they are closer than `minFitClearance` (3 mm), the bangle moves toward the hand in 1 mm steps, at most 10 mm. | `layering_shift_toward_hand`, or `layering_unresolved` = 1 | The bangle's geometry is otherwise unchanged. |
| Brim × frame front | No rule. A channel cannot fix it; it needs a higher cap. Reported only. | — | Occurs with a cap band ≤ 10 mm above the brow at 6° (Validation §10.3). |

### 12.2 Rigid bangle (`Bracelet.h`, kind `bangle`)
- **Opening** = max(hand-passage girth / 2π, wrist containment radius) + clearance. The hand girth is the palm-section hull perimeter, with the thumb excluded where it is a separate loop. That follows bangle-sizing practice (hand circumference / π; Research §5.1).
- **Hang:** it rests on the top of the wrist under gravity (bind pose).
- **Binding:** rigid, support-matched to 8 forearm points. **It does not slide or swing.**
- **Not built:** the linked (chain) bracelet. The necklace chain costs about 7 ms/frame, so adapting it needs a cheaper contact path first (§12.4).

### 12.3 Changes to existing products
Each change is a parameter, so the earlier geometry stays reproducible.

| Product | Change | Parameter (default; old behaviour) |
|---|---|---|
| Spectacles | The drop behind the ear hugs the head (pulled in ≤ 20 mm); total temple length is preserved | `templeHug` (true; false = straight drop) |
| Watch | Strap leaves the lugs tangentially; centre line is the convex hull of the offset wrist outline plus the lug points (tensioned strap) | `lugLeadOut` 6 mm; `strapSmoothing` (true; 4 mm + false = original) |
| Cap | Sweatband is a closed band following the scalp, 30–90 % of the band ease off it (it used to be a vertical extrusion that came out through the crown) | — (construction fix) |
| Cap | Brim root raised by the brim thickness (the underside used to sit 0.04 mm from the forehead) | — |
| Cap | Default band tilt 12° → 6° | `bandTiltDeg` |
| Cap | Temple channel | `templeChannelDepth`, `templeChannelWidth` |
| Ring | A gemstone with a transparent material is no longer drawn (consistent with lenses and crystal) | — |
| Necklace | Optional contact neighbourhood | `contactRadius` 0.22 m (0 = whole segments) |

`BodyRegion::build` gained an optional bind-space sphere, so the necklace's own collider contains only body triangles within 220 mm of the Neck joint.

### 12.4 Necklace cost, measured breakdown
This corrects §6 and Motion Matrix §3.5, which said the per-sub-step collider refit "dominates". Per frame, profiled in isolation:

| Contact region | Triangles | Interpolation/refit (16 sub-steps) | Closest-point queries (1,232) |
|---|---|---|---|
| Whole segments | 4,620 | 2.7 ms | 1.4 ms |
| 0.22 m sphere (default) | 3,492 | 1.8 ms | 1.2 ms |
| 0.15 m sphere | 1,135 | 0.7 ms | 1.2 ms |

Body operations are about 3 ms of the about 7 ms. The rest is the 80 × 16 Gauss–Seidel sweeps and the link-mesh rebuild.

The 0.15 m sphere is **not** used: the chain moves up to about 130 mm from the Neck joint. With 0.22 m the chain stays at least 41 mm inside the boundary in every clip; the harness gates that at > 20 mm. Penetration is measured against the full, unrestricted region.

### 12.5 Visual review tool (`tests/AccessoryPreview.h`, `tests/accessory_preview.cpp`)
An accessory-local software rasteriser:

- orthographic, z-buffered, per-pixel normals;
- two-sided Lambert shading, plus a Blinn–Phong highlight for the metal finish;
- 2× supersampling; its own PNG writer;
- deterministic; no OpenGL; no shared renderer code touched.

It is **not** the desktop renderer: no shadows, environment or transparency, and a different shading model. Images show shape, placement and contact, not final appearance.

Transparent parts (lenses, crystal, gem) appear only in inspection views, in a flat blue that is labelled as an inspection colour.

## 13. Desktop UI and application integration

The accessories subsystem is integrated directly into the CLO3D desktop application without altering existing garment or footwear solvers:

1. **`AccessoriesSession` (`apps/desktop/src/AccessoriesSession.h`)**:
   - Manages the active outfit's definitions (`definitions_`), constructed instances (`worn_`), and editor working definition (`workingDef_`).
   - `apply(defs)` builds the complete layered outfit via `AccessoryFactory::buildOutfit` against the SMPL avatar mesh and rig.
   - `advance(dt, motion, body)` updates all rigid and skinned frames and steps dynamic necklace chains every frame.
   - `syncAppearance()` propagates material preset and color overrides directly to active parts with zero rebuild latency.
   - Persistence roundtrips via `saveDefinitions`, `loadDefinitions`, `embedInOutfit`, and `applyFromOutfit`.

2. **`AccessoriesRenderer` (`cpp/rendering/AccessoriesRenderer.h`)**:
   - Dedicated renderer class integrated into `ViewportRenderer`.
   - Draws worn accessory part meshes across slots 200..289 using `RenderPipeline::drawMesh`.
   - Shares the registered `FootwearSurfaceShader` surface shader override to render finishes (metal, acetate, leather, twill) without adding new shader programs.
   - Optional surface tracker visualization on slot 295.

3. **`AccessoriesPanel` (`apps/desktop/src/AccessoriesPanel.h`)**:
   - Hosted under the `Accessories` tab in the `Character & Garment Studio` window.
   - Interactive outfit table with item selection, visibility toggles, and deletion.
   - Full parameter editors for all 6 kinds (`Spectacles`, `Wristwatch`, `Ring`, `Necklace`, `Baseball Cap`, `Bangle`) with bounded slider ranges.
   - Placement editor (offsets and rotations in bind space).
   - Material slots (Primary, Secondary, Tertiary) with preset selection and base color overrides.
   - Camera framing shortcuts (`Head`, `Chest`, `Left Wrist`, `Right Wrist`, `Hand`).
   - Display toggles for wireframe, surface trackers, collision markers, and transparent parts.

4. **Desktop CLI & Automation**:
   - `--accessories-tab`: Opens directly to the Accessories studio tab.
   - `--wearable-accessory <kind>`: Automatically builds and wears the specified accessory on launch (also supports `--accessory <kind>` for wearable kinds).
   - `--accessories-file <file>`: Loads standalone accessories JSON at startup.
   - Automated test `desktop_accessories_smoke`: headless 3-frame validation in CTest.
   - Headless unit integration test `test_accessory_ui_integration`: validates full lifecycle, layering, appearance sync, motion advance, and persistence roundtrips.

5. **Transparency & Material Deferral**:
   - Order-independent transparency (OIT) and refraction are not yet supported in the current forward OpenGL `RenderPipeline`.
   - Drawing transparent parts (spectacle lenses, ring gemstones) with the opaque footwear surface shader produces visually incorrect opaque blocks.
   - Guard: `AccessoriesRenderer` enforces `if (!p.renderable || mat.transparent) continue;`, safely omitting transparent parts from the opaque drawing pass.
   - In `AccessoriesPanel`, selecting a transparent preset (`LensClear`, `LensTinted`, `Gemstone`) displays an informational notice (`[!] Deferred: Transparent material requires OIT`), and the legacy `Transparent Parts` checkbox is cleanly disabled with an explanatory tooltip.
   - Material choices remain fully preserved in saved definition data.

