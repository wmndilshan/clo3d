# CLO3D Atelier: product assessment, architecture decision and roadmap (2026-11-23)

This document assesses CLO3D Atelier against the goal of a professional apparel design, simulation and agent platform, records the architecture decision taken in this cycle, describes the vertical slice that was implemented, and sets the roadmap. Numbers are measured; where something is not implemented it says so.

## A. Product assessment: what the software is today

CLO3D Atelier is an **engineering prototype with a verified simulation core**. It is not yet a design product.

| Area | What actually exists | Assessment |
|---|---|---|
| Cloth simulation (C++) | CPU XPBD with stretch, bending, sewing and attachments; overlap-aware body collision with friction; triangle-layer and self-collision; per-triangle and orthotropic materials; every-frame motion validation on 11 SMPL clips; CPU reference-equivalence tests | **Strongest part.** Verified as software (registered tests, reference equivalence, metric audit). Not physically validated |
| Garments that simulate | Tee, set-in tee, blouse, jeans, shorts, boxer shorts, briefs, boxer briefs, skirts, school uniform, saree outfits. Each is a C++ **pattern generator** (parametric code), sewn by `SewnGarmentBuilder` | Real and tested, but a garment is **code**, not a document. A user cannot create or edit one in the application |
| Avatar | SMPL neutral body, LBS with pose correctives, 11 motion clips, BVH import | Works. Not validated against human measurements; self-overlaps (arm in torso up to about 70 mm; see the phase 9 report) |
| 2D pattern editing | `PatternEditor` (ImGui view) over the CAD scene model (`AppState::activeGarment`: panels, seams, darts, pleats, notches), `CommandHistory` with undo | **Disconnected.** The CAD model is not the model the simulator uses. Editing it does not change any simulated garment |
| Project persistence | `ProjectFile::save` writes only the name and schema version | **Missing.** No design can be saved and reopened |
| Materials | Estimated fabric presets; a provenance-aware lab CSV importer (`FabricCsvImporter`, SHA-256, replicate aggregation); no production loader | Correct about provenance; no measured data exists |
| Analysis | Per-frame stretch, penetration, depth and seam-gap metrics with gate margins; geometric clearance diagnostics (phases 8 and 9) | Strong for engineering, but only in test harnesses. Users could not run them until this cycle |
| Rendering and export | OpenGL skin and cloth shaders, saree pattern engine, screenshots; OBJ export of the CAD mesh | Adequate for inspection. No validated round-trip formats |
| Python control plane | FastAPI, a LangGraph agent with typed tool schemas, permission categories, approval gate, job manager with cancellation and real progress, audit log | **Well governed, but mostly not connected to the real engine.** Before this cycle only t-shirt CAD generation and meshing reached the C++ engine. The "simulation" tools drove a separate prototype NumPy solver (`python/physics/cpu_xpbd_solver.py`) whose results have nothing to do with the verified engine |
| Desktop | Ten workspaces (Design, Pattern, Simulation, Avatar, Material, Render, Production, AI Copilot, Review, Engineering); live simulation of the built-in garments; accessories and footwear studios | Usable as a demonstrator. The AI Copilot showed long-running jobs as "Done" and never followed them |

**Distance to a professional product.** The simulation core is far ahead of the design workflow around it. Three gaps dominate:
1. **There is no garment document.** A garment is not a persistent, editable object: patterns are code, the CAD scene is a separate model, and project files are empty.
2. **The agents did not operate the real application.** Their simulation answers came from a different solver.
3. **Engineering analysis was only available to developers** (test executables and diagnostics).

## B. Architecture decision

**Keep the existing architecture and connect it; do not rewrite it.** The layering is sound:

```
Desktop (ImGui)  ──HTTP──▶  FastAPI + LangGraph agent  ──subprocess JSON──▶  clo3d_engine_cli
     │                       (typed tools, permissions,                     (C++ engine: CAD tools,
     │                        approval, jobs, audit)                         garment analysis)
     └── in-process C++ engine (live simulation, rendering)                          │
                                                                                     ▼
                                                           fitting/, physics/, scene/, avatar/ (verified core)
```

Decisions:

| Decision | Reason |
|---|---|
| **The C++ engine is the single source of simulation truth.** Agents reach it only through `clo3d_engine_cli` (process isolation, JSON, typed error codes) | Already designed for this: timeouts, crash isolation and malformed-output handling exist in `python/cad/engine_client.py`. A crash or hang in a long simulation cannot corrupt the backend or a project |
| **Analysis operations reuse the registered measurement path** (`GarmentEngineeringAnalysis.h` → `test::run`) instead of a second implementation | One implementation of every metric. `test_garment_engineering_analysis` proves the engine path is bit-identical to the registered test path |
| **Long simulations run as engine jobs** with streamed progress (real work units: fit, then each clip) and cancellation by killing the engine process | The job manager already rejects fabricated progress. Killing a separate process is a reliable cancellation; cooperative cancellation inside the solver would not be |
| **Every engine result carries provenance**: estimated materials, unvalidated avatar, engineering limits that are not physical tolerances, `physical_validation: NOT_VALIDATED` | The scientific integrity constraints must travel with the numbers, including into agent answers |
| **The prototype Python solver is kept but labelled** ("NOT the production C++ engine") | Removing it would break existing tests and workflows; leaving it unlabelled would let an agent present its output as engine results |
| Real LLM providers now receive each tool's description and JSON argument schema | With names only, a real model could not form valid calls; the mock planner hid this |
| The GPU solver stays experimental and off the product path | `GPU_BACKEND_ARCHITECTURE_DECISION.md`: not equivalent to the CPU garment solver. Nothing in the product workflow needs it now |
| `MotionClothHarness.h` (in `cpp/fitting/tests/`) is used by product code | It is the verified, header-only measurement implementation. Moving it means editing about 18 test files; it is scheduled with the garment-document milestone, not done incidentally |

## C. Roadmap

Prioritised by value. Each milestone leaves the repository tested.

| # | Milestone | Content | Depends on | Class |
|---|---|---|---|---|
| **M1** | **Engine analysis for agents and users** | Done in cycle 2026-11-23 (section D) | — | Essential (done) |
| **M2** | **Garment document** | **Implemented in Phase 10 (2026-11-24):** persistent, versioned `GarmentDocument` (`clo3d.garment_document` v2) supporting `jeans`, `shorts`, `boxer_shorts`, `briefs`, `boxer_briefs`, `blouse`, `setin_tee`, `revised_skirt`; atomic `.tmp` save/load, legacy `ProjectFile` v1 -> v2 migration, `ESTIMATED` vs `PHYSICAL_DATA_VERIFIED` provenance governance, deterministic construction fingerprints (`PERSISTENT_GARMENT_DOCUMENT_ARCHITECTURE.md`) | M1 | Essential (**done**) |
| **M3** | **Parametric design operations** | **Implemented in Phase 10 (2026-11-24):** typed, bounds-checked (no clamping), undoable document operations exposed in Desktop Studio/Copilot, FastAPI `/api/v1/documents/*`, `clo3d_engine_cli` v1.1, and 8 LangGraph agent tools with `dry_run` preview, `APPROVAL_REQUIRED` gate, and before/after fit/revision comparisons | M2 | Essential (**done**) |
| M4 | Engineering workspace in the desktop | Run analysis locally (in process, no backend needed), with per-clip tables, per-region maps (stretch, clearance from the phase 9 report) on the cloth, and exportable reports (`SimulationSession` now displays before/after fit deltas; multi-clip local matrix remains future work) | M1, M2 | Essential (partial) |
| M5 | Pattern editing that drives simulation | Unify the CAD `Garment` model with the generator output: panels as editable curves with seam correspondence, sewn by `SewnGarmentBuilder`. Grading via the parametric generators first | M2 | Important; large |
| M6 | Material library with provenance | Production loader for imported lab data (`FabricCsvImporter` output), MEASURED / ESTIMATED / SYNTHETIC status shown everywhere, never promoted silently; assignment per panel | Lab data (none exists) | Important; blocked on data |
| **M5b** | **Garment library integration and multi-garment outfits** | **Implemented in Phase 12 (2026-12-04):** schema v4; registered `aline_skirt` / `fitted_tee` document kinds; `outfit` documents (stable instance ids, layers, visibility, rigid 3D placement, per-garment fabric) built through the layered path with per-garment metrics; exact generator-to-pattern conversion for the two representable styles (others refused with the reason); fabric textures as render-only references; desktop Outfit Builder, CLI operations and agent tools on the same command layer (`OUTFIT_DOCUMENT_ARCHITECTURE.md`, `PHASE_12_IMPLEMENTATION_REPORT.md`). Not done: mixed fit poses, outfit acceptance gates, conversion of closure / arc styles | M2, M3, M5 | Important (**done**, limits listed) |
| **M5c** | **Mixed-garment simulation and the interactive outfit workflow** | **Implemented in Phase 13 (2026-12-06):** outfits whose garments have different fitting poses (tee + jeans, set-in tee + jeans) are fitted in one outfit pose, the joint-wise union of the garments' poses, with each garment's arrangement transferred by the body's skinning and reported; genuine conflicts refused with the joint and garments named. A per-setting outfit settings model (per-particle body friction and seam passes, outfit substeps and iterations, refusal of collider and garment-specific conflicts). Per-garment engineering report (distributions, panels, hotspots; no pooled values, no gate). A scripted desktop UI test that operates the Outfit Builder through real input events. Agent `explain_outfit_build` (CLI `document_outfit_plan`). 2D texture preview on the pattern canvas (`OUTFIT_DOCUMENT_ARCHITECTURE.md` §G–H, `PHASE_13_IMPLEMENTATION_REPORT.md`). Not done: outfit acceptance gate, tucked-in layering (fails, measured), conversion of closure / arc styles (not exact, refused) | M5b | Important (**done**, limits listed) |
| **M5d** | **Document integrity and workflow reliability** | **Implemented in Phase 14 (2026-12-06):** every replacement of the open document (New, Open, garment switch, agent reload) asks Save / Discard / Cancel when there are unsaved changes; the question is bound to the document state (repeated clicks refused, stale answers refused). Background outfit builds carry an owner and are installed only into the state they were built for. New / Open are atomic. Undo / redo rebuild only when the construction differs from the installed garment. Deterministic lifecycle tests (held builds, seeded stress) and UI scripts for the interleavings; 2D texture preview verified (`OUTFIT_DOCUMENT_ARCHITECTURE.md` §I, `PHASE_14_IMPLEMENTATION_REPORT.md`). Second pass (2026-12-23): closing the application is guarded, saves keep what they overwrite, the agent / API session document follows the same rules, and the 2D texture preview now tiles correctly. Not done in Phase 14: Windows sign-out / shutdown guard; crash recovery (both: see M5e) | M5c | Critical (**done**, limits listed) |
| **M5e** | **Editing lifecycle and recovery beyond documents** | **Implemented in Phase 15 (2026-12-23):** saree outfit, footwear and accessory settings have an unsaved state derived from their content, undo / redo and one question path; unsaved work survives a crash or kill through recovery copies and comes back as unsaved changes; settings files are written atomically; a replaced outfit build no longer holds the window (`EDITING_LIFECYCLE_AND_RECOVERY.md`, `PHASE_15_IMPLEMENTATION_REPORT.md`). Not done: school uniform settings (need a document format), final fit off the main thread, agent session persistence, a real sign-out test | M5d | Critical (**done**, limits listed) |
| **M5f** | **Fitting in the background** | **Implemented in Phase 16 (2026-12-23):** the final fit of every garment runs on a worker with the unchanged CPU solver; the avatar keeps its garment until the new one is fitted; real progress, cancel, replacement and stale-result rules shared by all background jobs; bitwise equal to the previous fit; school uniform settings can be saved and recovered (`ASYNC_FINAL_FIT.md`, `PHASE_16_IMPLEMENTATION_REPORT.md`). Not done: motion simulation and outfit planning off the main thread, a registered document style for the school uniform | M5e | Critical (**done**, limits listed) |
| M7 | Simulation caching and playback | Cache motion runs per (document fingerprint, clip, settings) so review and comparison do not re-simulate | M2 | Important |
| R1 | Contact research | Triangle-level body contact and exterior hull (phase 9 report): opt-in experiments only until cross-garment evidence supports a change | — | Research |
| R2 | Physical validation | Avatar and garment trials (`PHYSICAL_VALIDATION_ROADMAP.md`) | Ethics, lab | Research; external |
| D | Deferred | Multi-format export (glTF, DXF-AAMA) until round trips can be validated; GPU garment solver; multi-agent orchestration (one governed agent with typed tools is sufficient for current workflows) | — | Deferred |

## D. Implemented in this cycle: garment engineering analysis, end to end

**Workflow that now works:** a user (desktop AI Copilot or API) asks, for example, *"Analyze boxer briefs motion in Walk"*. The agent plans `analyze_garment_motion`, schema-validates it, checks the user's permission and dispatches a job. The job runs the production C++ engine, which builds the registered garment, fits it on the SMPL avatar and plays the clip with every-frame measurement, streaming real progress. The user receives per-clip metrics, gate status per metric with near-limit flags, registered known limitations, an evidence list and a Markdown report that states what the result does not establish. The desktop shows the job's progress, allows cancellation and displays the report.

| Layer | Added or changed |
|---|---|
| C++ analysis module | `cpp/fitting/GarmentEngineeringAnalysis.h`: garment catalogue (status and registered waivers), asset/session loading with returned errors, registered garment construction, fit with the registered fit check, per-clip analysis with gate classification (PASS, PASS_NEAR_LIMIT, KNOWN_LIMITATION, FAIL, FAIL_NEAR_LIMIT) |
| Engine CLI | `cpp/tools/engine_cli.cpp`: operations `engine_capabilities`, `list_simulation_garments`, `fit_garment`, `analyze_garment_motion`; input validation before any work (`INVALID_ARGUMENTS`, `UNKNOWN_GARMENT`, `UNKNOWN_CLIP`, `ASSETS_UNAVAILABLE`, `CONSTRUCTION_FAILED`, `FIT_FAILED`, `ANALYSIS_EXCEPTION`); streamed NDJSON progress (`"stream": true`); provenance in every result. Existing CAD tools unchanged |
| Engine client | `EngineClient.run_streaming`: streamed events, `is_cancelled` polling with process kill, timeout, typed failures |
| Agent tools | `list_simulation_garments` (READ_ONLY), `fit_garment_on_avatar` and `analyze_garment_motion` (LONG_RUNNING, engine-backed jobs), Pydantic schemas with ranges; permission map entries; per-tool engine timeouts |
| Agent | LONG_RUNNING engine tools run as real engine jobs (no job is created when the engine is unavailable); results carry evidence records (`SIMULATION_MEASUREMENT`, `SIMULATION_GATE`, `LIMITATION`) and a report (`python/agent/engine_reports.py`) |
| Planning | Real providers receive tool descriptions and argument schemas; the mock planner routes analysis and fit requests |
| Honesty fixes | The four prototype-solver tools are labelled as not the production engine |
| Desktop | AI Copilot follows dispatched jobs: status, real progress, Cancel, and the engine report on completion. Job calls carry the workspace (the API rejects them otherwise) |

**Agent capabilities, permissions and limits.**
- **Working:** listing analysable garments and clips; fitting; motion analysis with optional geometric clearance; job progress and cancellation; evidence and reports.
- **Permissions:**
  - VIEWER may list garments.
  - Fit and analysis are LONG_RUNNING and need `EDIT_DESIGN` (DESIGNER and above).
  - No new tool mutates the project; consequential (DESTRUCTIVE) tools still need explicit approval.
- **Not working:**
  - The agent cannot design or change a garment, because there is no garment document (M2, M3).
  - The CAD design tools remain unwired except t-shirt generation and meshing.
  - The material and pattern-engineering agents of the vision do not exist.
- **Limitation of the test client:** FastAPI's `TestClient` closes its event loop after each request, so a background job does not survive there. The end-to-end check was therefore run against a real uvicorn server (section F).

## E. Performance (measured 2026-11-23)

Measured on the development machine while three phase 9 diagnostic runs were using the CPU, so these are upper bounds.

| Operation | Time |
|---|---|
| `list_simulation_garments` | 63 ms |
| Engine start, avatar and 11 clips loaded, request validated | 141 ms |
| `fit_garment` briefs (638 particles) | 6.0 s (fit 5.7 s) |
| `fit_garment` boxer briefs (1143 particles), within an analysis | 9.9 s |
| BoxerBriefs Walk, Accurate (292 frames) | 22.0 s; full analysis call 35 s |
| Briefs Jump, Accurate, through the real server (agent → job → engine) | Completed. Elapsed time not measured: the polling script lacked the workspace parameter, so its status calls were rejected until after completion |
| Clearance report level 2 (optional) | about 90–110 ms per frame plus 11–13 ms per substep (phase 8) |

The registered BoxerBriefs Accurate step costs about 58–62 ms per frame (phase 7). A full 11-clip Accurate analysis of one garment takes 4–6 minutes, which is why analysis is a cancellable job. Caching (M7) and in-process local analysis (M4) are the planned improvements. No optimisation was attempted in this cycle: nothing was profiled as a bottleneck for the new workflow beyond simulation itself.

## F. Verification of the slice

| Check | Result |
|---|---|
| `test_garment_engineering_analysis` (new, C++) | **Pass, 27 s.** Catalogue waivers equal the registered test's lists (6 garments). Boxer briefs fingerprint `40462b5dfd4e413a`. Missing assets give an error, not an abort. Briefs fit and Jump through the analysis path are **bit-identical** to the registered test path |
| Engine CLI, BoxerBriefs Walk Accurate | Fit p95 0.0929, Walk stretch p95 0.2186, 2/1090 particles inside the body, depth 0.73 mm, seam gap 2.76 mm, classification FAIL. **Identical** to the registered test (phase 8 regression log) |
| Real server end to end (uvicorn, mock planner): "Analyze briefs motion in Jump" | Plan `analyze_garment_motion` → job COMPLETED, `engine_executed` true, progress 1.0, 7 evidence records, report. Jump stretch 0.196, 0/638 particles inside, seam gap 0.38 mm: **identical** to the registered `test_briefs_motion_cloth`. Classification PASS_NEAR_LIMIT (0.004 below the limit, inside the 0.015 rounding band) |
| `python/tests/test_engine_analysis_tools.py` (new) | **16 passed** (88 s): schemas, permissions, job dispatch, progress, cancellation, engine rejection and crash, unavailable engine, evidence, report; real engine provenance, catalogue, coded rejections, and killing a running analysis on cancel |

**Full regression** (phase 9 report, section J):
- full build including the desktop: rc 0;
- CTest: 127 registered, 125 of 126 run passed; the 1 failure is the known `test_boxer_briefs_motion_cloth`; 1 disabled;
- all 2,770 physics metric lines identical to phase 7 apart from timing fields;
- the three desktop smoke tests pass;
- pytest: 478 passed, 0 failed, 0 skipped.

## G. Remaining work and risks (updated 2026-11-24)

- **Done in Phase 10 (M2 + M3):** `GarmentDocument` persistence, atomic save/load, legacy v1 migration, strict bounds & provenance validation, Desktop Studio/File/`--project`/Copilot integration, `clo3d_engine_cli` v1.1 document lifecycle, and governed LangGraph + FastAPI design tools (`PERSISTENT_GARMENT_DOCUMENT_ARCHITECTURE.md`).
- **Next engineering milestone (M4 / M5):** Full in-process multi-clip desktop analysis tables/heatmaps (M4) and unifying free-form 2D `PatternEditor` CAD curves with `SewnGarmentBuilder` (M5). Note `SareeOutfit` and `SchoolUniform` retain their existing configuration structs outside `GarmentDocument` v2.
- Physical validation needs external data: lab fabric tests, avatar scans, garment trials (M6 / R2). None exists; presets remain `ESTIMATED`.
- The BoxerBriefs motion failure is unresolved and stays reported as FAIL by the engine and the agent.
- `ws_default` is hard-coded as the desktop's workspace; multi-workspace desktop use is not designed.
- Real-LLM planning of the new tools has not been tested against live cloud endpoints in automated tests, which ran under `CLO3D_LLM_MODE=mock` and scripted planners.
