# Garment Library: Architecture Assessment

Status on 2026-11-10. This is an assessment of the existing garment pipeline before new garment families are added. It describes the code as inspected; it does not propose a new framework.

## 1. The existing pipeline

Every garment in the repository goes through the same path:

| Stage | Where | What it provides |
|---|---|---|
| Pattern | `cpp/pattern/*PatternGenerator.h` → `Garment` (panels, named edges, seams) | 2D panel outlines from parameters (often body measurements) |
| Sizing | `cpp/avatar/BodyLandmarks.h` (girth profiles, waist/crotch heights), `cpp/fitting/BodyMeasurements.h` | Body-derived widths; ease is applied per garment |
| Arrangement and sewing | `SewnGarmentBuilder::build(pattern, arrangements, spacing)`: `PanelArrangement` per panel (a 2D→3D mapping and an outward hint) | `SewnGarment`: flat and placed meshes, sewing pairs, `edgeVertices`, `vertexPanel`, layers, attachments |
| Fit | `GarmentSimulation::setupSewn` + `fit(FitSettings)` in the garment's fitting pose (`fitPoseClip`) | Band edges (elastic waist), seam closing, a rest state |
| Simulation | `GarmentSimulation` (CPU XPBD), `ClothSimSettings` per garment | Per-garment settings: thickness, iterations, collision mode, layer pairs, attachments, contact groups, friction reference |
| Materials | `FabricPresets.h` (10 estimated presets), `ClothSimSettings::materials` + `SewnGarment::triangleMaterial` | Density, stretch and bending stiffness, friction per triangle |
| Render | `GarmentDetails` (render-only seams, stitches, discs, strips), `ClothRenderer`, `CharacterShaders` | Physics and render state kept separate |
| Product | `AvatarGarment` (`AvatarGarments.h`) + `GarmentKind` | One struct per garment: pattern, sewn mesh, fit settings, sim settings, details, fit pose |
| Desktop | `SimulationSession::selectGarment` (fit clip, default fabric, factory per `GarmentKind`), `AppShell` Garment tab, `main.cpp --garment` | Selection, simulation, screenshots |
| Persistence | `SareeOutfit` JSON (v1/v2) only | **Single garments are not persisted.** Garment kind and configuration are not saved. |
| Validation | `MotionClothHarness.h` (`Limits`, `run`, `printResult`), `test_new_garment_motion_cloth <garment>`, garment-specific tests | Every frame of all 11 ZD_ECN clips, Accurate gated, Interactive reported, named waivers per metric |

## 2. Reusable blocks that already exist

- **Trouser block** (`TrouserPatternGenerator`, `TrouserStyle`, `TrouserGarments`): five panels (4 legs + waistband), body-measured width profiles, elastic waistband fit, the inseam rule for shorts.
  - Boxer shorts are a new style on this block (section 4).
  - Swim shorts, salwar and military trousers are candidate styles. Salwar needs gathered or very loose leg profiles and a cuff; military trousers need pockets as extra panels.
- **Bodice blocks:**
  - Blouse (`BlousePatternGenerator`, 5 panels, set-in sleeves, plackets).
  - Saree blouse (configurable style).
  - Fitted and set-in tee blocks.
  - Candidate bases for the tank top, long-sleeve shirt, tunic, kameez and military shirt.
- **Skirt blocks:** A-line, half-circle and the uniform's gathered skirt. Gathering exists in the uniform: the skirt waist is longer than the bodice hem, distributed along the seam. Candidate bases for long frocks and dresses.
- **Draped textiles** (`DrapedTextile`, `DrapePrimitives`, `SareeDrape`): rectangular cloth with attachments, tucks and wrap paths. These are the base for the lungi, dupatta, hijab and shawl. The dupatta and shawl already exist.
- **Layered garments:** `ClothCollisionConfig::layerPairs` (one `SewnGarment` with layers), `SareeOutfit` (one simulation, several garments). These are the base for the layered outfit requirements.
- **Kinematic cloth attachments** (`SewnGarment::clothAttachments`, the tie knot and the optional tie clip). Candidate for accessories such as belts and clips.

## 3. Gaps found

| Gap | Needed by | Note |
|---|---|---|
| Close-fit and high-stretch acceptance | Briefs, boxer briefs, swimwear, camisole | The stretch limit (p95 ≤ 20%) measures all elongation. A negative-ease garment is stretched by design, so it would need a separately documented limit, such as stretch beyond the intended pre-tension. This has not been designed. |
| Anisotropic stretch | Swimwear (2-way/4-way stretch) | `FabricPreset` has a single stretch stiffness. No warp/weft distinction exists in the XPBD materials. |
| Briefs-style leg openings | Briefs, swim briefs | The trouser block's leg is a tube below the crotch. Briefs need a leg opening along the crotch curve and a gusset panel: a new block. |
| Single-garment persistence | Every new garment | Only saree outfits serialise. |
| Family-specific UI controls | Every new family | The Garment tab is a radio list of `GarmentKind`. Only the uniform and the saree have configuration panels. |
| Head coverings | Hijab, niqab, burqa | Cloth-on-head draping and face openings have not been tested on the SMPL head. Hair is not modelled. |
| Footwear integration | Military boots | It lives in a separate worktree (`D:\clo3d-footwear-worktree`, not touched). |

## 4. Decision for this phase

No generic framework is added. The first new garment, boxer shorts, is a `TrouserStyle` on the existing trouser block. The style gained two fields whose defaults reproduce jeans and shorts exactly:

- `fabric`: the preset applied, Denim by default;
- `jeansDetails`: whether to draw the denim render details.

This follows the rule in AGENTS.md: new behaviour is opt-in, and defaults reproduce the old results. Shared abstractions (close-fit limits, anisotropy, persistence) are listed in section 3. Each should be added only when two families need it and a measurement justifies it.

## 2026-11-10 (later): close-fit measurement and directional stretch

**Added: a reported fitted-state stretch metric.** `MotionClothResult::worstFitP95`, printed as `stretch_fit_p95_worst` at the end of every motion `METRIC` line by `printResult`, is edge elongation relative to the garment's fitted state (the start of the run), not its flat pattern. It is **never gated**, and `Limits` and `within()` are unchanged.

It is the prerequisite for close-fitting garments. A negative-ease garment holds intended tension at rest, which the gated flat-pattern metric counts as stretch. The fitted-state metric isolates what the motion adds.

On the existing boxer and denim shorts, the two metrics differ by 0–2 points: those fits hold little tension (GARMENT_LIBRARY_UNDERWEAR.md).

A gate based on it for close-fit garments is **not** defined. That needs its own documented limit, decided with the first close-fit garment.

**Directional stretch: assessed, not implemented.** Materials reach the solver in one place, `GarmentSimulation`'s per-triangle material pass. It re-derives each edge's compliance as `L² / (k · A)` from the adjacent triangles' single `stretchStiffness`, so stretch is isotropic.

The smallest extension, opt-in and with defaults reproducing today:

- `PhysicalMaterial::weftStiffness` (≤ 0: isotropic, the default);
- a per-panel grain direction in the flat pattern;
- per edge, `k(θ) = k_warp cos²θ + k_weft sin²θ` from the edge's flat-pattern angle θ to the grain, used in that same pass.

There would be no change to the XPBD equations, defaults or GPU path. It should be built and measured with the first stretch garment (swimwear or briefs), not before.

## 2026-11-10 (briefs): a dedicated briefs block

The first close-fitting garment uses a **new block**, `BriefsPatternGenerator` (`cpp/pattern/`), not the trouser block. It has six panels: front, back, crotch gusset, waistband and two leg bindings, joined by 15 seams. The garment is `BriefsGarments` (`cpp/fitting/`). Details: BRIEFS_IMPLEMENTATION_AND_VALIDATION.md.

Reusable findings:

- **Straight bindings on curved edges:**
  - The builder resamples every edge into ceil(L / 0.85 s) equal-arc chords, so a curved edge is sewn shorter than its curve length.
  - Straight bindings must take the *resampled* length (`BriefsPatternGenerator::resampledLength`), or the seam is mismatched by over 1 mm.
  - Narrow closure seams (16 mm) can pair top to bottom, because the builder pairs by 3D distance. Their ends must be placed coincident.
- **Additive landmark:** the trunk's sagittal midline (`BodyLandmarks::midFrontZ` / `midBackZ`, the section at x = 0). Nothing else reads it.
- **Close-fit band:** an elastic band can be bound on the body (`FitSettings::bandMaxOffset` = cloth thickness, garment-scoped) instead of where it was placed.
- **Fitted-state metric:** `fitStateStretchP95` is factored out of `run()` and unit-tested (`test_motion_metrics`). Measured on the briefs, it can exceed the flat-pattern metric, because slack fitted edges are straightened by the motion. It measures change from the fit, not tension, so **it is not used as a gate** (it stays reported).
- **Directional stretch: still not implemented.** It is not necessary:
  - the solver is close to inextensible per projection (estimated 99.45% of an edge's violation removed per projection at 1500 N/m);
  - a 20× stiffness change on the briefs moved Dance turn's stretch p95 non-monotonically, by a few points;
  - so a 2–4× warp/weft ratio is not a predictable lever.
  - The design in the section above remains the proposal for when measured anisotropic data exists.
- **Limitation found:** with this solver and the estimated presets, a negative-ease garment has no stretch reserve for the motion. The briefs are therefore fitted with small positive hip ease. A true negative-ease elastane knit is not represented.

## 2026-11-11: shared placement for derived blocks

Both extractions are bit-identical for the existing garments (fingerprints in BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md):

- **`TrouserGarments::arrangements(L, style, block)`** returns the five trouser panel arrangements. A leg mapping covers its whole pattern frame, so derived blocks can reuse it with their own panel outlines. The boxer briefs use it: trouser panels with the crotch corner cut for a gusset.
- **`BriefsGarments::Placement`** holds the briefs body placement, `legOpening` and `toFitPoseLeg`. It was used by the superseded boxer briefs tube.

**Lesson recorded:** a garment part sewn to a diagonal opening must be shaped to the body below the opening. A straight-topped tube hung from the briefs leg opening could not fit the thigh.

## 2026-11-12: gusset outline as a pattern option

`BoxerBriefsBlock::gussetTipWidth` is an experimental pattern option (default 0, off):

- It splits each leg panel's straight gusset cut into two sewn edges (edge 432 for the short end piece, 431 for the side) without changing the panel outline.
- The gusset becomes a hexagon whose ends are each two collinear sewn edges (451–454), so the crotch seam ends at the middle of a gusset end.
- With the option off, the build is bit-identical to before (fingerprint `c47af73500963583`). The shared trouser placement (`TrouserGarments::arrangements`) was not changed.
- The option was measured and rejected (BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 6). It is kept as a reproducible experiment.

## 2026-11-12 (latest): boxer briefs centre waist extension

`BoxerBriefsBlock::centreFrontExtension` / `centreBackExtension` (default 1.5 / 2.5 cm) raise the leg panels' waist edge toward the centre, beyond the trouser block's centre-back raise:

- **Waistband:** `BoxerBriefsPatternGenerator::waistband` now takes the block and sizes its four lower segments from `BoxerBriefsBlock::waistEdgeLength`, so the waist seams stay matched.
- **Shared code:** the shared trouser block and placement (`TrouserGarments::arrangements`) are unchanged. They place the raised pattern region above the waist line, and the band is placed and bound as before. The added panel length therefore becomes centre-path length rather than moving the waistband.
- **Previous construction:** with both extensions 0, the build is bit-identical to it (`c47af73500963583`).
- **Gap this exposes:** the trouser block gives the centre no rise beyond a fixed centre-back raise. For close-fitting garments, the crotch length must be checked against the body (BOXER_BRIEFS_IMPLEMENTATION_AND_VALIDATION.md section 10). The jeans, shorts and boxer shorts were not changed.
