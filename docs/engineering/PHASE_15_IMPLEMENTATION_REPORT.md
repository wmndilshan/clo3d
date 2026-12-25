# Phase 15 implementation report: editing lifecycle, recovery and reliability (2026-12-23)

How it works now: [`EDITING_LIFECYCLE_AND_RECOVERY.md`](EDITING_LIFECYCLE_AND_RECOVERY.md). This report records what was found, changed, tested and measured. Earlier phases: [`PHASE_14_IMPLEMENTATION_REPORT.md`](PHASE_14_IMPLEMENTATION_REPORT.md).

Words used:
- **implemented**: the code does it.
- **tested**: an automated test of it passed in this phase.
- **proven for the tested cases**: the test would fail if the work were lost. It says nothing about cases that were not tested.

## 0. Starting point

- Branch `main`, HEAD `8dc35d5`, 63 status entries, nothing staged. The worktree was saved in `D:\clo3d-p15\baseline\` before the first edit.
- Phase 14 evidence (`D:\clo3d-p14`) was only read. Its binaries are the "before" version for comparisons.
- Phase 14 result: 139 CTests registered, 138 run, 137 passed; pytest 506 passed. The one failure is `test_boxer_briefs_motion_cloth`.
- New build tree: `D:\clo3d-p15\build` (RelWithDebInfo, MinGW GCC 12.2). Logs: `D:\clo3d-p15\logs`.

## 1. Implemented and verified

### 1.1 Defects fixed

| What a user could experience before | Cause | Now | Test |
|---|---|---|---|
| Saree, footwear and accessory settings were lost on close or load, without a question | no unsaved state outside the garment document | unsaved state, undo / redo, and Save / Discard / Cancel for all three | `test_editing_lifecycle`, `test_desktop_editing_contexts`, `desktop_settings_lifecycle_ui` |
| All unsaved work was lost when the application crashed or was killed | no autosave | recovery copy, offered at the next start | `desktop_recovery_kill_restart` |
| "Load outfit", interrupted by the document question, loaded the saree without the file's footwear and accessories | the action was resumed only in part | all parts together, after all answers | `test_desktop_editing_contexts` (loading) |
| A failure while saving an outfit, footwear or accessory file could destroy the previous file | file truncated, then written, up to three times | written once to a temporary file, flushed, renamed | `test_editing_lifecycle` (reader during 100 writes: no mixed content) |
| Saving settings could overwrite another file without a copy | no check | previous content kept in `<path>.history/` | `test_desktop_editing_contexts` |
| Choosing another shoe, or "Clear Outfit", discarded settings for good | definition replaced in place | can be undone | same; UI script |
| An error in the footwear build ended the application | exception left the worker thread | reported; the footwear on the avatar stays | same (failure injected) |
| Editing, undoing or opening during a two-garment build froze the window for about 0.6 s | the main thread waited for the old worker | about 0.19 s (section 6) | `test_desktop_document_lifecycle` scenario 14 |
| A finished service job could be reported as failed, or stay "running" | a failed notification was treated as a job failure; tasks were held only weakly | notification failures are separate; tasks are held until done | `test_job_reliability.py` |
| A failed render removed the previous picture | old file deleted first | replaced only by a verified new picture | `test_job_reliability.py` |

### 1.2 Crash recovery: what is proven

`desktop_recovery_kill_restart` runs the real application four times in one folder, with real input events:

1. A saved project is edited, a footwear setting is changed, and the process ends at once (no cleanup).
2. The next start offers the work. Restoring brings back the edit and the setting as unsaved changes. The project file is unchanged until the user saves; that save keeps the previous version in `.history/`.
3. The next start offers nothing. New unsaved work is made and the process is ended again.
4. A truncated copy is added. The next start shows it as unreadable, does not restore it, and both copies can be discarded.

`test_desktop_editing_contexts` adds: project changed or shoe file deleted after the copy (the work comes back without the old name, so it cannot overwrite the newer file), four kinds of invalid copy, a disk that refuses writes and then recovers, and restoring over unsaved work.

The process ends itself with `TerminateProcess`. That is equivalent to a kill from the Task Manager. An access violation or a power failure was not produced.

### 1.3 Windows as the user sees them

![Unsaved settings](images/phase15/unsaved_settings.png)
![Recovered work](images/phase15/recovered_work.png)

Captured from the running application and checked by eye.

### 1.4 Stress

| Test | Seeds | Steps each | Checked after every step | Failures |
|---|---|---|---|---|
| `test_desktop_editing_contexts` | 1505, 20261223 | 300 | all three settings and their unsaved state equal a plain model; saved files contain what was unsaved | 0 |
| `test_desktop_document_lifecycle` | 1405, 20261206 | 400 | Phase 14 invariants A–F | 0 |

Numbers from the full run: the editing-context test asked 44 / 55 questions, replaced settings 59 / 54 times, kept them 14 / 32 times and lost nothing. The document test refused 59 / 55 requests while a question was open, replaced 3 / 5 documents after an answer and rejected 3 / 4 stale results. These are two fixed seeds per test, not a proof for every order of events.

## 2. Implemented, not fully verified

- **Windows sign-out / shutdown:** the window message is handled (the copy is written before Windows continues) and `end_session` in the UI script driver sends that message. A real sign-out was not performed.
- **Assistant answers with missing or wrong fields** no longer throw on the main thread. The code was changed everywhere the audit found it, but there is no automated desktop test with a malformed answer.
- **Two applications started at the same time** never offer the same copy. Tested with lock objects in one process, not with two running applications.
- **Linux / macOS:** the lock and the folder have code paths that were not compiled.
- **Render interruption:** tested with a stand-in process, not with the real renderer.

## 3. Investigated, not implemented

- **School uniform settings:** there is no file format, so "Save" would have nothing to do. The panel says that the settings can't be saved. A document format is roadmap work.
- **Outfit planning on the main thread** (0.17 s for tee + jeans when a build starts): moving it to the worker would report a refused plan only after the action had already changed the document. Not changed.
- **Final fit on the main thread:** frames take a median of 73 ms during a fit (section 6). Moving the solver to another thread changes how the simulation is owned and was not attempted here.
- **Undo history in the recovery copy:** left out; it would multiply the size of every copy.
- **Phase 13 failure:** the original trigger remains **suspected, not established**.

## 4. Known limitations

- Up to 5 s of work, plus the time of one write, can be lost in a crash.
- Not recovered: undo history, the fitted cloth (fitted again), school uniform settings, view state.
- An accessory that is being configured but was not added has no unsaved state. The blouse colour and roughness of the Outfit tab are not in the outfit file.
- The agent / API session document lives in the memory of the Python service. It is not recovered.
- Replacing the garment during a **saree** outfit build still waits for that worker.
- Saving, opening and accessory construction run on the main thread.
- At exit, a running assistant request can delay the end of the process by some seconds. The window is already hidden.

## 5. Regression results

The final code was built and tested once in full. **The full CTest run was not clean at first:** three tests could not start, because their program files were damaged. They passed after relinking; details below.

| Suite | Command | Exit code | Registered | Run | Passed | Failed | Skipped / disabled |
|---|---|---|---|---|---|---|---|
| C++ build | `cmake --build build -j 4` | 0 | | | | | |
| CTest, full run | `ctest --test-dir D:/clo3d-p15/build -E test_backend_client_live_server --timeout 6000 -j 4` | 8 | 143 | 139 (3 more could not start) | 138 | 1 known + 3 not started | 0 / 0; 1 excluded |
| CTest, the 3 tests after relinking | `ctest --test-dir D:/clo3d-p15/build -R "^(test_xpbd_cloth\|test_contact_aware_xpbd\|test_gpu_xpbd_solver)$" --timeout 6000` | 0 | | 3 | 3 | 0 | 0 / 0 |
| **CTest, both runs together** | | | 143 | 142 | **141** | **1 known** | 0 / 0; 1 excluded |
| pytest, full (includes agent, API and CLI integration) | `python -m pytest python/tests tests -q -rs`, `CLO3D_LLM_MODE=mock`, Phase 15 engine and desktop programs | 0 | 510 | 510 | **510** | 0 | 0 |

The full CTest run took 7,239 s, pytest 648 s. `test_backend_client_live_server` needs a live server and is excluded, as in earlier phases. The agent was tested with the mock language model only.

**Known failure:** `test_boxer_briefs_motion_cloth`, unchanged: fingerprint `0x40462b5dfd4e413a`, `boxer_briefs_failures=11`. Stretch p95 (limit 0.2): Walk 0.218606, Jump 0.246281, Squat 0.245295, Spin 0.241017, Dance step 0.233138, Dance mandiya 0.231059, Dance turn 0.239859, Moonwalk 0.227748, Pop hits 0.223354, Pose point 0.21147, Toe stand 0.223466. All 11 are identical to Phase 14. Spin penetration also remains visible (23 of 1090 vertices, 7.94 mm).

**The three tests that could not start:** `test_xpbd_cloth`, `test_contact_aware_xpbd` and `test_gpu_xpbd_solver` ended as `BAD_COMMAND`. Their `.exe` files had the right size but contained only zero bytes. All three were written at 07:27:08, when the first build of this phase was stopped; later builds saw existing files and did not link them again. The stopped build is the likely cause, not a proven one. All 429 programs, libraries and object files of the build tree were scanned; no others were damaged. The three were linked again from unchanged object files and passed.

**Comparison with Phase 14** (137 of 138 CTest, 506 pytest):

- No new failure. The 138 tests that exist in both phases were compared line by line, ignoring times, polling counts and memory addresses: 132 have identical output, including every simulation metric.
- The other 6 are not simulation tests. Five are desktop UI tests, whose reports have new fields and two new buttons. The sixth is `test_desktop_document_lifecycle`, which was extended.
- **CTest inventory 139 → 143:** added `test_editing_lifecycle`, `test_desktop_editing_contexts`, `desktop_settings_lifecycle_ui` and `desktop_recovery_kill_restart`. None removed, renamed or disabled.
- **pytest inventory 506 → 510:** added the four tests of `python/tests/test_job_reliability.py`.

**Logs** in `D:\clo3d-p15\logs`: `build10_full.log`, `build11_relink.log`, `full_rc.log`, `full_ctest.log`, `full_LastTest.log`, `relinked3_ctest.log`, `relinked3_LastTest.log`, `pytest_full.log`; comparison script `compare_ctest_logs.py`.

## 6. Performance

**Environment:** Intel i7-6700HQ (4 cores), 16 GB, spinning hard disk, Windows 10, RelWithDebInfo, no other build or test running. Tool: `bench_document_lifecycle` (real desktop session without a window), 30 samples per operation after one warm-up. Times in ms. "Project" is tee + jeans with 200 revisions (95 KB). Logs: `bench_p15.log`, `bench_p15_before_cancel_change.log`.

**Before / after** (same benchmark, only `DocumentOutfitJob.h` differs, run back to back):

| Operation | Before: median / p95 / max | After: median / p95 / max |
|---|---|---|
| Open while a tee + jeans build runs | 631 / 667 / 680 | **190 / 215 / 239** |
| Open while a tee build runs | 25.8 / 29.9 / 31.1 | 24.5 / 26.5 / 29.8 |
| Request until a tee + jeans build has stopped (background) | 516 / 535 / 544 | 509 / 527 / 529 |

The worker does not stop sooner; the user no longer waits for it. Trade-off: up to two stopping workers can use a processor core and memory for about half a second more.

**Current latencies:**

| Operation | Tee: median / p95 / max | Tee + jeans project: median / p95 / max |
|---|---|---|
| Open (until the build runs) | 20.7 / 25.4 / 28.8 | 173 / 191 / 196 |
| Edit (rename) | 0.8 / 1.2 / 1.4 | 6.0 / 7.0 / 7.4 |
| Save | 37 / 85 / 133 | 56 / 152 / 212 |
| Undo, garment already fitted | 1.7 / 2.8 / 2.8 | 4.5 / 7.3 / 8.3 |
| Redo, garment already fitted | 1.9 / 2.8 / 3.2 | 4.6 / 5.7 / 5.7 |
| Undo that must rebuild | 21.6 / 23.5 / 23.5 | 168 / 191 / 196 |
| Question, Discard, open | 24.0 / 30.5 / 35.6 | 184 / 199 / 199 |
| Recovery copy: main thread | 1.3 / 2.2 / 2.4 | 4.0 / 5.0 / 5.5 |
| Recovery copy: until it is on disk (worker) | 128 / 207 / 341 | 131 / 228 / 327 |

Checking the settings for changes costs 0.22 ms per frame (max 0.33). Saving an outfit file takes 104 ms (p95 174, max 285).

Saves are dominated by the flush to a spinning disk and vary between runs: the median tee save was 12, 37, 39 and 41 ms in four runs. Differences of that size between versions mean nothing. The Phase 14 outfit save did not flush and was probably faster; it was not measured.

**Compared with the Phase 14 binary** (its own test, one sample each, so an indication only):

| Operation | Phase 14 binary | Phase 15 |
|---|---|---|
| Undo / redo, render-only | 0.17 / 0.17 | 0.16 / 0.17 |
| Discard and replace during a tee build | 23.9 (waiting 5.1) | 20.7–25.5 (waiting 0.0) |

**Frame times** of the real application (`measure_frame_times.json`, recovery on with a 1 s interval, display at 60 Hz, two runs):

| Phase | Frames | Median | p95 | Max |
|---|---|---|---|---|
| Idle, nothing unsaved | 301 / 301 | 16.6 / 16.5 | 17.1 / 17.5 | 17.5 / 18.7 |
| Background build (skirt + tee) | 280 / 284 | 16.0 / 16.0 | 16.6 / 16.8 | 113 / 113 |
| Final fit | 418 / 418 | 73.0 / 73.1 | 78.8 / 77.9 | 111 / 107 |
| Idle, unsaved work | 301 / 301 | 16.6 / 16.6 | 17.1 / 17.5 | 17.4 / 18.0 |

The single 113 ms frame of the build phase is the one that installs the result. These runs were made before the cancellation change, which does not affect them.

**Not measured:** memory, latency on a solid-state disk, saree build replacement, the agent's response times, very large projects.

## 7. Decisions

| Decision | Reason |
|---|---|
| Unsaved state of settings comes from comparing content, not from flags | widgets write in place; one forgotten flag would lose work silently |
| Undo for "choose another product" and "Clear Outfit" instead of a question | reversible actions don't need a question |
| Recovery copies in the user's profile, never next to projects | the project folder and its files stay the user's |
| Restored work is unsaved, and loses its name if the file has changed | a stale copy can never replace a newer version |
| A lock held by the operating system identifies a dead session | no process ids or time limits that could be wrong |
| Copies the user decided about are kept (newest 10) | a wrong click can be repaired by hand |
| Automated runs keep no copies unless asked | tests must not appear in the user's recovery list |

## 8. Remaining risks and next work

1. Move the final fit off the main thread: the largest remaining cause of a slow window.
2. A document format for the school uniform.
3. A real sign-out test, and a test with a malformed assistant answer.
4. Persistence of the agent session document.
5. The BoxerBriefs motion failure needs measured material data or a construction decision. Neither belongs to this phase.

## 9. Files

New: `cpp/core/AtomicFile.h`, `cpp/core/SettingsHistory.h`, `cpp/core/RecoveryStore.h`, `apps/desktop/src/EditingContexts.h`, `apps/desktop/src/EditingContextsUi.h`, `apps/desktop/src/RecoverySession.h`, the tests named above, six UI scripts, `bench_document_lifecycle.cpp`.

Changed: desktop session, panels, shell, `main.cpp` and `UiScriptDriver.h`; `DocumentOutfitJob.h`; the outfit, footwear and accessory serializers (how files are written, not their format); `FootwearBuildJob.h`; `BackendClient.h`; Python `job_manager.py`, `render_job.py`, `api/main.py`, `langgraph_agent.py`.

Not changed: solver, collision offset (8 mm), thresholds, waivers, materials, SMPL weights, garment construction, compiler floating-point options. The three external worktrees do not exist on this machine (already missing in Phase 14); nothing was done at their paths.

**Existing test changed:** in `test_desktop_document_lifecycle`, the helper that holds builds now ignores a cancelled build that is still on its way out, and the stress run answers a question that is still open at its end. The second change was needed because the random sequence of seed 1405 now ends with an open question. No check was removed.
