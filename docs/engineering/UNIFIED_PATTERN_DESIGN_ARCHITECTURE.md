# Unified pattern design: manual and agentic garment creation on one model (2026-12-04)

This cycle connects free-form pattern design to the verified simulation engine, for the desktop user and for the AI agent, through **one document model and one command layer**. It builds on Gemini's persistent garment document (`GarmentDocument.h`, schema v2) and on the engine bridge and analysis jobs of `PRODUCT_ARCHITECTURE_AND_ROADMAP.md`. No production physics value, offset, threshold, waiver, material estimate or registered construction changed.

## A. Architecture

```
            Desktop (ImGui)                          AI agent (FastAPI + LangGraph)
  PatternWorkspacePanel (mouse, forms)          typed tools: inspect_garment_pattern,
                │                               preview_design_command, apply_design_command,
                │                               create/open/save/undo/compare document, fit,
                │                               analyze motion, render_garment_document
                ▼                                              │  (approval, permissions, jobs)
  SimulationSession::applyDesignCommand                        ▼
                │                               clo3d_engine_cli document_apply_command
                └──────────────┬───────────────────────────────┘
                               ▼
            doc::applyDesignCommand  (cpp/fitting/PatternCommands.h)   ← the ONLY mutation path
                               ▼
            GarmentDocument v3 (GarmentDocument.h)
              pattern (PatternModel.h) · fabric library · scene · revision history
                               ▼  doc::buildGarment
            clo3d::Garment + PanelArrangement  →  SewnGarmentBuilder  →  GarmentSimulation fit / motion
                               ▼
            Renderer (desktop OpenGL): per-fabric visual materials, document scene; --render / "Render image"
```

**One authoritative representation per concept.**

| Concept | Authority | Notes |
|---|---|---|
| Garment identity, revision, history | `GarmentDocument` (Gemini, extended) | Stable `documentId`; every command commits revision + 1 with actor, source, summary and the command itself |
| Free-form pattern geometry | `pat::PatternData` inside the document (`garmentKind "pattern"`) | Pieces with stable-id vertices and edges (straight or cubic Bezier), seam allowance, notches, band flag, internal lines (dart, fold, pleat, marking), grainline, placement |
| Parametric (registered) garments | The document's style parameters + generator (unchanged) | Edited by parameters, never presented as free-form pattern editing; pattern commands are refused with `NOT_A_PATTERN_DOCUMENT` |
| Sewing | `pat::SeamData` (piece, edge) ↔ (piece, edge) | Converted to `clo3d::Seam`; the stitching direction is chosen by `SewnGarmentBuilder` from the 3D arrangement, as for every registered garment |
| Simulation geometry | Built, never stored | `pat::toGarment` → `SewnGarmentBuilder` → `SewnGarment`; construction fingerprint recorded in the document |
| Fabric (visual) | `FabricEntry.visual` | Colour, roughness, sheen, texture asset reference (not embedded), scale, rotation. Render only |
| Fabric (physical) | `FabricEntry.physical` | An ESTIMATED preset id and provenance. Per-piece assignment → per-triangle materials (`ClothSimSettings::materials`), the multi-material path the saree outfit uses |
| Scene / presentation | `SceneSettings` | Camera preset, background, light, output size, avatar visibility. Never read by the solver |

**Why the existing `clo3d::Garment` is the bridge.** The registered generators already produce `clo3d::Garment` (panels with curve edges, seams by edge id) plus one `PanelArrangement` per panel, and `SewnGarmentBuilder` consumes exactly that. Converting the editable pattern into the same types means no new mesher, sewing or solver code. A user pattern takes the same verified path as a registered garment.

**Trade-offs and decisions.**
- **Geometry edits do not re-simulate automatically** in the desktop. A command commits instantly and the 3D garment is marked out of date until "Build & Fit", because a fit takes 25–35 s. Visual-only edits (fabric appearance, scene) update the render immediately.
- **Undo is by document snapshot** (desktop: 64 snapshots; agent: the Python `DocumentStore`), not per-command inverses. Every command is undoable, and there is no inverse logic that could disagree with the forward logic.
- **Multi-command application is atomic** in the engine (`commands[]`): one rejected command leaves the document unchanged.
- **Mesher robustness.** `SewnGarmentBuilder`'s Bowyer-Watson mesher drops boundary segments on exactly symmetric outlines, where boundary and lattice points are cocircular. This was measured on the A-line template: 4 missing segments, while the mirrored front, carrying a round-off asymmetry of about 1e-17 m, meshed cleanly. The shared mesher was **not** changed, because every registered fingerprint depends on it. Instead, `doc::buildGarment` meshes each piece in a slightly rigidly rotated frame chosen by a deterministic per-piece search (0°, 0.37°, 1.13°, …), wraps the placement with the inverse rotation, and rotates the flat mesh and UVs back. Rest lengths are unchanged, and the angles used are recorded in the construction note.
- **Placement is serializable.** Placement is cone or curved plane, positioned relative to measured body landmarks (waist centre and waistband height) rather than through function objects, so it persists and can be edited by commands.

## B. Implemented functionality

### Manual (desktop)
- **New A-line skirt pattern** (sized from the avatar: measured waistband girth + 4% ease; the cone flare clears the measured hip girth) or a **new blank pattern** (Pattern workspace, 2D view).
- **Canvas:**
  - pan (right or middle drag), zoom (wheel), fit view (F);
  - fabric-tinted pieces; colour-coded edges (open grey, sewn green, band blue);
  - dashed seam links, notches, internal lines, grainlines.
- **Editing:**
  - drag a vertex or a whole piece (5 mm snap optional);
  - add a rectangle piece;
  - duplicate, mirror, rotate ±15° or delete a piece;
  - split an edge, join edges by removing a vertex;
  - curve or straighten an edge;
  - set a band edge, add a notch, set the seam allowance.
- **Sewing:** "Sew edges" tool (click an edge, then its partner); remove a seam from the edge panel.
- **Arrangement:** per-piece cone placement (angle, radius, flare, height offset); fit pose (bind, A-pose, trouser).
- **Fabric library:**
  - create a fabric (name, estimated physical preset, colour);
  - edit appearance (colour, roughness) without touching the physical preset;
  - change the physical preset without touching the appearance;
  - assign a fabric to a piece or to all pieces;
  - provenance is always shown as ESTIMATED.
- **Validation panel:** live errors and warnings from the same validator the engine uses.
- **Build & Fit:** builds through `doc::buildGarment` and fits on the avatar (the 3D view shows each piece in its fabric's appearance).
- **Scene and render:** camera preset, background, light; "Render image" writes the 3D scene region (no UI) to a PNG.
- **Save, Open, Undo, Redo:** Gemini's File menu, `Ctrl+S`/`Ctrl+O`/`Ctrl+Z`/`Ctrl+Y`.

### Agent
| Tool | Category | Engine operation |
|---|---|---|
| `create_garment_document` (now `garment_kind: "pattern"`, `template: aline_skirt\|blank`) | MUTATING | `document_create` |
| `inspect_garment_pattern` | READ_ONLY | `document_pattern_view` |
| `preview_design_command` | READ_ONLY | `document_apply_command` with `dry_run` |
| `apply_design_command` (approval required; optional atomic save) | MUTATING | `document_apply_command` |
| `render_garment_document` (job; writes only into the render directory) | LONG_RUNNING | desktop `--project … --render` |
| Gemini's open, save, undo, compare, inspect and parameter tools, fit and motion analysis jobs | as before | as before |

Design commands (shared by both modes):
- **Geometry:** `add_piece` (rectangle or polygon), `delete_piece`, `rename_piece`, `duplicate_piece`, `mirror_piece`, `translate_piece`, `rotate_piece`, `move_vertex`, `insert_vertex`, `remove_vertex`, `set_edge_curve`, `rename_edge`.
- **Construction details:** `set_seam_allowance`, `add_notch`, `remove_notch`, `add_internal_line`, `remove_internal_line`, `set_grainline`, `set_band_edge`.
- **Sewing and fitting:** `add_seam`, `remove_seam`, `set_placement`, `set_fit_pose`.
- **Fabrics:** `create_fabric`, `update_fabric_visual`, `update_fabric_physical`, `rename_fabric`, `delete_fabric`, `assign_fabric`.
- **Scene:** `set_scene`.

### Equivalence

| User action | Manual | Agent | Shared operation |
|---|---|---|---|
| Create garment | New pattern buttons | `create_garment_document` | `doc::createPatternDocument` |
| Draw or edit pattern | Canvas and panels | `apply_design_command` | `doc::applyDesignCommand` |
| Sew pieces | Sew tool | `add_seam` command | same |
| Arrange garment | Placement panel | `set_placement` command | same |
| Select or create fabric | Fabric library | fabric commands | same |
| Simulate | Build & Fit | `fit_garment_on_avatar` / `analyze_garment_motion` jobs | `doc::buildGarment` → `SewnGarmentBuilder` → fit |
| Render | Render image | `render_garment_document` | desktop renderer (scene-region capture) |
| Save, undo, compare | File menu, Undo | save, undo, compare tools | `doc::saveToFile`, snapshots, `doc::diffParameters` |

### Not available (honest list)
- **Grading** (sizes, size tables, grading rules): not implemented.
- **Darts and pleats** are construction markings only. They are drawn and persisted but **not simulated** (no dart intake or pleat folding in the mesh).
- **Cutouts/holes** inside a piece, **folds as hinge constraints**, **seam allowance geometry** in the mesh: not implemented. The allowance is a stored attribute for markers and export.
- **Free 3D dragging** of pieces around the avatar: placement is by parameters, not by gizmo.
- **Converting a registered (generator) garment into an editable pattern:** not implemented. Several generators place panels with closures (sleeve cylinders) that the serializable placement cannot yet represent.
- **Texture images:** the reference is stored and validated as a field, but the renderer does not yet sample fabric image textures (procedural weave and colour only).
- **Multi-layer outfits** (saree, school uniform) stay outside the document; one garment per document.
- **Export:** OBJ of the CAD scene only; no DXF-AAMA or glTF, since round trips are not validated.
- **Live LLM providers:** untested (no credentials); planning was tested with the scripted and mock planners.

## C. User guide

**Manual workflow (desktop).**
1. Open the Pattern workspace (the 2D or split view) and click **New A-line skirt pattern**, or **New blank** and then **Add rectangle**.
2. Edit:
   - drag vertices or pieces;
   - select an edge to split, curve, mark as band, notch or set its allowance;
   - select a vertex to remove it.
3. Sew: choose **Sew edges**, click one edge, then its partner. Green edges are sewn, blue edges are bands; check the **Validation** list (errors block, warnings inform).
4. Arrange: select a piece and set its placement (angle 0 = front, 180 = back; radius; flare; height). Choose the fit pose.
5. Fabrics: **Create fabric** (pick an estimated physical preset and a colour), then assign it to a piece or to all pieces. Appearance edits never change the physics, and physics edits never change the appearance.
6. **Build & Fit**: the garment is built, sewn and fitted on the avatar in 3D.
7. Scene and render: pick a camera, background and light, **Apply scene**, then **Render image** (writes `pattern_render.png` next to the executable).
8. Save with **File → Save Project As…**, reopen with **File → Open Project…**, and undo or redo any edit.

Command-line render: `clo3d_desktop --project FILE.clo3d.json --wait-fit --smoke-frames 3 --view3d --collapse-studio --render out.png`.

**Agent-assisted workflow.**
1. *"Create a new skirt pattern"* → `create_garment_document` (pattern, `aline_skirt`).
2. *"Inspect the pattern"* → `inspect_garment_pattern`: pieces, edge ids and lengths, open edges, seams, fabrics, issues.
3. Proposed edits come back as `preview_design_command` results, with the proposed pattern, issues and construction check; nothing changes.
4. Applying needs approval:
   - `apply_design_command` with `approved=true`, from a DESIGNER or above;
   - from the desktop copilot, use **Approve & Apply**;
   - a multi-command edit is atomic.
5. Fit or analyse with the document: `fit_garment_on_avatar` or `analyze_garment_motion`, with `use_active_document`.
6. Compare and undo with `compare_garment_revisions` and `undo_garment_document_change`.
7. `render_garment_document` renders the saved document. It is refused while the session copy has unsaved changes, so the image always matches the file.

## D. Performance (measured 2026-12-04, development machine; some runs concurrent with a build, so upper bounds)

| Operation | Time |
|---|---|
| `document_pattern_view` (engine CLI, process included) | 132 ms |
| Preview a command, no construction check | 148 ms |
| Preview with construction check (`SewnGarmentBuilder`) | 534 ms |
| Create pattern from template (body landmarks + build) | 0.55–0.84 s |
| Fit of the A-line skirt (1,483 vertices) on the avatar | 25.8 s (unit test); 34.6 s (engine CLI, concurrent build) |
| Desktop: open project, build, fit, render (3 frames), exit | 37 s |
| Saved document (2 pieces, 2 fabrics, scene, 4 revisions) | 8 KB |
| Desktop in-process command (no rebuild) | not instrumented; one validation pass over the outlines (O(segments²) per piece) |

Before this cycle there was no free-form pattern workflow to measure, so no before/after comparison exists. The fit dominates every workflow; the geometry commands are sub-second.

## E. Verification

| Check | Result |
|---|---|
| `test_pattern_design` (new, C++) | **Pass, 35 s.** Covers: the template; dry run vs commit; typed rejections; self-intersection, duplicate point, sewn-edge split and seam-length mismatch rejected with the document unchanged; split, curve, move, join, rotate, mirror, duplicate and internal line; the in-place mirror keeps seams and CCW orientation; visual/physical separation; refusal to promote provenance; fabric in use; persistence round trip; v2 read and upgrade; future schema refused; per-triangle materials; the fingerprint unchanged by visual edits; BoxerBriefs document fingerprint `40462b5dfd4e413a`; fit finite, seam gap 0.000 mm, stretch p95 0.0453, 0 particles inside the body |
| `test_garment_document` (Gemini) | **Pass** (155 checks). One assertion changed: a v1 file now migrates to the current schema (3), not the literal 2 |
| Engine CLI smoke | create → save → apply three commands atomically (fabric, assignment, scene) → saved revision 4. A command with a wrong piece id was rejected with the document unchanged |
| Desktop smoke: `--project` pattern document with `--render` | Exit 0. `PROJECT kind=pattern rev=4 fp=f0c9467ffb975108`, `SMOKE fitted=1 seam_gap_mm≈0 inside_body=0/1442`, `RENDER 808×615`. The image shows the fitted skirt with the front fabric (blue) and the back fabric (red), the document's three-quarter camera and its light background |
| Python: `test_pattern_design_agent.py` (new) + `test_engine_analysis_tools.py` + `test_garment_document_agent.py` | **28 passed, 0 skipped, 76 s** against the phase 11 engine and desktop. Covers the full agent pattern workflow above and a real render job (PNG verified) |
| Full regression | Section E.1 |

### E.1 Full regression

**Build.** `cmake --build D:/clo3d-p11/build -j 6`, all targets including the desktop: rc 0, 2,003 s.

**CTest.** `ctest -E test_backend_client_live_server --timeout 6000 -j 3`.
- The first pass was interrupted at 112 of 128 by a session ending. 105 tests had passed. `test_boxer_briefs_motion_cloth` failed as known.
- Six footwear and accessory tests reported "Timeout" after 249–816 s. Each carries its own CTest `TIMEOUT` of 300 s or more, and normally takes 1–8 s; the machine was stalled or suspended at the time.
- **Every test that had not passed was rerun:** `ctest -R "<23 names>"`, rc 8, 296 s. **22 passed** (including the six above, at 2–9 s each, and the three desktop smoke tests), and 1 failed (`test_boxer_briefs_motion_cloth`, known: stretch over the limit in all 11 clips, `boxer_briefs_failures=11`).

| | Count |
|---|---|
| Registered | 129 (previous cycle 127; new: `test_garment_document` (Gemini), `test_pattern_design`) |
| Run | 128 |
| Passed | **127** (105 in the first pass + 22 in the rerun) |
| Failed | 1: `test_boxer_briefs_motion_cloth` (known; unchanged) |
| Disabled | 1: `test_backend_client_live_server` |
| Genuine timeouts | 0 (the six interrupted tests pass on rerun) |

**Metric equivalence with the previous full run (phase 9).**
- The first pass's detailed log was overwritten by the rerun, so equivalence was checked on the rerun's log plus a fast set run afterwards: `test_trouser_garments`, `test_boxer_briefs_garment`, `test_briefs_garment`, `test_garment_engineering_analysis`, `test_xpbd_cloth`, `test_motion_clearance_report`, `test_body_collision_contacts`, `test_cloth_triangle_collision` (all passed, 108 s).
- Result: **256 METRIC/GATE lines, 0 differences in any non-timing field**. This includes all 11 BoxerBriefs motion gate rows and the registered garment fits and fingerprints.
- The physics metric lines of the other 97 tests in the first pass were not captured, so their outcomes are pass/fail only.

**Python.** `pytest python/tests tests` (`CLO3D_LLM_MODE=mock`, `CLO3D_ENGINE_BIN` and `CLO3D_DESKTOP_BIN` set to the phase 11 build): **490 passed, 0 failed, 0 skipped**, 284 s. The previous cycle reported 483; this cycle adds the pattern agent tests, including a real render job.

## F. Roadmap

| Capability | Status |
|---|---|
| Persistent document, revisions, undo, compare (Gemini) + v3 pattern / fabrics / scene | Implemented and verified |
| Free-form pattern geometry editing (manual + agent, one command layer) | Implemented and verified (C++ and Python tests; desktop UI build and launch smoke; **interactive mouse editing not covered by automated UI tests**) |
| Sewing (edge to edge) and band edges driving the engine construction | Implemented and verified |
| Placement around the avatar (cone / plane, landmark-relative) | Implemented, partially verified (template and command tests; no 3D gizmo) |
| Fabric library with visual / physical separation, per-piece physical materials | Implemented and verified |
| Fabric image textures (sampling in the renderer) | Not implemented (the reference field exists) |
| Scene settings and render (UI button, `--render`, agent job) | Implemented and verified |
| Darts, pleats, folds as simulated construction | Experimental markings only (not simulated) |
| Grading and size tables | Not implemented |
| Registered garment → editable pattern conversion | Not implemented (closure placements not serializable) |
| Multi-layer outfit documents | Deferred |
| Physical material calibration | Blocked by external data (no lab measurements) |
| Live LLM provider verification | Blocked (no credentials configured) |

## G. Repository notes
- **`cpp/tools/engine_cli.cpp` was found corrupted.** Two versions were interleaved and it did not compile. The damage happened after Gemini's last build: the binary is from 2026-11-24 12:49, the source was modified at 13:07. It was preserved as found (`D:\clo3d-p11\preserved\engine_cli.cpp.corrupted-as-found-2026-12-04`, SHA-256 `5269340e…`) and reconstructed with every operation and response field of both versions.
- **`GarmentDocument.h` was damaged by an editing error of mine during this cycle.** A scripted replacement with an empty match interleaved a block between every character. It was recovered exactly by removing the interleaved block; all 82,632 characters were restored, each fragment being a single character. The edit was then reapplied with unique markers. The damaged copy is preserved at `D:\clo3d-p11\preserved\GarmentDocument.h.interleaved-damage-2026-12-04`.
- Build directory: `D:\clo3d-p11\build` (isolated; `D:\clo3d\build`, `D:\clo3d-p8`, `D:\clo3d-p9` untouched).
