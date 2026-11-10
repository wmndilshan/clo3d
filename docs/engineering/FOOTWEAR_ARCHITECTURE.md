# Footwear Architecture

> **Superseded in part (2026-11-08).** Outfit loading **is now wired** (2026-11-08): the desktop outfit Load applies embedded footwear (`FootwearSession::applyFromOutfit`), and outfit Save embeds it. See FOOTWEAR_PERSISTENCE_AND_DESKTOP.md. The "Not wired" paragraph below is the state before that.
>
> Products are now 17 (heels, Roman family, loafer, Mary Jane added). The footwear JSON is version 2. Two opt-in shared hooks were added: `MotionController::setJointOverlay` and `RenderPipeline::setSurfaceShaderOverride`.

A subsystem for socks, flip-flops, slippers, sandals and shoes, independent of the garment engine. It is an engineering prototype: nothing here is validated against footwear manufacturing or biomechanics, and material values are estimates.

## 1. Three physical classes

| Class | Products | Physics | Attachment |
|---|---|---|---|
| Soft | No-show, ankle, crew and knee-high socks | Existing CPU XPBD cloth | Bound at the cuff, retained on the skin elsewhere |
| Rigid | Flip-flops, house slippers, sandals | None: skinned from the pose | Foot joints (sole), skin (straps) |
| Hybrid | School shoes, casual shoes, sneaker-style shoes | None: skinned from the pose | Foot joints (sole and shell), skin (collar, tongue) |

The classes share vocabulary and materials, not behaviour. A rigid sole never becomes cloth particles, and a sock never bypasses the cloth solver.

"Rigid" needs a qualification. The skeleton bends the foot at the ball by up to 60° in the ZD_ECN clips, so a single rigid plate cannot stay under the foot. A sole here is a rigid heel seat and a rigid toe segment joined by a flex zone (`FOOTWEAR_COLLISION_AND_ATTACHMENT.md`).

## 2. Modules

| File | Responsibility |
|---|---|
| `cpp/footwear/FootwearTypes.h` | Kinds, classes, sides, regions |
| `cpp/footwear/FootMeasurement.h` | Foot frame, sections, measurements, surface query |
| `cpp/footwear/FootwearDefinition.h` | Serializable typed configuration: fit, design, per-region materials |
| `cpp/footwear/FootwearMaterial.h` | Physical and render presets, kept separate |
| `cpp/footwear/FootwearGeometry.h` | Sole, strap, tube, frame, stitches, surface grid, field split |
| `cpp/footwear/FootwearFactory.h` | Rigid and hybrid products from those primitives |
| `cpp/footwear/FootwearAttachment.h` | Skin binding modes, pose correctives on worn surfaces |
| `cpp/footwear/FootwearCollision.h` | Fit and contact measures (read-only) |
| `cpp/pattern/SockPatternGenerator.h` | Sock panels, seams, flattening. Body-agnostic |
| `cpp/footwear/SockGarments.h` | Sock sections, rest state, retention, simulation settings, display regions |
| `cpp/footwear/FootwearBuildJob.h` | Background construction |
| `cpp/footwear/FootwearSerializer.h` | Standalone files and embedding in outfit files |
| `cpp/rendering/FootwearRenderer.h` | Draws through the existing `RenderPipeline` |
| `apps/desktop/src/FootwearSession.h` | Per-frame state: pose, sock simulation, diagnostics |
| `apps/desktop/src/FootwearPanel.h` | The Footwear tab |

All are header-only, like the other domains. `clo3d_footwear` links `clo3d_fitting`, `clo3d_rendering` and nlohmann_json.

## 3. Data flow

```text
FootwearDefinition
      |  FootwearBuildJob (worker thread, bind pose, its own collider)
      v
FootMeasurer -> FootwearFactory -> FootwearAssembly (rigid and hybrid parts, skin bindings, ground height)
             -> SockGarments -> SewnGarmentBuilder -> GarmentSimulation.fit -> fitted sock, retention anchors
      |  taken once on the main thread
      v
FootwearSession::advance(dt, motion, body)
      |-- assembly.pose(evaluation, pose, rig)       every frame
      `-- sock: GarmentSimulation.step  (simulating)  or skinned display (paused)
      v
FootwearRenderer::draw -> RenderPipeline::drawMesh
```

## 4. Independence from the garment system

- `FootwearSession` owns its own body collider and sock simulation. It does not use `SimulationSession`'s collider, and `SimulationSession.h` is not modified.
- No solver, collider or threshold code changes. Sock retention uses the solver's existing substep hook. Every existing garment path is unchanged when no footwear is selected, and the floor offset is then 0.
- The shared files take only small hooks (`FOOTWEAR_IMPLEMENTATION_REPORT.md`, section 2).
- Selecting footwear never re-fits a garment. Garments and footwear do not collide with each other (limitation).

## 5. Ground

A sole has thickness, and the avatar's feet rest at y = 0. Rather than lift the skeleton or edit clips, the ground plane of a shod avatar is lowered: `FootwearAssembly::groundY` is below 0, and the viewport draws the floor there (`ViewportRenderer` offsets the floor's view matrix). Cloth floors in garment simulations stay at y = 0, a difference of 2–3 cm that matters only for a hem reaching the floor.

The two template feet stand 2.7 mm apart in height. Both soles rest on one plane, and the higher foot's sole is thicker by the difference.

## 6. Serialization

- **Standalone file:** `{"format": "clo3d.footwear", "version": 1, ...}`.
- **In an outfit:** the same object under the optional key `"footwear"` in an outfit JSON file.

The outfit format is not changed: `SareeOutfit::load` reads only the keys it knows, and an outfit without the key has no footwear. Both directions are tested, including that every other key survives embedding byte for byte in value. Missing fields keep product defaults, unknown enum values fall back, and a newer version is refused.

**Not wired:** `SareeOutfit`'s desktop load does not apply embedded footwear yet. `FootwearSerializer::loadFromOutfit` exists and is tested; the Footwear tab has Save, Load and "Add to outfit file".

## 7. Desktop

The Footwear tab in the Character & Garment Studio window provides:

- **Selection:** product, sock style, size.
- **Fitting:** length, width, clearances, sole thickness, position offset, independent right foot, sock ease and cuff height.
- **Materials:** per-region preset, colour, roughness, texture scale; sock colours and stripes.
- **Display:** left, right, sole, wireframe, collision markers, measurement markers.
- **Simulation:** Initialize fit, Reset, Simulate/Resume, Pause, Accurate/Interactive.
- **Files and measurements.**

Geometry edits apply through "Apply fit" on the background job; appearance edits apply at once. There is no separate material preview view: materials show on the footwear itself.

Automation flags are listed at the top of `apps/desktop/src/main.cpp`.
