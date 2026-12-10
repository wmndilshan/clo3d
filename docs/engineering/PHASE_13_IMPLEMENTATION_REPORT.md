# Phase 13 implementation report: mixed-garment simulation, outfit reliability and the interactive workflow (2026-12-06)

Architecture and decisions: [`OUTFIT_DOCUMENT_ARCHITECTURE.md`](OUTFIT_DOCUMENT_ARCHITECTURE.md) sections G (outfit pose) and H (settings model). This report records what was done, how it was verified and what was not done. Status words: **implemented**, **tested**, **partially verified**, **not implemented**, **unsupported**, **blocked**.

## 1. Initial state (audit before editing)

- Branch `main`, HEAD `ecc0115`. Nothing staged. 92 status entries (modified tracked files plus untracked directories) from Phases 8 to 12, all uncommitted.
- The worktree was preserved before any edit in `D:\clo3d-p13\baseline\`: `worktree-changes.tar`, `tracked.diff`, `FILELIST.txt` (361 paths), `initial_status.txt`, `initial_diffstat.txt`, `HEAD.txt`. Phase 11 and 12 evidence stays in `D:\clo3d-p11\` and `D:\clo3d-p12\`.
- Line endings were checked per file before editing. `main.cpp` stays CRLF (1549 CRLF lines); every other file edited in this phase is LF.
- Starting point:
  - an outfit whose garments had different fitting poses (jeans `trouser_fit` + tee `bind`) was refused with `FIT_POSE_CONFLICT`;
  - the whole outfit was simulated with the outermost garment's global settings, other garments' settings were dropped (noted, not refused);
  - the tee's maximum element stretch in the skirt + tee outfit (0.85) was unexplained;
  - the Outfit Builder desktop tab had been built, launched and captured, but none of its controls had been operated (no UI automation existed for Dear ImGui panels in the repository);
  - textures were rendered in 3D only, not on the 2D pattern canvas.
- External worktrees `D:\clo3d-accessories-worktree`, `D:\clo3d-footwear-worktree` and `D:\clo3d-footwear-integ3` were not touched.

## 2. Status by area

| Area | Status | Evidence |
|---|---|---|
| A. Outfit pose = joint-wise union of the garments' fitting poses; composite pose clip; each garment's preferred pose kept separate from the outfit pose | Implemented, tested | `test_outfit_mixed_pose` COMPOSE, PLAN; `document_outfit_plan` |
| A. Arrangement transfer to the outfit pose by the body's skinning, reported per garment (joints, vertices moved > 0.1 mm and > 1 mm, max, mean) | Implemented, tested | `test_outfit_mixed_pose` PLAN, SETIN_JEANS_TRANSFER |
| A. Genuine conflicts refused with the reason (`FIT_POSE_CONFLICT` names both garments, both poses and the joint); transfer without a body (`POSE_TRANSFER_NEEDS_BODY`); garments with cloth attachments (`POSE_TRANSFER_UNSUPPORTED`) | Implemented, tested | `test_outfit_mixed_pose` COMPOSE, REFUSALS; `test_outfit_document` §5 |
| A. Tee + jeans, set-in tee + jeans, boxer briefs + tee (pattern / generator combinations) | Implemented, tested | `test_outfit_mixed_pose` TEE_JEANS, SETIN_JEANS, BOXER_TEE |
| A. Deterministic construction; per-garment diagnostics | Implemented, tested | bitwise reruns in `test_outfit_mixed_pose`, `diagnostic_outfit_stretch` |
| B. Settings model: every setting classified (per-triangle, per-particle, global-equal, global-outfit, collider, stage); no silent drop; conflicts refused (`OUTFIT_SETTINGS_CONFLICT`, `OUTFIT_SETTINGS_UNSUPPORTED`); differences reported as warnings | Implemented, tested | `test_outfit_mixed_pose` SETTINGS, REFUSALS, OPT_IN_IDENTITY; architecture §H |
| B. Per-particle body friction and seam passes (opt-in; empty = the unchanged scalar path) | Implemented, tested (bit-identical when filled with the scalar values, 120 steps) | `test_outfit_mixed_pose` OPT_IN_IDENTITY |
| C. Tee maximum stretch investigation (read-only) | Done; diagnostic only, no production change | §4.3; `diagnostic_outfit_stretch` (not a registered test) |
| D. Outfit engineering report: per-garment distribution (p50–p99.9, max), per-panel values, hotspots with location, nearest joint, sewing and cross-panel flags; categories kept separate; `acceptance.gate = null`; no pooled values | Implemented, tested | `OutfitAnalysis.h`; `outfit_report` in the CLI fit result; agent test; desktop panel |
| E. Interactive Outfit Builder operated through real Dear ImGui input events (scripted UI test) | Implemented, tested: see §5 for exactly what the script operates and checks. **Failed once in the full CTest run** (the unsaved-changes guard did not appear after an Undo-triggered rebuild under load; cause partly established, §6); passed in 5 other runs, 3 of them under load | `desktop_outfit_builder_ui` (CTest), `apps/desktop/tests/ui/outfit_builder_tee_jeans.json` |
| E. UI feedback: unsupported combinations, invalid placement, failed commands, long-running work, simulation failure, unsaved changes, missing textures | Implemented. Tested through the UI for: invalid placement (OUT_OF_RANGE), failed build (NO_VISIBLE_GARMENTS), long-running work (busy, progress), unsaved changes, missing texture. Simulation failure and unsupported combinations: implemented in the panel (plan errors and non-finite results are shown), **not driven by the UI script** | §5 |
| F. Agent and CLI: inspect, explain the outfit pose and settings (`explain_outfit_build` → `document_outfit_plan`), preview/apply with approval, arrange, fit as a job with progress and cancel, report and anomalies, render, compare, undo; same C++ engine, no Python simulator | Implemented, tested | `test_outfit_mixed_pose_agent.py` (real CLI and real desktop renderer), `test_outfit_agent.py` |
| G. Exact pattern conversion for more styles | **Unsupported** for the remaining styles (jeans, shorts, briefs, boxer briefs, blouse, set-in tee, revised skirt): their generators place closures and use polyline / arc outlines that the pattern model does not represent exactly. They stay refused with `CONVERSION_UNSUPPORTED` and the reason. No new conversion was added, because none would be exact | library `conversion.reason` |
| G. 2D fabric texture preview on the pattern canvas (visual only; the same uv mapping as the 3D shader; unavailable textures listed) | Implemented. **Partially verified**: compiled; not operated by the UI script, not captured | `PatternWorkspacePanel.h` |
| Outfit acceptance gate | **Not defined on purpose** (no basis to invent one) | — |
| Tucked-in tee inside jeans | **Not implemented as a product feature**; a diagnostic run shows it fails badly (§4.3) | `diagnostic_outfit_stretch` TUCKED |

## 3. Files

**New:**
- `cpp/fitting/OutfitPose.h`: fit-pose composition, composite pose clip, hold pose, skinning transfer and its report.
- `cpp/fitting/OutfitAnalysis.h`: stretch distribution, per-panel values, hotspots, the outfit engineering report.
- `cpp/fitting/tests/test_outfit_mixed_pose.cpp` (registered CTest).
- `cpp/fitting/tests/diagnostic_outfit_stretch.cpp` (diagnostic executable, not registered).
- `cpp/ui_test/ImGuiTestHooks.h`, `cpp/ui_test/ImGuiTestHooks.cpp`: Dear ImGui test-engine item hooks (inert unless enabled by the script driver).
- `apps/desktop/src/UiScriptDriver.h`: the `--ui-script` driver (real ImGuiIO mouse, keyboard and text events).
- `apps/desktop/tests/ui/outfit_builder_tee_jeans.json`: the Outfit Builder workflow script.
- `python/tests/test_outfit_mixed_pose_agent.py`.
- `docs/engineering/PHASE_13_IMPLEMENTATION_REPORT.md` (this file).

**Modified in this phase** (on top of the preserved Phase 8–12 changes):
- Engine: `cpp/fitting/OutfitBuilder.h` (plan with the outfit pose, settings model, staged settings, transfer report), `cpp/fitting/GarmentSimulation.h` (opt-in per-particle friction and seam passes), `cpp/scene/DeformableBodyCollider.h` (13 lines: optional per-particle friction pointer in the projection cache), `cpp/fitting/GarmentEngineeringAnalysis.h` (custom pose), `cpp/tools/engine_cli.cpp` (`document_outfit_plan`, `outfit_report`, timings), `cpp/fitting/CMakeLists.txt`.
- Tests: `cpp/fitting/tests/test_outfit_document.cpp` (§5 now expects the transfer instead of the refusal), `python/tests/test_outfit_agent.py` (step 8 previews tee + jeans).
- Desktop: `apps/desktop/src/OutfitWorkspacePanel.h`, `SimulationSession.h`, `AppShell.h`, `main.cpp`, `PatternWorkspacePanel.h`, `apps/desktop/CMakeLists.txt` (UI test); root `CMakeLists.txt` (hooks compiled into `imgui_lib`, `IMGUI_ENABLE_TEST_ENGINE`).
- Agent: `python/agent/tool_registry.py`, `langgraph_agent.py`, `python/schemas/tool_permissions.py`, `python/providers/llm_provider.py`.
- Docs: `OUTFIT_DOCUMENT_ARCHITECTURE.md`, `PROJECT_STATE.md`, `PRODUCT_ARCHITECTURE_AND_ROADMAP.md`, `docs/README.md`.

## 4. Key results

### 4.1 Mixed fitting poses (`test_outfit_mixed_pose`)

- **Tee + jeans.** Outfit pose `trouser_fit` (bind ∪ trouser_fit). The tee's arrangement is transferred through L_Hip and R_Hip: 482 of 1782 vertices move more than 1 mm (max 46.45 mm, mean 2.78 mm). The jeans, already in their own pose, are bit-identical to the jeans planned alone; the tee fingerprint `e46d0bed1ad46ef4` is unchanged. The plan is deterministic and survives save / load. Plan 268 ms.
- **Fit (3910 particles).** Finite, 420 steps, seam gap 0.028 mm, 0 particles inside the body, deterministic.
  - jeans: stretch p95 0.0563, max 0.3329;
  - tee: stretch p95 0.0457, max 0.5753.
- **Set-in tee + jeans.** Composite pose `a_pose+trouser_fit`. The jeans move with the shoulders (max 8.01 mm), the set-in tee with the hips (max 41.30 mm). Finite, seam gap 0.013 mm.
  - jeans: p95 0.0560, max 0.3865;
  - set-in tee: p95 0.0446, max 0.6575.
- **Boxer briefs + tee.** Outfit pose `trouser_fit`; the briefs document has no grain directions (own 0), so the combined material is not orthotropic. BoxerBriefs fingerprint `0x40462b5dfd4e413a` preserved.
- **Refusals.** Jeans + wide trousers: `FIT_POSE_CONFLICT` naming both garments, `trouser_fit` / `wide_stance` and joint L_Hip. Collision offset 6 mm vs 8 mm: `OUTFIT_SETTINGS_CONFLICT`. Arm-side rule on one garment: `OUTFIT_SETTINGS_UNSUPPORTED`.
- Note on "moved": the bind pose and a clip pose differ at float level, so every arranged vertex changes by at least rounding; the report therefore counts vertices moved more than 0.1 mm and more than 1 mm.

### 4.2 Settings

- The outfit simulates with the document's substeps / iterations (8 / 6). Each garment's own (4 / 6) is reported as a warning, not dropped.
- Body friction is per particle: jeans 0.1, tee 0.3. Seam passes are per garment (1 and 1).
- Opt-in identity: per-particle arrays filled with the scalar values give bit-identical positions over 120 steps (2128 particles).

### 4.3 Tee maximum stretch (diagnostic, read-only)

`diagnostic_outfit_stretch`, logs `D:\clo3d-p13\logs\diag_stretch_phase12behaviour.log` (before the settings model) and `diag_stretch_phase13.log` (after).

| Run | tee p95 | tee max | max edge |
|---|---|---|---|
| Skirt + tee, Phase 12 behaviour (tee's 4 substeps) | 0.0739 | 0.8494 | (84,85) |
| Skirt + tee, Phase 13 (outfit 8 substeps, per-particle friction) | 0.0433 | 0.4632 | (99,864) |
| Tee alone, own settings (E0) | 0.0701 | 0.7820 | (84,85) |
| E1: tee alone with the outfit's 8 substeps | 0.0450 | 0.6945 | (84,85) |
| E2: tee alone through a one-entry material table | 0.0715 | 0.8124 | (99,864) |

- **Location.** Every top hotspot is a sewn edge at the front neckline or the shoulder seam (nearest joints Neck, Head, R_Shoulder at 60–95 mm), 6–8 mm from the body, that is at the 8 mm contact offset. The skirt is 422 mm away, so the layering is not the cause.
- **Origin.** The edges are near rest before the fit (0.0049–0.0121). The peak (1.22 at step 149 in the Phase 12 behaviour) forms during the gravity ramp, when the neckline settles on the shoulders.
- **Factors.** Substeps are the main factor (E1). The tee alone already shows the same edge at 0.78, so it is a property of the tee's construction and contact, not of the outfit.
- **Rounding sensitivity.** E2 is not bitwise identical to E0: the per-triangle material path rounds differently from the scalar path. A single-edge maximum moves from 0.78 to 0.81 under rounding alone, so the maximum should be read as a hotspot indicator, not a stable metric; p95 moves from 0.0701 to 0.0715.
- **Deterministic:** the combined rerun is bitwise identical.
- **Tucked-in tee inside the jeans (TUCKED).** The plan succeeds (`trouser_fit`), the fit is finite, but the jeans end at p95 0.1843, max 2.2185, with 25 particles behind the inner layer at the waistband. The tee itself is at p95 0.0431. This is a verified failure of that arrangement, recorded as an observation; the product does not offer it.
- No production change came out of the investigation.

### 4.4 Engineering report

The CLI outfit fit returns `outfit_report` with per-garment sections (distribution, per-panel values, the most stretched edges with panel, rest and current length, position, sewing endpoint and cross-panel flags), warnings, verified failures, observations and not-measured items, each kept apart. There is no pooled outfit value and `acceptance.gate` is `null`.

## 5. What was and was not verified through the desktop UI

The scripted UI test drives the real desktop binary. Every action is a Dear ImGui mouse, keyboard or text event injected through `ImGuiIO` before `NewFrame`, on controls found by their labels through the test-engine item hooks (positions and clip rectangles recorded during the frame). Expectations read a JSON snapshot of the session, the document and the panel after each action, and files on disk.

**Result.** `clo3d_desktop --ui-script apps/desktop/tests/ui/outfit_builder_tee_jeans.json`: **UI_SCRIPT PASSED, 104 of 104 steps, exit code 0, 240 s** (log `D:\clo3d-p13\logs\ui_outfit_run11.log`). 35 clicks, 10 text or value entries, 1 tab navigation, 31 expectation steps with 90 checks. Registered as CTest `desktop_outfit_builder_ui`. It **failed once in the full CTest run** (§6). The final script (109 steps) also waits for the background rebuild that Undo starts, and checks that the document is an outfit and dirty before the unsaved-changes test. It passed standalone under artificial load (109/109) and twice through CTest under that load.

**Operated through the UI and checked** (in script order):

| Action in the UI | Checked |
|---|---|
| Tab navigation to the Outfit Builder; "New: tee + jeans" | outfit with jeans (layer 0) and fitted tee; busy; "Building outfit" feedback |
| Wait for the background assembly and fit (long-running work) | no plan error; outfit pose `trouser_fit`; jeans not transferred; tee preferred pose `bind`, transferred; plan warnings shown; finite fit; 2 metric rows; 2 stretch reports; "Fitted in" feedback |
| Open "Stretch distribution and hotspots" | tree node opens |
| Select the tee row; type "Graphic tee"; Rename | name changed, dirty, undo available, revision changed, 3D result not stale (a rename is render-only) |
| dy slider by text entry (0.01); "+Z" nudge | dy 0.01, dz 0.005, build stale |
| "Preview" | "Preview (nothing changed)", revision unchanged |
| "Reset placement" | dy = dz = 0 |
| dz = 0.5 (out of range) | rejected: error feedback containing `OUT_OF_RANGE`, dz still 0, revision unchanged |
| Layer 2; Undo; Redo; Undo | layer 2 → 1 (redo available) → 2 → 1 |
| Select the jeans; open "Parameters"; Inseam 0.74 | ok feedback, revision changed |
| Hide both garments (visibility checkboxes); Build & Fit | `NO_VISIBLE_GARMENTS` shown as an error ("Rejected"); two Undos restore visibility; (final script) Undo starts a background rebuild, which completes with a finite fit |
| Open "Fabrics and textures"; name "Indigo jersey"; Create fabric; select it; texture file `ui_missing_texture.png`; Apply texture | 2 fabrics; ok feedback; then the missing texture: warning feedback "not available", texture status not ok |
| Select the tee; open the "Fabric" combo; choose `fabric_2` | tee fabric `fabric_2` |
| "New: tee + jeans" with unsaved edits | "Unsaved changes" warning; revision and name unchanged |
| "Save / open"; path; Save | not dirty; ok feedback; file written (> 1000 bytes) |
| Build & Fit | busy, then: no plan error, pose `trouser_fit`, finite fit, 2 metrics, 2 stretch reports |
| "Render"; file name; "Render image" | render ok; "Rendered" feedback; PNG written (> 10,000 bytes) |
| "New empty outfit"; path; Open (twice) | 0 garments; first Open: "Unsaved changes" warning, nothing loaded; second Open: 2 garments, "Graphic tee", `fabric_2`, not dirty |
| Wait for the rebuild of the reopened outfit | finite fit, pose `trouser_fit` |

Final state of the reopened outfit: 2 garments, revision 9, fit finite (420 steps), seam gap 0.080 mm, combined stretch p95 0.061. The desktop runs at its interactive default of 4 substeps; the CLI and CTest results above use the document's 8.

**Defects found by the UI test and fixed:**
- the studio window is narrower than its button rows, so "New: tee + jeans" was placed partly outside the window. Button rows now wrap (`sameLineFor`).
- the driver's frame counter restarted on every frame while waiting, so waits never ended. Fixed in the driver.
- `BeginCombo` reports no label to the test hooks in this Dear ImGui version, so the panel now registers the combo (`uitest::noteItem`).
- clipped tab headers are not submitted by Dear ImGui at all, so the script navigates with the tab bar's scroll arrow until the panel's controls appear.

Wrong guesses in the script were corrected from the item dumps and the code: the first created fabric id, and the rename's stale flag (by design, a rename is render-only).

**Not verified through the UI:**
- the simulation failure path and unsupported-combination feedback (implemented; not triggered by the script);
- the 2D texture preview on the pattern canvas;
- Duplicate, Remove, Convert, yaw and the remaining nudge buttons (the commands behind them are tested through the CLI and agent paths);
- visual correctness of the rendered image. The script checks that the file is written and non-trivial, not its content. A manual look at `ui_tee_jeans_render.png` shows the tee over the jeans in the `trouser_fit` stance; that is an observation, not a test.
- the tab bar itself: at the default window width it still needs its scroll arrow, because its tabs do not fit.

## 6. Build and test commands, exit codes

Isolated build tree `D:\clo3d-p11\build` (MinGW GCC 12.2, RelWithDebInfo, unchanged flags); logs in `D:\clo3d-p13\logs\`.

| Command | Exit code | Time |
|---|---|---|
| `build.sh test_outfit_mixed_pose clo3d_engine_cli diagnostic_outfit_stretch test_outfit_document` (several rounds) | 0 | — |
| `test_outfit_mixed_pose.exe`, run 1 | non-zero: `computeSewnFingerprint` includes the placed mesh, so the check was wrong (changed to compare flat vertices, indices and sewing pairs); the briefs document has no grain (the check now handles both cases) | — |
| `test_outfit_mixed_pose.exe`, run 2 | 0 | under a concurrent build |
| `clo3d_engine_cli` after adding `document_outfit_plan` | first binary lacked the operation (stale object: source edited while compiling); touched and rebuilt; verified present | — |
| `diagnostic_outfit_stretch.exe` (Phase 13 behaviour) | 0 | — |
| `pytest test_outfit_mixed_pose_agent.py test_outfit_agent.py`, first | 1: `KeyError 'hotspots'` (the report key is `most_stretched_edges`; test fixed) | — |
| same, with `CLO3D_ENGINE_BIN` and `CLO3D_DESKTOP_BIN` | 0: 9 passed, 0 skipped (includes the real desktop render) | 568 s |
| render test after redirecting `CLO3D_RENDER_DIR` to the test's temporary directory (the first run had written `renders/tee_jeans.png` into the repository; that file, created by this test, was removed) | 0 | 107 s |
| `build.sh clo3d_desktop` (5 rounds for the UI harness and panel fixes) | 0 each | 771–1661 s |
| `clo3d_desktop --ui-script …` runs 1–10 | 3 (UI_SCRIPT FAILED): tab headers not reported (1–4), button outside the window (5), waits never ending (6), wrong stale expectation (7), wrong fabric id (8), combo not reported (9), Open guard not expected (10) | — |
| run 11 | **0 (UI_SCRIPT PASSED, 104/104)** | 240 s |
| Full build (`fullreg.sh`) | 0 (2 warnings, both `CLO3D_SHADER_DIR redefined`, as in Phase 12) | 2957 s |
| Full CTest (`-E test_backend_client_live_server --timeout 6000 -j 3`) | 8: 2 failures (below) | 10,072 s |
| `ctest -R desktop_outfit_builder_ui` alone | 0 | 214 s |
| UI script under artificial CPU load (3 concurrent `test_outfit_mixed_pose.exe`), script as in the full run plus a busy check | 3: busy at step 76, an Undo-triggered rebuild still running | — |
| same after the script waits for the rebuild | 0 (UI_SCRIPT PASSED, 109/109) | 304 s |
| `ctest -R desktop_outfit_builder_ui` under the same artificial load, final script, twice | 0, 0 | 329 s, 335 s |
| Full pytest: `pytest python/tests tests` (`CLO3D_LLM_MODE=mock`; engine and desktop binaries from this build) | 0: **499 passed**, 0 failed, 0 skipped (Phase 12: 495; this phase adds 4) | 704 s |

**Full CTest result** (one uninterrupted pass):

| | Count |
|---|---|
| Registered | 133 (Phase 12: 131; new: `test_outfit_mixed_pose`, `desktop_outfit_builder_ui`) |
| Run | 132 |
| Passed | **130** |
| Failed | 2: `test_boxer_briefs_motion_cloth` (known; exit 0xc0000409 from the test's own failure abort; `boxer_briefs_failures=11`, stretch p95 over the limit in all 11 clips; identical to Phase 12) and `desktop_outfit_builder_ui` (below) |
| Disabled | 1: `test_backend_client_live_server` |
| Timeouts | 0 |

**`desktop_outfit_builder_ui` in the full run (verified failure, cause only partly established).** The script failed at step 77 of 104 (125 s). After "New: tee + jeans" was clicked on the edited outfit, the unsaved-changes guard did not appear; a new tee + jeans outfit replaced the edited one (revision 1). The same script passed standalone (run 11) and alone through CTest (214 s).
- Established: Undo and Redo rebuild the whole outfit in the background (`SimulationSession::undoDocument` → `rebuildFromDocument`). The script's last Undo therefore starts an assembly and fit that, under load, is still running when the guard is tested. This was reproduced under artificial load (busy at that step). The script now waits for that rebuild, as a user would see the progress, and passes under load.
- Not established: why the guard did not fire in the full run. The guard requires an outfit document that is dirty and no pending confirmation. No code path found clears the dirty flag or the outfit kind while a rebuild runs. Whether a click during a background rebuild can bypass the guard remains open. The final state of that run does show that the edited outfit was discarded, so this is treated as a possible product defect, not as test noise.

**Metric equivalence.** METRIC and GATE lines were compared field by field with `D:\clo3d-p12\compare\cmp.py`. Only timing fields were ignored (`*_ms`, `ms`, `pose_us`, `wall_s`). Output: `D:\clo3d-p13\logs\cmp_vs_p12.txt`.
- Against Phase 12's full run: 1594 keys in each run, all present in both, **1593 identical** in every non-timing field.
- The one difference is `METRIC async_build` in `test_layered_outfit`: `polls`, `phases` and `last_progress` count the test's polling of a background build (thread timing); `identical_to_sync=1` holds in both. The same field differed between Phase 9 and Phase 12.
- This covers every registered garment fit and fingerprint, all 11 BoxerBriefs gate rows, and the footwear, sock, accessory, saree and school uniform metrics.

**Non-METRIC differences (outfit tests, investigated).** `test_outfit_document` prints its own lines:
- §5 (`RULES`): Phase 12 refused jeans + tee with `FIT_POSE_CONFLICT`; Phase 13 refuses it without a body (`POSE_TRANSFER_NEEDS_BODY`) and plans it in `trouser_fit` with the body. Intended.
- §6, skirt + tee:

  | | Phase 12 | Phase 13 |
  |---|---|---|
  | Assembly (inner skirt alone, its own settings) | 25,987 ms | 25,960 ms |
  | Final fit | 36,467 ms | 68,986 ms |
  | Combined seam gap / stretch p95 | 0.000 mm / 0.0567 | 0.076 mm / 0.0319 |
  | Skirt p95 / max / outward | 0.0393 / 0.3023 / 0.999 | 0.0136 / 0.1980 / 0.995 |
  | Tee p95 / max / outward | 0.0700 / 0.8715 / 1.000 | 0.0492 / 0.5065 / 0.976 |

  Cause: the final fit now runs at the outfit's 8 substeps instead of the outer tee's 4 (twice the time), with per-particle friction and per-garment seam passes instead of the tee's values for every particle. The diagnostic factor runs (§4.3, E1) attribute most of the stretch change to the substeps. The small increase in seam gap (0.076 mm) and the lower outward fraction of the tee (0.976) are recorded as observations; there is no gate.

## 7. Protected values

- **Production CPU solver:** remains the authority; the GPU solver remains experimental and non-equivalent. The only solver-adjacent change is opt-in: per-particle friction and seam passes, used only when an outfit fills them. With empty arrays the code path and its arithmetic are the previous ones; with arrays filled with the scalar values the result is bit-identical (tested).
- **Unchanged:** the 8 mm body collision offset, acceptance thresholds, waivers, material estimates, SMPL weights, solver arithmetic ordering, registered garment construction, BoxerBriefs construction and the CMake floating-point policy.
- **BoxerBriefs:** fingerprint `0x40462b5dfd4e413a` is preserved: the full run's log shows `METRIC boxer_briefs_fingerprint fnv1a=40462b5dfd4e413a (identical on rebuild)` and `PASS: Active fingerprint 40462b5dfd4e413a preserved byte-for-byte`, and `test_outfit_mixed_pose` asserts it inside a boxer briefs + tee outfit. `test_boxer_briefs_motion_cloth` still fails on stretch in all 11 clips (`boxer_briefs_failures=11`), with gate rows identical to Phase 12. Neither its test, its criteria nor any material estimate was changed.
- **Provenance:** physical fabric presets stay ESTIMATED. No physical validation is claimed.

## 8. Performance

| Operation | Time |
|---|---|
| Outfit plan, tee + jeans (both garments built, transfer) | 268 ms |
| Layered assembly (jeans fitted alone) | 24.1 s |
| Final fit, tee + jeans, 3910 particles, 420 steps | 88.4 s (measured while a build was running) |
| Set-in tee + jeans: assembly / final fit | 19.4 s / 88.8 s (same conditions) |

| Skirt + tee final fit (`test_outfit_document` §6, full CTest at -j 3) | 69.0 s (Phase 12: 36.5 s at 4 substeps) |
| `test_outfit_mixed_pose` (all sections, full CTest at -j 3) | 297 s |
| Desktop UI workflow (create, build and fit, edits, Undo rebuild, second build and fit, render, reopen and rebuild) | 240 s standalone (104 steps); 304–335 s under artificial load (109 steps) |
| Agent tests (`test_outfit_mixed_pose_agent.py` + `test_outfit_agent.py`, real CLI and desktop render) | 568 s for 9 tests |

The outfit's 8 substeps double the final fit time compared with Phase 12's use of the tee's 4. No optimisation was attempted.

## 9. Risks and open items

- The outfit's 8 substeps change the combined-fit metrics of every outfit compared with Phase 12, where the outer garment's 4 were used (`test_outfit_document` §6 values differ; see §6).
- A large transfer (the tee moves up to 46 mm at the hips) starts the fit from a skinned arrangement that was not designed for that pose. The fit converges in the tested cases, but no gate checks this.
- The single-edge maximum stretch is rounding-sensitive (§4.3).
- Tucking a garment inside an outer layer fails (§4.3); outfits should keep the documented layer order.
- The unsaved-changes guard was bypassed once in the full CTest run, discarding an edited outfit (§6). The cause is not established; until it is, treat New / Open during a background rebuild as risky.
- Undo and Redo rebuild and refit the whole outfit in the background (several minutes under load). This is correct but slow for a pure document edit such as a layer change.
- `test_boxer_briefs_motion_cloth` remains failing (stretch in all 11 clips). It was not changed.

## 10. Final repository state

- Branch `main`, HEAD `ecc0115` (unchanged); nothing staged; no commit, push, reset, restore, stash, rebase or clean was run.
- Compared with the Phase 13 baseline file list (`D:\clo3d-p13\baseline\FILELIST.txt`, 361 paths), no path disappeared. 13 paths are new in the status list. Of these, 3 were unmodified tracked files that this phase modified: `CMakeLists.txt`, `apps/desktop/CMakeLists.txt`, `cpp/fitting/GarmentSimulation.h`. The other 10 are new files: `OutfitPose.h`, `OutfitAnalysis.h`, `test_outfit_mixed_pose.cpp`, `diagnostic_outfit_stretch.cpp`, `ImGuiTestHooks.h/.cpp`, `UiScriptDriver.h`, `outfit_builder_tee_jeans.json`, `test_outfit_mixed_pose_agent.py` and this report. Every other changed file was already in the baseline and keeps its earlier changes.
- Line endings: `main.cpp` CRLF (1549 lines); all other edited files LF.
- External worktrees not modified: `D:\clo3d-accessories-worktree` (HEAD `eb78d71`, last commit 2026-11-22), `D:\clo3d-footwear-worktree` (HEAD `a55659c`, 2026-11-08), `D:\clo3d-footwear-integ3` (not a git repository; directory dated 2026-11-10).
- Test outputs of the UI script and renders are written in the build tree (`D:\clo3d-p11\build\apps\desktop`), not in the repository.
