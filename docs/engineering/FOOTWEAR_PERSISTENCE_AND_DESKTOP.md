# Footwear: persistence and desktop integration

## File format

Footwear JSON, `"format": "clo3d.footwear"`, **version 2** (`FootwearSerializer`). Version 2 adds `heel` (HeelDesign), `straps` (StrapDesign),
`pose_foot`, `sock_fit.friction_scale`, `fit.footbed_window`, `design.heel_bevel_deg` and `design.toe_spring`. A **version 1** file loads, and the missing
blocks take the product's defaults. A future version (99) or a wrong `format` is refused with a message. Unknown keys are ignored. Per-side fit is kept
(`fit` for the left, `right_fit` for the right), along with L/R visibility (`show_left`, `show_right`), per-region materials and tints, and the sock
style, design and fit.

Embedded in an outfit: the outfit file gains a `footwear` object holding the same JSON. Nothing else in the outfit changes
(`FootwearSerializer::embedInOutfit` / `loadFromOutfit`), and an outfit without `footwear` is unchanged by a load.

`FootwearSerializer::validate(def, why)` runs on every load and on **Apply / rebuild**. It rejects out-of-range fit values, a heel outside 10–160 mm, a
platform not lower than the heel, a heel tip wider than its top, strap counts outside their ranges, and non-finite or out-of-range strap dimensions. An
invalid definition is reported and not built. The previous footwear stays.

## Tests

| What | Where | Result |
|---|---|---|
| Round trip of every product with non-default values (heel, straps, per-side fit, materials, sock) is exact, and re-serialization is byte-identical (deterministic) | `test_footwear_serialization` | pass |
| Version 1 file loads with defaults | same | pass |
| Future version and wrong format refused; unknown keys tolerated | same | pass |
| Embed into an existing outfit file, load back, outfit keys untouched | same | pass |
| Strap system round trip (`back.straps == e.straps`) | `test_footwear_roman` | pass |

## Desktop, verified in the running application (`build-footwear/run/d5.exe`, logs in `build-footwear/logs/m2/persist/`)

| Case | Command | Result |
|---|---|---|
| Outfit with a 70 mm stiletto | `--outfit persist_stiletto70.json` | `Footwear from …: Persistence stiletto 70`; `FOOTWEAR ready kind=stiletto ok=1 adaptation=1 ankle_deg=25.8/23.2 overlay=1`; rc 0 |
| Outfit with a calf gladiator, 3 calf rings, 13 mm straps | `--outfit persist_gladiator.json` | `kind=gladiator_calf ok=1`, no overlay (flat product); rc 0 |
| Outfit with an invalid heel (0.5 m) | `--outfit persist_invalid.json` | `footwear definition: heel height out of range`; app continues, outfit garments load; rc 0 |
| Old outfit with no footwear | `--outfit persist_old_no_footwear.json` | loads, no footwear message, no error; rc 0 |

Captures: `images/footwear/persist_{stiletto70,gladiator,invalid,old_no_footwear}_outfit_load_f5.png`.

**Not verified by automation:** the outfit **Save** button path (`AppShell.cpp` calls `FootwearSession::embedInOutfit` after the outfit is saved) and the
Footwear tab's **Save / Load / Add to outfit file** buttons. Both call the same tested serializer functions, but no automated UI click exercised them.

## Footwear tab (Inspector → Footwear)

Organized product first, then configuration:

1. **Selection**: product (18 kinds incl. None), sock style, class description, size.
2. **Heel** (heeled products only): heel height, top and tip width, forefoot sole, vamp line, "Pose the foot for the heel" (off shows the flat-foot mismatch).
3. **Straps** (strap products only): forefoot straps, crossed instep pairs, ankle rings, calf rings, strap width, ring spacing, heel strap, back stay,
   toe loop, front lacing, buckle.
4. **Apply / rebuild**: validates, then rebuilds in the background (`FootwearBuildJob`, cancellable). Status line with build timings.
5. **Fitting**: length and width adjust, heel / toe / instep / ankle clearance, sole thickness, heel bevel, toe spring, position offset, an independent
   right-foot fit, and the sock's cuff height offset, knit ease and cuff ease.
6. **Materials**: per region preset (leather, suede, patent, textile, rubber, synthetic leather, metal, woven strap, heel resin) and tint. Sock design.
7. **Appearance preview**: camera presets Whole shoe / Toe / Heel / Sole, with show avatar / garment / floor toggles for comparison.
8. **Display**: left / right / sole visibility, collision and measurement overlays, wireframe.
9. **Simulation** (socks): Initialize fit, Simulate / Resume, Pause, Reset; Accurate mode.
10. **Save / load**: footwear file, add to outfit file.
11. **Measurements**: foot measurements and live contact diagnostics.

Captures: `ui_footwear_tab_stiletto_rest_static_f5.png`, `ui_footwear_tab_gladiator_calf_rest_static_f5.png`.

## Command line (automation)

`--footwear KEY --sock STYLE --heel-height MM --flat-foot --footwear-file F --outfit F --footwear-simulate --accurate --sock-stripes N --hide-left-foot
--hide-right-foot --hide-sole --footwear-collision --footwear-measure --footwear-wireframe --footwear-tab --no-garment-contact --orbit YAW PITCH --target X Y
--no-floor --no-avatar`. When a build is installed, the app prints one line
`FOOTWEAR ready kind=… ok=… pose_foot=… adaptation=… ankle_deg=L/R overlay=…`.

## Shared code touched (opt-in, default off)

- `cpp/avatar/MotionController.h`: `setJointOverlay` / `clearJointOverlay` / `jointOverlayActive`. Off unless a heeled product is installed.
- `cpp/rendering/RenderPipeline.h`: `setSurfaceShaderOverride`, used only by `FootwearRenderer` for its own draws.
- `apps/desktop/src/{main.cpp, AppShell.h, AppShell.cpp, ViewportRenderer.h}`, `apps/desktop/CMakeLists.txt`, top-level `CMakeLists.txt`: footwear
  session, tab, floor at the footwear ground, outfit save/load hooks, garment contact hook (`attachGarment`).
