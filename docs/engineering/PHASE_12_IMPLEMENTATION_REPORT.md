# Phase 12 implementation report: garment library integration and multi-garment outfits (2026-12-05)

Architecture, decisions and workflows: `OUTFIT_DOCUMENT_ARCHITECTURE.md`. This report records what was done, how it was verified, and what was not done.

## 1. Initial state (audit before editing)

- Branch `main`, HEAD `ecc0115` (merge of PR #3, accessories subsystem). Nothing staged.
- 40 modified tracked files and 33 untracked entries (342 files counting directory contents), from Phases 8 to 11 and earlier work, all uncommitted.
- The full worktree was preserved before any edit in `D:\clo3d-p12\baseline\`:
  - `worktree-changes.tar` (every modified and untracked file);
  - `tracked.diff`;
  - `FILELIST.txt`;
  - `HEAD.txt`.
  - Phase 11 evidence remains in `D:\clo3d-p11\preserved\`.
- Line endings were checked per file before editing. CRLF files stayed CRLF:
  - `AppShell.cpp`, `main.cpp`, `AvatarGarments.h`, `PBRMaterial.h`, `python/api/main.py`.
  - All others are LF, including `PROJECT_STATE.md` (0 CR bytes).
- Starting point:
  - schema v3 (pattern documents, fabric library, scene) and 30 pattern design commands;
  - no multi-garment documents and no garment placement;
  - texture references stored in the document but never rendered (no image decoder in the repository);
  - registered library styles `skirt` and `fitted tee` not available as documents;
  - saree and school uniform each had their own hand-built layered path.
- External worktrees (`D:\clo3d-accessories-worktree`, `D:\clo3d-footwear-worktree`, `D:\clo3d-footwear-integ3`) were not touched.

## 2. Implemented, tested, partially verified, not implemented

| Area | Status | Evidence |
|---|---|---|
| A. Library browsing (`garment_library`, `list_garment_styles`, desktop style list) | Implemented, tested | `test_outfit_document` §4; `test_outfit_agent` (library); CLI smoke |
| A. Create documents from registered styles (`aline_skirt`, `fitted_tee` new; v2 kinds unchanged), identity and parameters preserved, rebuild through the generator | Implemented, tested | `test_outfit_document` §4 (generator fingerprints identical) |
| A. Generator-controlled vs editable labelled everywhere (`control`) | Implemented, tested | `outfit_view`, library, desktop panel; agent test asserts it |
| A. Pattern conversion where exact; `CONVERSION_UNSUPPORTED` with the reason otherwise; original kept | Implemented, tested | A-line skirt and tee identical fingerprints (§4); jeans refused with the reason |
| A/B. Desktop integration (Outfit Builder tab) | Implemented. **Build + launch + render capture only**: the interactive controls were not exercised by a person or a UI test | §5 |
| B. Outfit documents: stable instance ids, layers, visibility, per-garment fabric and parameters, outfit-level scene and settings, save/load, v3 compatibility, explicit wrap | Implemented, tested | `test_outfit_document` §1–3, `test_outfit_agent` |
| B. History: desktop undo/redo; CLI snapshots before overwrite, `document_undo` append-only | Implemented, tested | `test_outfit_agent` (history file, undo) ; CLI smoke (two undos) |
| B. Build through the layered path; validation of the actual combined outfit | Implemented, tested | `test_outfit_document` §6, agent fit job, desktop renders |
| C. 3D placement (set, nudge, reset, preview via dry run, saved, deterministic) | Implemented, tested (commands, rigid transform, persistence). Desktop sliders: build/launch only | `test_outfit_document` §2, §5 (rigid to 5.96e-08 m) |
| D. Fabric textures: reference, scale, rotation, 3D renderer, missing / invalid handling, no physics effect, no embedded data | Implemented, tested | `test_fabric_texture`; agent texture test; textured desktop render |
| D. Texture preview on the 2D pattern piece | **Not implemented** (colour only on the canvas) | — |
| E. Agent equivalence: inspect, list, create, configure, add/remove, arrange, assign fabrics, preview, apply with approval, fit/motion jobs, inspect results, render, compare, undo | Implemented, tested | `test_outfit_agent` (2 end-to-end tests), `test_pattern_design_agent` (render job) |
| Mixed fit poses in one outfit (e.g. jeans + tee) | **Not implemented**: refused with `FIT_POSE_CONFLICT` | `test_outfit_document` §5, agent test |
| Outfit acceptance gate | **Not defined on purpose** (no basis to invent one). Metrics reported only | — |
| Conversion of closure-placed / Polyline / Arc styles (jeans, shorts, briefs, boxer briefs, blouse, set-in tee, revised skirt) | **Not implemented**: refused with the reason | library `conversion.reason` |

## 3. Files

**New (Phase 12):**
- Core and rendering:
  - `cpp/fitting/OutfitBuilder.h`: plan, layered assembly, measurement.
  - `cpp/fitting/GarmentConversion.h`: exact generator-to-pattern conversion.
  - `cpp/rendering/TextureImage.h`: PNG/PPM decoder.
  - `cpp/rendering/FabricTextureCache.h`: GL texture cache.
- Desktop:
  - `apps/desktop/src/DocumentOutfitJob.h`: background assembly.
  - `apps/desktop/src/OutfitWorkspacePanel.h`: the Outfit Builder tab.
- Tests:
  - `cpp/fitting/tests/test_outfit_document.cpp`;
  - `cpp/fitting/tests/test_fabric_texture.cpp`;
  - `cpp/fitting/tests/texture_fixtures.inc`: PNG fixtures from an independent Python zlib encoder;
  - `python/tests/test_outfit_agent.py`.
- Docs:
  - `docs/engineering/OUTFIT_DOCUMENT_ARCHITECTURE.md`;
  - this report;
  - `docs/engineering/images/phase12_outfit_plain_tee_over_skirt.png`;
  - `docs/engineering/images/phase12_outfit_textured_tee_over_skirt.png`.

**Modified by Phase 12** (all edits additive; existing behaviour kept):
- Already modified or untracked before this phase:
  - Fitting: `cpp/fitting/GarmentDocument.h` (schema v4, outfit model, texture reference validation), `cpp/fitting/PatternCommands.h` (13 outfit commands, `DesignContext`, library, `outfitView`), `cpp/fitting/AvatarGarments.h` (additive `skirtLayout` / `fittedTeeLayout`; identical arithmetic), `cpp/fitting/CMakeLists.txt` (two tests).
  - Tools: `cpp/tools/engine_cli.cpp` (4 operations, outfit create/fit/motion, history snapshots, `texture_status`).
  - Desktop: `apps/desktop/src/SimulationSession.h`, `AppShell.h`, `AppShell.cpp`, `ViewportRenderer.h`, `main.cpp` (smoke wait for the background build).
  - Agent: `python/agent/tool_registry.py`, `langgraph_agent.py`, `python/schemas/tool_permissions.py`, `python/providers/llm_provider.py`.
  - Tests: `cpp/fitting/tests/test_pattern_design.cpp`, `python/tests/test_pattern_design_agent.py` and `python/tests/test_garment_document_agent.py` (schema version assertions now 4 / `kCurrentSchemaVersion`; no criterion changed).
  - Docs: `docs/README.md`, `docs/engineering/PRODUCT_ARCHITECTURE_AND_ROADMAP.md`, `docs/engineering/PROJECT_STATE.md`.
- Newly modified tracked files:
  - `cpp/rendering/CharacterShaders.h` (texture sampling in the cloth branch);
  - `cpp/rendering/ClothRenderer.h` (texture uniforms);
  - `cpp/rendering/PBRMaterial.h` (three texture fields);
  - `cpp/rendering/glad/include/glad/glad.h` and `cpp/rendering/glad/src/glad.c` (7 texture entry points loaded like the existing ones).

No file was deleted, reset or regenerated. Every path in the baseline `FILELIST.txt` still exists. Nothing was committed or pushed.

## 4. Key results

**Library and conversion** (`test_outfit_document`):

| Style | Conversion | Generator fingerprint | Pattern fingerprint | Setting differences reported |
|---|---|---|---|---|
| `aline_skirt` | exact | `a2b43b98794cdf0b` | `a2b43b98794cdf0b` | 1: substeps 4 → 8 |
| `fitted_tee` | exact | `e46d0bed1ad46ef4` | `e46d0bed1ad46ef4` | 3: substeps, `postCollisionSeamPasses` 1 → 0, `bodyFrictionSubstepReference` 1 → 0 |
| `jeans` | refused | — | — | leg tubes and band path with closures (`PanelArrangement::mapping`); Polyline inseams |

**Outfit rules:**
- One visible garment builds identically to its own document.
- Placement is a rigid move (largest distance change 5.96e-08 m).
- Mixed poses are refused with `FIT_POSE_CONFLICT`.

**Combined outfit**: editable-pattern A-line skirt (layer 0) inside, registered grown-on tee (layer 1) outside, SMPL avatar, bind pose, `test_outfit_document` §6:

| | Particles | Stretch p95 | Stretch max | Seam gap mm | Inside body | Behind inner layer | Outward triangles |
|---|---|---|---|---|---|---|---|
| Combined | 3272 (6004 tris, 10 seams) | 0.0567 | — | 0.000 | 0 / 3224 | — | — |
| Inner stage g1 (fitted alone) | 1490 | 0.0140 | — | 0.000 | 0 | — | — |
| g1 pattern skirt | 1490 | 0.0393 | 0.3023 | 0.000 | 0 | 0 | 0.999 |
| g2 fitted tee | 1782 | 0.0700 | 0.8715 | 0.000 | 0 | 0 | 1.000 |

- Final fit: 420 steps, not converged by the speed criterion; finite, seams closed.
- These are measurements. No outfit acceptance gate exists, and none was invented.
- The tee's local maximum stretch (0.87) is a single-element figure; p95 is 0.070.
- The registered tee's own gate is not applied to the combined outfit, which uses the outermost garment's global settings (recorded as notes).

**Agent fit job** (CLI smoke and `test_outfit_agent`), same outfit through `document_fit`: 64.9 s, combined p95 0.0576, 0 inside, g1 p95 0.038, g2 p95 0.074.

**Desktop render capture** (`clo3d_desktop --project … --wait-fit --smoke-frames 5 --view3d --collapse-studio --render`), registered skirt + tee:
- plain and textured renders: rc 0, 44 s and 39 s;
- each: background assembly, then the final fit of 420 steps, seam gap 0.00012 mm, 0 of 2952 inside;
- construction fingerprint `0edc4833cb0c39f9` in both: the texture changed nothing physical;
- images: `images/phase12_outfit_plain_tee_over_skirt.png`, `images/phase12_outfit_textured_tee_over_skirt.png`.

**Textures** (`test_fabric_texture`):
- Fixtures: 4 PNGs from an independent encoder decode to the expected pixels (stored, fixed and dynamic Huffman; RGB8, RGBA16, 4-bit palette with tRNS, 1-bit grey).
- Cross-check: 43 further fixtures (all colour types and depths, all filters, zlib levels 0/1/9) match, as does a real 1400×900 render.
- Corruption: of 446 single-byte corruptions of the first IDAT chunk (CRC fixed up), 445 were refused and 1 decoded to the identical pixels (the informational zlib header bits).
- Fuzzing: 80,000 random mutations, no crash.
- Typed errors: missing, unsupported, interlaced, oversized and truncated files each give their typed error.
- Reference rules and save/load are checked.
- Construction and simulation are bit-identical with and without textures:
  - pattern skirt `f0c9467ffb975108`;
  - outfit garments `f0c9467ffb975108` and `e46d0bed1ad46ef4`.

## 5. What was and was not verified on the desktop

- **Verified:**
  - desktop compiles without warnings;
  - launches with an outfit project;
  - the background assembly and final fit complete;
  - the per-garment and per-fabric render groups and the texture appear in the captured image;
  - the document scene (three-quarter camera, background) is applied.
- **Not verified:** the Outfit Builder controls (selection, sliders, nudge, fabric combo, texture fields, convert, save/open buttons) were not operated interactively. No UI automation exists for ImGui panels in this repository. They call the same `applyDesignCommand` path that the CLI and agent tests exercise.

## 6. Build and test commands, exit codes

Isolated build tree `D:\clo3d-p11\build` (MinGW GCC 12.2, RelWithDebInfo, unchanged flags); logs in `D:\clo3d-p12\logs\`.

| Command | Exit code | Time |
|---|---|---|
| `cmake -S D:/clo3d -B D:/clo3d-p11/build` (new tests) | 0 | — |
| `build.sh test_outfit_document` / `clo3d_engine_cli` / `test_pattern_design` | 0 / 0 / 0 | 340–539 s each |
| `build.sh test_fabric_texture clo3d_engine_cli clo3d_desktop`, first attempt | **2**: desktop did not compile (texture GL entry points missing in the project's loader); fixed in `glad.h` / `glad.c` | 686 s |
| same, after the fix | 0 | 943 s |
| `build.sh test_fabric_texture clo3d_desktop` (test and render-group fix) | 0 | 779 s |
| `test_outfit_document.exe` | 0 | 70 s |
| `test_fabric_texture.exe`, first run | **non-zero** (CLO3D_CHECK abort; the shell reported 127): the corruption assertion was wrong (one corruption decodes identically; assertion corrected to "refused or identical pixels"). Second run **139 (segfault)** in the test itself: a registered-style document has no fabric library; the test now uses a pattern document. Desktop render group for that case fixed to use the document appearance | — |
| `test_fabric_texture.exe`, final | 0 | 4 s |
| `pytest test_outfit_agent.py test_pattern_design_agent.py test_garment_document_agent.py`, first | **1**: render test used the old desktop binary in `D:\clo3d\build` (schema 3) | 136 s |
| `pytest test_outfit_agent.py test_garment_document_agent.py` | 0 (10 passed) | 127 s |
| `pytest test_pattern_design_agent.py` with `CLO3D_DESKTOP_BIN` = new desktop | 0 (7 passed, including the real render) | 64 s |
| Desktop render captures (plain, textured) | 0, 0 | 44 s, 39 s |
| Full build (`fullreg.sh`) | 0 (2 warnings, both `CLO3D_SHADER_DIR redefined`, also present in the Phase 9 and 11 build logs) | 1792 s |
| Full CTest (`-E test_backend_client_live_server --timeout 6000 -j 3`) | 8 (1 failure: `test_boxer_briefs_motion_cloth`, known) | 9148 s |
| Full pytest: `pytest python/tests tests` (`CLO3D_LLM_MODE=mock`; engine and desktop binaries from the Phase 12 build) | 0: **495 passed**, 0 failed, 0 skipped (Phase 11: 490; this phase adds 5 agent tests) | 406 s |

**Full CTest result** (one uninterrupted pass; no reruns needed):

| | Count |
|---|---|
| Registered | 131 (Phase 11: 129; new: `test_outfit_document`, `test_fabric_texture`) |
| Run | 130 |
| Passed | **129** |
| Failed | 1: `test_boxer_briefs_motion_cloth` (known; exit 0xc0000409 from the test's own failure abort; `boxer_briefs_failures=11`, stretch p95 over the limit in all 11 clips, 0.211–0.246) |
| Disabled | 1: `test_backend_client_live_server` |
| Timeouts | 0 |

**Metric equivalence.** METRIC and GATE lines were compared field by field. Only timing fields were ignored (`*_ms`, `ms`, `pose_us`, `wall_s`); the script is `D:\clo3d-p12\compare\cmp.py`.
- **Against Phase 9's full run** (`D:\clo3d-p9\logs\full_LastTest.log`): 1594 metric keys in each run, all 1594 present in both, and **1593 identical** in every non-timing field.
  - The one difference is `METRIC async_build` in `test_layered_outfit`. Its `polls`, `phases` and `last_progress` fields count how often the test's polling loop sampled a background build, so they depend on thread timing. The physics check on the same line, `identical_to_sync=1`, holds in both runs.
- **Against Phase 11's logs** (rerun plus the fast set): all 137 keys present, all identical.
- This covers:
  - every registered garment fit and fingerprint;
  - all 11 BoxerBriefs motion gate rows (identical to Phase 9 and Phase 11);
  - the footwear, sock, accessory, saree and school uniform metrics.

## 7. Protected values

- **Production CPU solver:** unchanged; it remains the authority. The GPU solver remains experimental and non-equivalent.
- **Unchanged values and criteria:** body collision offset 8 mm, acceptance thresholds and waivers, material estimates, SMPL weights and CMake floating-point policy. Registered garment construction was not changed: the `skirt` / `fittedTee` refactor is additive, and their fingerprints are unchanged, verified by conversion equality and the registered garment tests in the full CTest run.
- **BoxerBriefs:** construction fingerprint `0x40462b5dfd4e413a` is asserted by `test_garment_document`, `test_pattern_design`, `test_garment_engineering_analysis`, `test_close_fit_material_calibration` and `test_garment_document_agent.py` (all passed in the full CTest run). The log shows `test_boxer_briefs_garment`: `METRIC boxer_briefs_fingerprint fnv1a=40462b5dfd4e413a (identical on rebuild)` and `test_close_fit_material_calibration`: `PASS: Active fingerprint 40462b5dfd4e413a preserved byte-for-byte`. The motion stretch failure remains open; neither its test nor its criteria were changed.
- **Provenance:** physical fabric presets are ESTIMATED everywhere in the new views. No calibration and no avatar scan validation are claimed.

## 8. Performance

| Operation | Time |
|---|---|
| Create outfit document (2 garments, in process) | 2.8 ms |
| Save / load outfit document (10,627 bytes) | 2.7 ms / 11.1 ms |
| Conversion with verification | 37 ms (skirt), 61 ms (tee) |
| Outfit plan (build both garments, placement) | 206 ms |
| Layered assembly (inner skirt fitted alone) | 27.97 s |
| Final fit of the combined outfit | 37.7 s (420 steps) |
| CLI round trips (library, create, preview, apply) | 0.31–0.48 s each (process start included) |
| Agent fit job (CLI, layered build and fit) | 64.9 s |
| Desktop: open outfit project, assemble in background, fit, render | 39–44 s |
| Texture decode, 1400×900 PNG | not separately timed (test executable total 4 s including SMPL load and builds) |

## 9. Risks

- Outfits use the outermost garment's global simulation settings. For garments with very different settings, the inner garment runs with the outer garment's settings in the final fit (recorded as notes; no gate).
- The tee's maximum element stretch in the combined fit (0.87) is high locally; p95 is 0.07. The cause (likely the underarm region under layering) was not investigated in this phase.
- Schema v4 outfit documents cannot be opened by older builds (intended). Single-garment documents are unaffected.
- The desktop Outfit Builder was not exercised interactively (§5).
- The texture decoder is new code parsing untrusted files. It is mitigated by size limits, CRC and Adler checks, the fuzzing above, and a refusal to open absolute references from the engine.
