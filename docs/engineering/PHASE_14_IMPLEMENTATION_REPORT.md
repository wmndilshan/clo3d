# Phase 14 implementation report: document integrity, async job safety and workflow reliability (2026-12-06)

> **Updated 2026-12-23.** Sections 1–10 describe the first pass (2026-12-06). A second pass re-audited it on the current code, corrected some of its claims and closed further data-loss paths: see **section 11**, which takes precedence.

Architecture: [`OUTFIT_DOCUMENT_ARCHITECTURE.md`](OUTFIT_DOCUMENT_ARCHITECTURE.md), section I. This report records what was found, what was changed, how it was verified and what was not verified.

Evidence words used here:
- **root cause established**: the mechanism is shown by a deterministic reproduction.
- **suspected**: plausible, not shown.
- **prevention implemented**: the code now prevents it.
- **regression reproduced**: the failure was produced on purpose.
- **test passed**: an automated test of it passes.
- **not reproduced** / **not verified**.

## 1. Initial state

- Branch `main`, HEAD `ecc0115`. Nothing staged. Phases 8–13 are uncommitted in the worktree (374 paths).
- The worktree was preserved before any edit in `D:\clo3d-p14\baseline\`: `worktree-changes.tar`, `tracked.diff`, `FILELIST.txt`, `initial_status.txt`, `initial_diffstat.txt`, `HEAD.txt`. Phase 11–13 evidence stays in `D:\clo3d-p11\` … `D:\clo3d-p13\`.
- The Phase 13 desktop binary is kept for comparison: `D:\clo3d-p14\phase13_bin\clo3d_desktop.exe`.
- Line endings were checked before editing. `main.cpp` and `AppShell.cpp` are CRLF and stay CRLF; every other edited file is LF.
- The Phase 13 full CTest run had one unexplained failure: `desktop_outfit_builder_ui` step 77, where an outfit with unsaved changes was replaced by New without the warning being shown.

## 2. P0: the data-loss defect

### 2.1 Root cause

**Root cause established** (deterministic reproduction, Phase 13 binary, real widgets, single clicks).

The Phase 13 guard was a panel member `pendingDiscard_` holding the label of the last guarded button:
- the first click on New/Open with unsaved changes stored the label and showed a warning;
- a second click on the same button discarded the changes.

The stored label was:
- not bound to the document, its revision or its edits;
- never cleared except by the guard itself;
- independent of the warning text. Asynchronous build messages overwrote the feedback line every frame they changed.

So an "armed" confirmation could outlive its warning and be consumed later by an unrelated single click.

Reproduction script, `D:\clo3d-p14\repro\armed_guard_repro_both.json`; the same script ran against both binaries:
1. create tee + jeans, rename the tee (unsaved);
2. click New: the warning appears;
3. click Build & Fit: the build status replaces the warning;
4. click New once, with no warning on screen.

| Binary | Result | Log |
|---|---|---|
| Phase 13 | **regression reproduced**: step 18 fails; the tee is back to "Grown-on Sleeve Tee"; the edit is lost (exit 3) | `D:\clo3d-p14\logs\repro_both_on_p13.log` (also `repro_p13_armed_guard.log`, earlier run) |
| Phase 14 | **test passed**: 18/18; the edit survives (exit 0) | `D:\clo3d-p14\logs\repro_both_on_p14.log` |

**Suspected, not established:** the exact trigger in the Phase 13 full run. That run showed no earlier warning, so a second activation was needed. Real OS mouse or focus events reaching the window during script mode on a loaded machine are plausible. Prevention implemented: script runs now drop all OS input events every frame (`main.cpp`, `io.ClearEventsQueue()` before the scripted events). The original full-run failure was **not reproduced** separately.

### 2.2 Other defects found in the audit (all now prevented)

| Defect | Status |
|---|---|
| Switching garment in the Garment tab replaced a document with unsaved changes by a default document, silently (`selectGarment` → `syncNewDocumentForKind`) | prevention implemented, test passed (scenario 4) |
| "Re-fit garment" on a parametric document reset it to its default document (edits lost) | prevention implemented: it rebuilds from the open document |
| File-menu New/Open, studio Open, Pattern workspace New, agent "Reload Updated Project": no guard at all | prevention implemented (all call the guarded session functions) |
| Open replaced the document and cleared undo before building, then reported failure if the build failed (partial replacement, misleading message) | prevention implemented: atomic open, build problem reported separately; test passed (scenarios 2, 7) |
| A refused outfit plan (e.g. `NO_VISIBLE_GARMENTS`) cleared the installed results first | prevention implemented: plan first; test passed (scenario 7) |
| New empty outfit did not stop a running build nor clear its results | prevention implemented (`beginReplacement`) |
| Background results installed without checking they belonged to the open document | prevention implemented: owner check; test passed (scenario 5) |
| Appearance and simulation-quality changes were saved with the document but did not mark it unsaved | prevention implemented |
| Launch with `--project` silently overwrote the opened document's saved quality with the launch default | found by the new texture test; prevention implemented (only `--accurate` overrides) |
| Engine CLI `document_create` (single garment) overwrote an existing file with no history | prevention implemented: kept in `<path>.history/` like every other save |

## 3. Design (smallest coherent change)

There is one document model and one command path. The rules are in C++:
- `cpp/fitting/DocumentLifecycle.h`, free of UI and threads:
  - `buildKey(doc)`: what determines the built garment;
  - `DocStamp`: generation and epoch;
  - `ReplacementGuard`.
- `SimulationSession`:
  - `replaceDocument` and `resolvePendingReplacement`;
  - job ownership;
  - key-based undo / redo.

The panels only display the session state and the "Unsaved changes" window. Full model: architecture section I.

Invariants and where they are checked:

| Invariant | Mechanism | Tests |
|---|---|---|
| A dirty document is protected during all async work | guard in the session, independent of panel state and messages | scenarios 1, 2, 4; UI script steps 1–2; stress A |
| B confirmation bound to identity and revision; repeated clicks do not bypass it | pending question stamped (generation, epoch); `CONFIRMATION_PENDING`; `STALE_CONFIRMATION` | guard unit test (1000 requests); scenario 4 (500); UI script steps 1, 4; stress B |
| C async results owned; a stale job never overwrites | job `Owner` {generation, build key, revision}, checked on install | scenario 5; UI script step 5; stress C |
| D revision/dirty consistent; rejected commands change nothing; render-only edits keep the construction | key comparison; atomic parameter rollback | unit test classification; scenario 7; stress D |
| E atomic New/Open | validate, then replace everything together | scenarios 2, 3, 7 |
| F save marks only the saved snapshot | synchronous save + epoch; any later edit sets dirty | scenario 6; stress F |

Async policy. Unsafe actions are never silently ignored:
- a replacement asks or is refused, with a typed code;
- an edit during a build is allowed, and the build's result is then discarded if it no longer matches;
- cancel is reported;
- failures leave the document untouched.

The agent has no direct handle on the desktop document. Its changes reach the desktop only through "Reload Updated Project", which is guarded and returns the same typed `UNSAVED_CHANGES` / `CONFIRMATION_PENDING` responses.

## 4. Tests added

| Test | What | Result |
|---|---|---|
| `test_document_lifecycle` (`cpp/fitting/tests`) | build-key classification of commands (5 render-only, 6 construction), undo restores the key, save/load keeps it; guard rules (1000 repeated requests refused, single-use bound authorization, stale detection); key cost | test passed |
| `test_desktop_document_lifecycle` (`apps/desktop/tests`) | the real `SimulationSession`, no window; builds held at `assemble_begin` / `publish` by a test hook (no sleeps, no load): scenarios 1–8 and a seeded stress with invariant checks after every step (2 seeds × 400 steps) | test passed (`D:\clo3d-p14\logs\desktop_lifecycle.log`) |
| `desktop_document_lifecycle_ui` | the same interleavings through real widgets: unsaved edit + New + Build & Fit + repeated New; Cancel during the build; Cancel build; stale answer after Undo; stale completion after +Z; Undo back to the installed state; Save and continue; failed save; Discard | test passed, 77/77 steps |
| `desktop_outfit_builder_ui` (updated) | Phase 13 workflow, now with the question: New → Cancel; Open → second click refused (`CONFIRMATION_PENDING`) → Discard opens | test passed, 115/115 steps |
| `desktop_texture_preview_ui` | 2D texture preview (section 6) | see section 6 |

Scenario results (`test_desktop_document_lifecycle`):
1. Dirty + active rebuild + New: asked. The build completed while the question was open; the question stayed and nothing was replaced. Cancel kept the document; Discard during a new build stopped the build and replaced the document.
2. Dirty + active rebuild + Open: asked. Discard stopped the held build, which was never installed, and opened the file atomically.
3. Clean + active rebuild + New / Open: replaced at once; the old build was stopped.
4. Pending question + 500 repeated requests (New, Open, garment switch, New pattern, New project): all refused, none replaced. A Discard after an edit was refused as stale. An answer with no question pending did nothing.
5. Stale completion: a construction edit during the build discarded the result (counted). A rename during the build installed it.
6. Save during a build: the file equals the open document, and still equals it after the build installs. Save and continue writes the edit before replacing. Never-saved document: `SAVE_PATH_REQUIRED`. Unwritable path: `SAVE_FAILED`; the question and the document are kept.
7. Cancel: reported; the document is untouched. Refused plan: installed results kept. Missing file: refused before asking. File removed between question and answer: Discard fails and nothing is replaced. Corrupt file: refused. Rejected command: nothing changes. A failing background *fit* could not be induced deterministically: **not reproduced**.
8. Undo/redo: 4 history steps reused the fit (render-only undo/redo, undo to the installed state, redo during a build back to the installed state), 2 rebuilt (construction changes).

Stress: seeds 1405 and 20261206, 400 steps each, 13 action kinds (rename, placement, held or free build, release, undo, redo, New, Open, answer Cancel/Discard/Save, cancel build, save, frames, rejected command). Invariants were checked after every step. 112 replacement requests were refused and 7 replacements made by answers. The 37.2 s run passed.

## 5. P1: undo/redo invalidation

Phase 13 started a full rebuild on every undo and redo of a document garment. Phase 14 compares build keys and acts as follows:
- render-only differences, or a return to the installed state: no rebuild;
- otherwise: rebuild, as for any construction change.

A command's classification comes from the key difference, not from an op-name list. Assigning a physically identical fabric, or adding an unused fabric, is therefore render-only.

Measured in `test_desktop_document_lifecycle`, a one-tee outfit, main-thread call time:

| Operation | Phase 14 | Phase 13 equivalent |
|---|---|---|
| undo render-only (rename) | 0.21 ms, no build | full rebuild start (≈22.6 ms here + background assembly + final fit) |
| redo render-only | 0.18 ms | same |
| undo to the installed state (unbuilt placement) | 0.17 ms | same |
| redo / undo of a construction change | 21.7 / 21.2 ms (rebuild start, assembly in background) | same |
| build key | 0.24 ms (2-garment outfit) | – |

## 6. P2: 2D fabric texture preview

The Phase 13 preview on the pattern canvas was implemented but never operated. Two things made it testable:
- the Pattern workspace fabric library got texture controls on the same `update_fabric_visual` command: file, repeat, rotation, Apply, Remove, and a list of unavailable textures;
- the harness now exports what the canvas drew (textured piece count, texture problems).

Test `desktop_texture_preview_ui` opens a fixture pattern document whose pieces use `stripe.png`. Fixtures are in `apps/desktop/tests/ui/fixtures/` and are copied into the build tree. The script checks:
- the preview toggle;
- repeat and rotation (new revision, fingerprint unchanged, 3D garment still current);
- a missing file (`TEXTURE_MISSING`, plain colour, reference kept);
- an invalid file (other code);
- changing back, Remove, re-apply;
- save next to the texture (File > Save Project As…) and reopen (File > Open Project…): reference, repeat and rotation persist, the preview shows again, and the construction fingerprint is unchanged.

Result: **test passed**, 64/64 steps (targeted run and full CTest). The evidence is the harness state (`/pattern/textured_pieces`, `/pattern/texture_problems`), not a visual comparison; no screenshot was captured, so the drawn appearance is **not verified** by image.

Undo of a texture edit is covered headlessly by `test_desktop_document_lifecycle` (render-only undo, no rebuild). Pressing the Pattern panel's own Undo button after the side column has been scrolled had no effect in the UI script: the press landed at the button's pre-scroll position. The driver changes made for scrolled columns (wheel over the item, settle wait, scroll reset) did not fix it, and the cause is **not established**. The script re-applies the texture instead (section 9).

## 7. Validation

**Full CTest** (`D:\clo3d-p14\fullreg.sh`, build tree `D:/clo3d-p11/build`, same flags as Phases 11–13):
- `cmake --build -j 6`: rc 0 (491 s).
- `ctest -E test_backend_client_live_server --timeout 6000 -j 3`: rc 8 (10,874 s). 137 tests registered, 136 run (the live-server test is excluded as in earlier phases).
- **135 passed, 1 failed.** The failure is `test_boxer_briefs_motion_cloth`, the known failure, with the same signature as Phase 13 (`CLO3D_CHECK FAILED: failures == 0`, exit 0xc0000409). It was not changed.
- All Phase 14 tests passed in the full run, as did `desktop_outfit_builder_ui` (the Phase 13 failure) under `-j 3`.
- Logs: `D:\clo3d-p14\logs\full_ctest.log`, `full_LastTest.log`, `full_status.txt`.

**Metric comparison with Phase 13** (`cmp.py`, timing fields ignored): 1594 keys in both runs; 1593 are identical. The one difference is `async_build` progress polling (polls 303 → 353, phases 4 → 5, last_progress 0.96 → 0.00), with `identical_to_sync = 1` in both runs. This is the same polling-only difference accepted in Phases 12 and 13. Evidence: `D:\clo3d-p14\logs\compare_p13_p14.txt`.

**BoxerBriefs fingerprint** `0x40462b5dfd4e413a`: 4 occurrences in the Phase 13 log and 4 in the Phase 14 log. Unchanged.

**pytest** (`CLO3D_LLM_MODE=mock`, `python -m pytest python/tests tests -q`): rc 0, **499 passed, 0 failed, 0 skipped** (930 s; 59 deprecation warnings). Same count as Phase 13 (499). Log: `D:\clo3d-p14\logs\pytest_full.log`.

**Performance** (`test_desktop_document_lifecycle`, main-thread times):

| Operation | Time |
|---|---|
| save | 49 ms |
| cancel: request to stop | 6.6 ms |
| cancel: join | 21 ms |
| Discard + replace during a build | 42.8 ms |

Undo and redo times are in section 5.

**Data-loss repro** (binary-neutral script `D:\clo3d-p14\repro\armed_guard_repro_both.json`): **regression reproduced** on the Phase 13 binary (fails at step 18, `repro_both_on_p13.log`); **test passed** on Phase 14 (18/18, `repro_both_on_p14.log`).

## 8. Protected values

Not changed:
- the production 8 mm body collision offset;
- acceptance thresholds and waivers;
- estimated fabric properties (provenance stays ESTIMATED);
- SMPL weights;
- solver arithmetic and ordering;
- registered and BoxerBriefs construction (fingerprint check in section 7);
- floating-point compiler policy.

`test_boxer_briefs_motion_cloth` is unchanged and still fails (section 7). No physical validation is claimed. The CPU solver remains the reference. No Python simulator was added.

## 9. Risks and open items

- Cancel joins the worker on the UI thread. Measured at 21 ms here (6.6 ms request-to-stop). It could be longer for large outfits mid-chunk; it is bounded by `outfit::assemble`'s cancel checks.
- A rename-only edit during a build installs the result. Any construction edit discards it, and the user must click Build & Fit again. This is intended; the stale count is visible to tests.
- The exact trigger of the Phase 13 full-run failure is suspected, not established (section 2.1).
- No window-close guard: closing the application with unsaved changes still exits without asking. **Implemented in the second pass** (section 11).
- The undo stack holds full document copies (unchanged from Phase 13).
- UI driver: a click on the Pattern panel's Undo button after a side-column scroll lands at the stale position (section 6). Cause not established; the texture script avoids that step. Undo itself is covered headlessly.
- A failing background *fit* could not be induced deterministically (scenario 7): **not reproduced**.

## 10. Final repository state

- Nothing was committed or pushed. No destructive Git operation was run.
- `git status -uall` shows 383 entries against a 374-entry baseline taken at the start of the phase. Every baseline entry is still present. The 9 new files:
  - `cpp/fitting/DocumentLifecycle.h`
  - `cpp/fitting/tests/test_document_lifecycle.cpp`
  - `apps/desktop/tests/test_desktop_document_lifecycle.cpp`
  - `apps/desktop/tests/ui/document_lifecycle.json`
  - `apps/desktop/tests/ui/texture_preview.json`
  - three fixtures in `apps/desktop/tests/ui/fixtures/`
  - this report
- Line endings preserved: `main.cpp` and `AppShell.cpp` are CRLF throughout (CR count equals line count); the other edited sources are LF.
- External worktrees were not modified. `D:\clo3d-accessories-worktree` and `D:\clo3d-footwear-worktree` were checked read-only; `D:\clo3d-footwear-integ3` is not a Git worktree at its root and was not touched.
- Phase 11–13 evidence directories (`D:\clo3d-p11` … `D:\clo3d-p13`) were left in place. The Phase 14 evidence is in `D:\clo3d-p14`.

## 11. Second pass (2026-12-23)

### 11.1 Starting point

- Branch `main`, HEAD `8dc35d5` (it contains the first pass). 44 status entries, nothing staged: an uncommitted desktop UI redesign (`AppShellStudio.cpp`, `StudioUI.h`, `AppShell.*`, `main.cpp`), agent / API changes and images. Saved in `D:\clo3d-p14\baseline\` before editing.
- **The evidence directories cited in sections 1–10 (`D:\clo3d-p11` … `D:\clo3d-p14`) no longer existed**, nor did the external worktree directories. The earlier logs, the Phase 13 binary and the repro runs could not be re-checked. `D:\clo3d-p14` now holds only second-pass files.
- The first pass had been tested before the UI redesign, so everything was built again (new tree `D:\clo3d-p14\build`) and measured again.

### 11.2 Corrections to the first pass

| Earlier claim | Finding |
|---|---|
| Every replacement path is guarded (window close listed as open) | Four more paths could lose work: see 11.3 |
| The agent cannot bypass the safeguards (section 3) | **Wrong for the agent's own session document:** create / open replaced it with unsaved changes *and* cleared its undo history |
| Every save keeps the overwritten file (section 2.2) | Only in the engine CLI, and not when `rev-N.json` already held different content. The desktop kept nothing |
| 2D texture preview: test passed | The test read state only. **The drawn preview was wrong:** one texture repeat, with its border smeared over the rest of the piece |
| A failing background build could not be induced | Now injected at two points. Before, an exception on the worker ended the application |

The Phase 13 root cause (section 2.1) was not re-investigated. The exact trigger of the original full-run failure is still **suspected, not established**.

### 11.3 Defects fixed

| Defect | Cause | Fix | Test |
|---|---|---|---|
| Closing with unsaved changes exited silently (File > Exit, palette, Alt+F4, title bar) | each only set GLFW's close flag, which ended the main loop | the flag is a request handled by the same guard as New / Open | scenario 11; `desktop_close_unsaved_ui`, `desktop_close_clean_ui` |
| Saving could overwrite another project without a copy; the "Save to" default was the last opened path | no check of what was on disk | previous content kept in `<path>.history/` when it is not what the session last read or wrote; free default name | scenario 12; `test_document_lifecycle` 2b |
| CLI save lost a state when `rev-N.json` was already taken | existence check only | shared `keepOverwrittenFile` compares content | `test_document_lifecycle` 2b |
| An exception during a background build ended the application | not caught on the worker | job fails with `BUILD_EXCEPTION` | scenario 10 |
| Loading a saree outfit changed state before the answer and reported "Loaded" when refused; a discarded document was asked about again | not routed through the guard; early return skipped the document reset | guarded; reset on every path | scenario 13 |
| Agent / API create and open discarded unsaved session documents | no check | `UNSAVED_CHANGES`; discard needs `discard_unsaved` and approval | `test_document_lifecycle_agent.py` |
| Agent / API: an edit during a save was marked saved; an older result could overwrite a newer document | state read before an awaited engine call | versioned store, `DOCUMENT_CHANGED` | same file (calls held at a known point) |
| 2D texture preview did not repeat | the Dear ImGui OpenGL backend's clamp sampler overrides the texture's `GL_REPEAT` (**root cause established**) | sampler unbound for these triangles | pixel check in `desktop_texture_preview_ui` |

Scenario 12 also failed on the first version of the save fix (the "known file" record survived a document replacement); that was corrected before the final runs.

### 11.4 2D texture preview, verified by image

Captures in `images/phase14/`: `texture_preview_2d_before_fix.png`, `texture_preview_2d.png`, `texture_preview_2d_scale_rotation.png` (0.05 m, 30°), `texture_preview_2d_missing.png`. By eye, 2D and 3D show the same stripe direction and density. Light / dark changes along one row of the piece: 8 before, 42 after; the test requires at least 16.

### 11.5 Validation (final code)

| Run | Result |
|---|---|
| `ctest -E test_backend_client_live_server --timeout 6000 -j 4` | rc 8, 7,774 s. 139 registered, 138 run, **137 passed, 1 failed**, 1 excluded (the disabled live-server test), 0 timeouts |
| `python -m pytest python/tests tests -q` (`CLO3D_LLM_MODE=mock`, new engine and desktop binaries) | rc 0, **506 passed, 0 failed, 0 skipped**, 870 s (499 + 7 new) |
| Stress in `test_desktop_document_lifecycle` | seeds 1405 and 20261206, 400 steps each: 111 replacement requests refused, 8 replacements by an explicit answer, no data loss |

- The failure is `test_boxer_briefs_motion_cloth`: `boxer_briefs_failures=11`, fingerprint `40462b5dfd4e413a`. Its stretch p95 in all 11 clips equals the production row (8 / 8) of `COLLISION_OFFSET_AND_SURFACE_CLEARANCE_VALIDATION.md` to the four digits given there.
- `desktop_outfit_builder_ui` (the Phase 13 failure) passed in both runs, 115 / 115 steps.
- **Phase 13 metric comparison: not done.** The Phase 13 and first-pass logs are gone. Instead: the only engine files changed are `DocumentLifecycle.h`, `OutfitBuildJob.h` (a `try` around the same call) and `engine_cli.cpp` (save path); no solver, collision, pattern, material or threshold file changed, and every registered gate gives the expected result. The metrics of this run are in `D:\clo3d-p14\logs\full_LastTest.log` for the next comparison.

| Operation (full run, `-j 4`) | Time |
|---|---|
| undo / redo, render-only | 0.31 / 0.20 ms |
| undo / redo, construction (starts a background rebuild) | 28.6 / 21.0 ms |
| save | 11.9 ms (up to 309 ms seen while a build was running) |
| cancel request to stopped | 26.2 ms |
| Discard and replace during a build | 29.3 ms |

Open duration, UI frame times during builds and per-command-category latencies were **not measured** separately.

### 11.6 Remaining limitations

- Windows sign-out / shutdown and a killed process or crash are not guarded; there is no autosave.
- Saree outfit, school uniform, footwear and accessory settings are not part of a garment document: they have no unsaved-changes state, so closing does not ask about them.
- The Pattern panel's Undo button after a column scroll (section 6) was not investigated further.
- The question window is not modal. If another dialog is open when the window is closed, that dialog must be closed before the question can be answered.
