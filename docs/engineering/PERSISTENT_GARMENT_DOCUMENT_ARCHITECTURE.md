# Persistent Garment Documents, Agent-Driven Design & End-to-End Product Architecture (Phase 10, 2026-11-24)

This document records the architecture, implementation, user workflows, and verified test/performance measurements for CLO3D Atelier Phase 10 (Roadmap Milestones **M2: Garment document** and **M3: Parametric design operations**).

Every claim and metric in this report was observed directly in the repository builds and test runs listed in §4. Where capabilities remain partial, disconnected, or pending external measurements, this document states those limits explicitly.

---

## 1. Architecture Overview (M2 + M3)

Before Phase 10, garment construction lived only inside C++ code (`TrouserGarments`, `BoxerBriefsGarments`, `BriefsGarments`, `BlouseGarments`, `AvatarGarments`), `ProjectFile::save` wrote only `{schemaVersion: 1, name}`, the desktop UI could not create/open/save or parametrically edit garments, and AI agents could analyze only static registered garment keys.

Phase 10 keeps the existing single-source-of-truth boundary (`C++ engine` = simulation & geometry truth) and connects a persistent, versioned domain model end to end:

```
Desktop (ImGui) ──in-process──▶ GarmentDocument + SimulationSession ──▶ SewnGarmentBuilder / XPBD
       │
       ├── HTTP (/api/v1/documents/*, /api/v1/agent/request, /api/v1/jobs/*)
       ▼
FastAPI + LangGraph Agent ──subprocess JSON──▶ clo3d_engine_cli
  - python/design/document_store.py              - document_create / load / save / validate
  - typed tools (preview vs approval-gated)      - document_list_parameters / update_parameter
  - before/after fit & motion comparison         - document_compare / document_fit / document_analyze_motion
```

### 1.1 Identity & State Separation
`cpp/fitting/GarmentDocument.h` separates four distinct concepts:
1. **`documentId`** (`gdoc_<64-bit>_<32-bit>`): stable project identity preserved across parameter edits, undos, saves, and reopens.
2. **`revision`** (`>= 1`): monotonically incremented design edit counter with timestamped `RevisionEntry` history (`actor`, `source`, `summary`, `fingerprint`, `ParameterDelta[]`).
3. **`construction.fingerprint`**: deterministic 64-bit FNV-1a hash computed directly from `SewnGarment::flatMesh`, `placedMesh`, normals, and `sewing` pairs (`computeSewnFingerprint`). Default `boxer_briefs` continues to match the verified baseline `40462b5dfd4e413a`.
4. **Transient runtime IDs**: backend HTTP `request_id`, LangGraph `job_id`, and `SessionStore` optimistic-locking `scene_revision` are never conflated with persisted document `revision`.

### 1.2 Supported Document Kinds & Authoritative Geometry Boundary
`clo3d::doc::GarmentDocument` (`schema = "clo3d.garment_document"`, `schemaVersion = 2`) currently covers:
- Catalog analysis kinds: `jeans`, `shorts`, `boxer_shorts`, `briefs`, `boxer_briefs`, `blouse`
- Parametric single garments: `setin_tee`, `revised_skirt`

**Honest CAD boundary (M5 remains future work):** Authoritative geometry generation comes deterministically from the registered C++ parametric `*Style` structs + `SewnGarmentBuilder`. Free-form 2D curve drafting in `PatternEditor` (`AppState::activeGarment`) remains disconnected from `GarmentSimulation` until Roadmap M5.

**Deferred garment families:** Multi-layer `SareeOutfit` (uses its own `SareeOutfit.h` JSON) and `SchoolUniform` (`SchoolUniformConfig`) remain outside `GarmentDocument` v2 in this phase.

### 1.3 Anti-Fabrication & Physics Integrity Rules
- **Bounds enforcement without silent clamping:** Out-of-range, `NaN`/`Inf`, or wrong-type parameter values return structured errors (`OUT_OF_RANGE`, `INVALID_TYPE`, `UNKNOWN_PARAMETER`) without altering the document or incrementing revision.
- **Protected 8 mm baseline:** `simulation.collisionOffsetM` (`0.008f`) is read-only and strictly validated against `0.008f`; XPBD equations, solver tolerances, and motion waivers are unchanged.
- **Material provenance governance:** Presets default to `ESTIMATED` (`calibrated: false`, `"Estimated simulation preset - NOT laboratory calibrated"`). Marking `PHYSICAL_DATA_VERIFIED` fails validation (`UNVERIFIED_MATERIAL`) unless `verifiedDatasetPath` points to a real file on disk.
- **Atomic save & v1 migration:** `doc::saveToFile` writes `<path>.tmp.<hex>` and atomically replaces the target via `MoveFileExA(..., MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)` on Windows (or `fs::rename` elsewhere), leaving zero `.tmp.` files. `doc::loadFromFile` transparently migrates legacy `ProjectFile` `schemaVersion = 1` files to `schemaVersion = 2` (`setin_tee`, `migratedFromSchemaVersion = 1`).

---

## 2. Implementation Summary (Modified & Added Files)

### C++ Domain, Engine CLI & Tests
- [`cpp/fitting/GarmentDocument.h`](../../cpp/fitting/GarmentDocument.h): Versioned `GarmentDocument` model, typed `listParameters`, `validate`, `validateAssets`, `setParameter` (`dryRun` + mutation), `buildGarment`, `toJson`, `fromJson` (with v1 migration), atomic `saveToFile`/`loadFromFile`, `diffParameters`.
- [`cpp/serialization/ProjectFile.h`](../../cpp/serialization/ProjectFile.h): Atomic write-and-rename on legacy `ProjectFile::save` plus `inspectSchemaVersion` helper.
- [`cpp/fitting/GarmentEngineeringAnalysis.h`](../../cpp/fitting/GarmentEngineeringAnalysis.h): Added `loadBodySession` (loads `SmplAsset` without reading all 11 `.smplmotion` clips for construction/fit operations), `catalogEntryForDocument`, and `buildGarmentFromDocument`.
- [`cpp/tools/engine_cli.cpp`](../../cpp/tools/engine_cli.cpp): Upgraded to `kAnalysisVersion = "1.1"`; added `document_create`, `document_load`, `document_save`, `document_validate`, `document_list_parameters`, `document_update_parameter`, `document_compare`, `document_fit`, `document_analyze_motion`; upgraded `fit_garment` and `analyze_garment_motion` to accept `document` or `document_path`.
- [`cpp/fitting/tests/test_garment_document.cpp`](../../cpp/fitting/tests/test_garment_document.cpp) & [`cpp/fitting/CMakeLists.txt`](../../cpp/fitting/CMakeLists.txt): Registered CTest verifying creation, strict range/type/NaN/offset/material-provenance rejections, `dry_run`, atomic persistence, v1 migration, and SMPL construction + fitting parity against `BoxerBriefsGarments`.

### Desktop Workstation
- [`apps/desktop/src/SimulationSession.h`](../../apps/desktop/src/SimulationSession.h): Owns active `doc::GarmentDocument`, 32-step undo/redo stacks, baseline diffing, previous-fit comparison (`previousFitReport_`), `newProjectDocument`, `applyDocumentParameter`, `undoDocument`, `redoDocument`, `saveProjectDocument`, `openProjectDocument`, and appearance sync.
- [`apps/desktop/src/AppShell.h`](../../apps/desktop/src/AppShell.h) & [`apps/desktop/src/AppShell.cpp`](../../apps/desktop/src/AppShell.cpp): Wired `File` menu (`New Project...`, `Open Project...`, `Save Project`, `Save Project As...`) and `Ctrl+N`/`Ctrl+O`/`Ctrl+S`/`Ctrl+Z`/`Ctrl+Y`; added Studio `Garment` project & parametric controls panel, explicit `ESTIMATED (NOT calibrated)` badge, revision/diff inspector, before/after fit delta display, non-overlapping status bar, and Copilot **`Approve & Apply`** + **`Reload Updated Project`** buttons passing active `scene_snapshot`.
- [`apps/desktop/src/main.cpp`](../../apps/desktop/src/main.cpp): Added `--project FILE` CLI launch option to open, build, fit, and render a saved `GarmentDocument`.

### Python Control Plane & LangGraph Agent
- [`python/design/document_store.py`](../../python/design/document_store.py): Thread-safe, workspace/session-scoped `DocumentStore` tracking active document JSON, file path, undo/redo snapshots, and fit/motion histories.
- [`python/agent/tool_registry.py`](../../python/agent/tool_registry.py), [`python/schemas/tool_permissions.py`](../../python/schemas/tool_permissions.py), [`python/schemas/tool_schemas.py`](../../python/schemas/tool_schemas.py): Registered 8 typed `GarmentDocument` tools (`create_garment_document`, `open_garment_document`, `inspect_garment_document`, `preview_garment_design_change`, `apply_garment_design_change`, `save_garment_document`, `undo_garment_document_change`, `compare_garment_revisions`), added `requires_approval=True` for `apply_garment_design_change` and `save_garment_document`, extended `FitGarmentInput` / `AnalyzeGarmentMotionInput` with `document_path` / `document` / `use_active_document`, and added optional `scene_snapshot` on `AgentRequest`.
- [`python/agent/langgraph_agent.py`](../../python/agent/langgraph_agent.py) & [`python/agent/engine_reports.py`](../../python/agent/engine_reports.py): Enforces `requires_approval` (`APPROVAL_REQUIRED`), resets ephemeral per-turn `tool_results` cleanly across `MemorySaver` turns, routes document tools through `clo3d_engine_cli` with `DocumentStore` sync, records fit/motion outcomes for comparisons, and includes document revision/fingerprint/provenance in reports.
- [`python/providers/llm_provider.py`](../../python/providers/llm_provider.py): Added `MockLLMProvider` planning routes for document workflows (with `len(prompt) <= 4096` and anchored regex guards preventing ReDoS on oversized prompts).
- [`python/api/main.py`](../../python/api/main.py): Added `GET /api/v1/documents/active`, `GET /api/v1/documents/revisions`, `POST /api/v1/documents/create`, `POST /api/v1/documents/open`, `POST /api/v1/documents/save` (returns HTTP 409 `APPROVAL_REQUIRED` when `approved=false`), `POST /api/v1/documents/undo`, and snapshot merging on `POST /api/v1/agent/request`.
- [`python/tests/test_garment_document_agent.py`](../../python/tests/test_garment_document_agent.py): Schema, RBAC, full C++ engine document lifecycle E2E, and FastAPI HTTP lifecycle tests.

---

## 3. User Workflow Guide

### Desktop Workstation
1. **Create / Open / Save:** Use `File -> New Project...` (`Ctrl+N`), `Open Project...` (`Ctrl+O`), or `Save Project` (`Ctrl+S`), or the `Persistent Garment Project & Parameters` header inside `Character & Garment Studio -> Garment`. Alternatively pass `--project path/to/file.clo3d.json` at launch.
2. **Edit Parameters & Compare Fit:** Open `Parametric Design Controls` in the `Garment` tab, adjust a parameter slider (`waistDrop`, `inseam`, `waistEase`, etc.), or switch `Fabric preset`. Releasing the slider updates the document revision (`rev N -> N+1`), rebuilds geometry, re-fits on the avatar, and displays `Delta vs previous fit` (`Seam gap`, `Stretch p95`, `Inside`) plus `Revisions & Diff vs Saved Baseline`.
3. **Undo / Redo:** Use `Undo` / `Redo` in the `Garment` tab or `Edit -> Undo` (`Ctrl+Z`) / `Redo` (`Ctrl+Y`).
4. **Copilot Human-Approved Design Edits:** Save the project to a `.clo3d.json` path so the desktop sends `document_path` in `scene_snapshot`. Ask Copilot (for example: `"Apply inseam to 0.16"`). Preview runs cleanly; `apply_garment_design_change` pauses with `APPROVAL_REQUIRED`. Click **`Approve & Apply`** to execute on `clo3d_engine_cli`, then **`Reload Updated Project`** to load the revised project in the 3D viewport.

### API & AI Agent Flow (`clo3d_engine_cli` / FastAPI)
1. **Create / Open:** `POST /api/v1/documents/create` or `/open` (sets active session document in `DocumentStore`).
2. **Inspect & Preview:** `inspect_garment_document` and `preview_garment_design_change` are `READ_ONLY` (safe even without `approved=True`). Out-of-bounds values fail fail-closed with `OUT_OF_RANGE`.
3. **Approve & Mutate:** Requests planning `apply_garment_design_change` or `save_garment_document` require `approved=True` (`DESIGNER` or `OWNER`, denied for `VIEWER` with `FORBIDDEN`).
4. **Simulate & Compare:** Dispatch `fit_garment_on_avatar` or `analyze_garment_motion` (`use_active_document=true` or `document_path=...`) via `JobManager`, then invoke `compare_garment_revisions` or `GET /api/v1/documents/revisions` to compare revisions and recorded fit metrics.
5. **Offline vs Live LLMs:** Automated tests run under `CLO3D_LLM_MODE=mock` or scripted planners. Real providers (`gemini`, `deepseek`, `openai`) require valid API keys and receive full tool schemas; live provider calls were not executed in this verification pass.

---

## 4. Test & Performance Report (Measured 2026-11-24)

### Performance Improvement (Cold Asset Initialization)
Splitting `loadBodySession(assetDir)` out of `loadSession(assetDir)` in `GarmentEngineeringAnalysis.h` allows `document_create`, `document_load`, `document_update_parameter`, and `fit_garment`/`document_fit` to load only `SmplAsset` + `posedirs_207_f16.bin`, skipping the 11 `.smplmotion` clip files until motion analysis runs:
- **Before (`loadSession` for every doc op):** Single `document_create` timed out at `30.0 s` under concurrent build load, causing `test_garment_document_agent.py` to fail with `ENGINE_TIMEOUT`.
- **After (`loadBodySession` + `engine_timeout_s=120.0`):** All 38 tests across `test_garment_document_agent.py`, `test_engine_analysis_tools.py`, and `test_langgraph_agent.py` completed in **`15.99 s`** total; `test_garment_document_agent.py` fit of `boxer_briefs` (`1195` particles, `420` steps) took **`13.33 s`** (`fit_check_detail = 'fitted stretch p95 >= gate;'` when `inseam` was lengthened from `0.13 m` to `0.16 m`, honestly reporting `fit_check_pass = False` at `stretch_p95 = 0.1019` vs `0.10` gate).
- **ReDoS fix (`llm_provider.py`):** Anchored regex + `len(prompt) <= 4096` guard reduced `test_http_hardening_wave5.py` (including `test_oversized_prompt_field_handled_not_500`, previously hung at >12 min / 823 s CPU) to **`2.37 s`** (11 passed).

### Verification Results (Post-Final-Edit)
| Check | Scope & Command | Outcome & Measured Numbers |
|---|---|---|
| C++ targeted regression & new tests | `ctest --test-dir D:\clo3d\build -R "^(test_garment_fitting\|test_trouser_garments\|test_boxer_briefs_garment\|test_motion_metrics\|test_surface_clearance\|test_motion_clearance_report\|test_backend_client_failure_path\|test_xpbd_cloth\|test_garment_document\|test_garment_engineering_analysis\|desktop_smoke)$" -j 1 --output-on-failure` | **11/11 passed (exit 0, 368.11 s total):** `test_xpbd_cloth` (80.57 s), `test_garment_fitting` (87.70 s), `test_trouser_garments` (29.77 s), `test_boxer_briefs_garment` (22.49 s), `test_motion_metrics` (0.62 s), `test_surface_clearance` (2.66 s), `test_motion_clearance_report` (58.43 s), `test_garment_engineering_analysis` (24.23 s), `test_garment_document` (20.43 s), `test_backend_client_failure_path` (9.18 s), `desktop_smoke` (31.52 s) |
| Desktop `--project` load & fit | `clo3d_desktop.exe --project smoke_briefs.clo3d.json --smoke-frames 3 --wait-fit --view3d --screenshot ...` | **Exit 0:** `PROJECT id=gdoc_e6f04ea072f32122_38aa16a8 kind=briefs rev=2 fp=e6f4518c261e93ce`, `SMOKE frames=3 fitted=1 fit_steps=420 seam_gap_mm=0.115712 inside_body=0/638`, status bar layout visually verified |
| Full Python test suite | `PYTHONPATH=D:\clo3d`, `CLO3D_LLM_MODE=mock`, `py -m pytest python/tests tests -q` | **483 passed, 0 failed, 0 skipped in 245.02 s (0:04:05)** (up from 474 passed / 4 skipped baseline; all 4 `TestRealEngineAnalysis` + all 5 `TestGarmentDocument*` E2E tests ran against real `clo3d_engine_cli.exe`) |

### Not Re-Run / Remaining Limitations
1. **Long C++ motion suite (~1 hr):** Heavy multi-clip motion executables (`test_*_motion_cloth`, `test_saree_outfit`, `test_school_uniform_motion_cloth`) were **not** re-built or re-run in this cycle; the pre-existing `test_boxer_briefs_motion_cloth` failure (`stretch_p95 > 0.20` across all 11 clips) remains unresolved.
2. **2D CAD Pattern Coupling (M5):** Free-form curves in `PatternEditor` still do not regenerate simulated cloth geometry.
3. **Physical Calibration (M6 / R2):** No laboratory fabric datasets or human body/garment trial datasets exist in this workspace; all document presets remain `ESTIMATED`.
4. **Live LLM Providers:** Automated tests exercised `CLO3D_LLM_MODE=mock` and scripted planners; live HTTP calls against Gemini/OpenAI/DeepSeek were not run.
