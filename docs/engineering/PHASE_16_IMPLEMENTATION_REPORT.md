# Phase 16 implementation report: fitting in the background (2026-12-23)

How it works now: [`ASYNC_FINAL_FIT.md`](ASYNC_FINAL_FIT.md). This report records what was changed, tested and measured. Earlier phase: [`PHASE_15_IMPLEMENTATION_REPORT.md`](PHASE_15_IMPLEMENTATION_REPORT.md).

**In short:** fitting a garment no longer slows the application. During a fit, a frame takes 16 ms (median) instead of 42 to 155 ms. The fitted cloth is the same as before, bit for bit, in every case compared. The garment on the avatar stays there until the new one is completely fitted.

![A pair of jeans is fitted while the avatar keeps the T-shirt](images/phase16/fit_while_worn.png)

*The running application during a fit. The text names the garment being fitted, the solver's step, and the garment the avatar still wears.*

## 0. Starting point

- Branch `main`, HEAD `8dc35d5`. 0 staged, 51 modified, 315 untracked files. The worktree was saved in `D:\clo3d-p16\baseline\` before the first edit.
- "Before" in this report is the desktop built from that state (`D:\clo3d-p16\before\`), which is the Phase 15 source.
- Build tree `D:\clo3d-p16\build`: MinGW-w64 GCC 12.2, RelWithDebInfo (`-O2 -g -DNDEBUG -std=gnu++20`), as in Phase 15. `-pipe` was added: it only avoids temporary files between compiler and assembler. Logs: `D:\clo3d-p16\logs\`.

## 1. Implemented and verified

### 1.1 What changed for the user

| Before | Now | Test |
|---|---|---|
| The window ran at 6 to 24 frames per second during a fit | display rate | section 4 |
| Choosing another garment removed the present one at once and showed the unfinished cloth | the avatar keeps its garment until the new one is fitted | `desktop_async_fit_ui` steps 5, 8 |
| Motion, simulation and several controls were disabled during a fit | all stay usable; motion goes on after the installation | same, steps 2, 9 |
| A percentage | "closing the seams, step 84 of at most 420", from the solver | same, step 3 |
| A fit could not be cancelled on its own | "Cancel fit" in the 3D toolbar and in the studio tabs; the worn garment stays as it is | same, step 4 |
| A failed fit left the broken cloth on the avatar | the reason is shown; the worn garment stays | same, step 10 |
| The saree outfit settled on the main thread | on the worker | section 5 |
| School uniform settings were lost on close | own file, undo and redo, question on close, crash recovery | `test_desktop_editing_contexts`, `desktop_uniform_settings_ui` |

### 1.2 How it is built

- `BackgroundJob` (`cpp/core/BackgroundJob.h`) is the Phase 15 build job, made general. The document build, the saree build, the footwear build and the final fit now share its rules for cancelling, replacing and ending.
- `GarmentFitJob` (`cpp/fitting/GarmentFitJob.h`) calls the existing CPU solver in the existing order, on copies.
- `SimulationSession` separates the worn garment from the candidate. One function, `installCandidate()`, replaces the worn garment.

### 1.3 The twelve UI scenarios of the brief

`desktop_async_fit_ui` (103 steps) and `desktop_async_fit_close_ui` drive the real application with real input events. They hold a fit at a chosen solver step instead of sleeping. Where the avatar must not change, the drawn 3D scene is compared: 0 pixels may differ.

| # | Scenario | Checked |
|---|---|---|
| 1 | Start a fit | running, the worn garment unchanged on screen |
| 2 | Interact meanwhile | camera, clip, playback, simulation; the scene changes, the fit does not |
| 3 | Progress | held at step 40: text and bar show that step |
| 4 | Cancel | nothing installed, 0 pixels differ, no worker left |
| 5 | Replacement fit | the first one is stopped, the second runs |
| 6 | Completion | installed once; no worker left |
| 7 | Document edited during its fit | "outdated"; Undo makes it valid again; Redo, and it is not installed |
| 8 | Garment changed during a fit | the previous one stays on the avatar and is named as such |
| 9 | Pose changed during a fit | the fit is not affected; the motion goes on after the installation |
| 10 | Failure (injected) | the reason is shown, 0 pixels differ |
| 11 | Close during a fit | closes without a question when nothing is unsaved, exit code 0 |
| 12 | Save, cancel, open again | complete, fitted and measured |

### 1.4 Stale results

`test_desktop_async_fit` runs the session without a window: edit, undo, switch and open during a fit; a result that is cancelled in the moment it is finished; changes of pose correctives, collision hull, cloth quality and footwear during a fit. After each of the last four the installed fit equals, bit for bit, one that had the new setting from the start.

### 1.5 Recovery and other Phase 15 limits

- **School uniform:** see 1.1. It is a settings file, not a garment document: no commands and no agent tools.
- **Recovery copies:** an application that ended while writing a copy left its temporary file for ever, even if it held the newest work. The next start now finishes a complete one and removes a cut-off one. Files of a running application are not touched (`test_editing_lifecycle`).
- **Several instances and folder ownership** were reviewed; the existing locks and their test cover them.
- **Agent workflow:** no change. Fitting never edits the document, so agents, the CLI and the panels still use the one command path with preview and approval.

### 1.6 A dependence on timing that is gone

Jeans with school shoes gave a different fit on every start before: the shoes were built in the background and joined the fit at whatever step it had reached. Four starts of the old binary gave seam gaps of 0.2303, 0.2443, 0.2346 and 0.2294 mm. The new one gave 0.2353 mm three times out of three, because the fit starts again when the shoes are ready. This is the one workload whose numbers differ from Phase 15.

## 2. Implemented, not fully verified

- **"The system refused another thread"** is handled and reported, but was not produced.
- **Closing during a fit** was tested in the first second of a fit and by the session tests, not for every garment.
- **Cancelling during setup** waits until the setup is over (section 4.2 has no figure for the setup of large outfits).

## 3. Investigated, not implemented

- **Planning on a worker.** When a build or fit starts, the pattern is still made on the main thread, because a refused plan must be reported at once and must leave the document unchanged. This is the longest frame left (section 4.1).
- **Resuming a fit after a crash.** The restored garment is fitted from the start.
- **A registered document style for the school uniform.** It needs commands, validation and agent tools; the settings file covers the loss of work.
- **Recovery on other systems.** The code has a branch for them, but no build exists to test it. By reading: the lock files would stay as empty files there.
- **Sock contact for garments.** The sock's surface that garments collide with stays in the pose it was made in, also when the avatar moves. This is older behaviour, found by reading. Production collision behaviour was not to be changed, so it was left as it is.

## 4. Performance

Machine: Intel Core i7-6700HQ (4 cores, 8 threads), 16 GB, Windows 10. The same binary type as section 0, no other work running. Script: `apps/desktop/tests/ui/measure_fit_responsiveness.json`. "Before" is two runs, "after" three; the school uniform is one run each. The figures are the medians of the runs; "longest" is the longest frame of any run.

### 4.1 Frame time of the main thread during a fit

| Workload | Before: median / p95 / longest (ms) | After: median / p95 / longest (ms) | Frames over 33 ms, before → after |
|---|---|---|---|
| Set-in T-shirt | 43.0 / 51.6 / 693 | 15.8 / 16.5 / 38 | 417 of 417 → 0 to 1 of about 1,100 |
| Jeans | 45.6 / 50.2 / 123 | 15.7 / 16.5 / 100 | 421 of 425 → 1 to 2 of about 1,170 |
| T-shirt + jeans | 96.6 / 106.9 / 165 | 15.7 / 16.5 / 44 | 418 of 418 → 0 to 2 of about 2,600 |
| School uniform with tie | 155.2 / 169.3 / 188 | 16.0 / 16.6 / 56 | 417 of 417 → 3 of 4,271 |
| T-shirt + jeans, preparing the outfit (already in the background) | 16.1 / 17.1 / 169 | 16.0 / 16.7 / 174 | 1 to 2 → 1 |
| No work | 16.5 / 17.3 / 19 | 16.5 / 17.3 / 18 | 0 → 0 |

16 ms is the display's rate. Phase 15 reported 73 ms for its workload (skirt + T-shirt), which was not measured again. The longest frames that are left belong to the click that starts a build: the pattern is made on the main thread (jeans about 100 ms, T-shirt + jeans about 170 ms).

Walking jeans, simulated: 51.0 ms without and 53.6 ms with a fit in the background (median). Before, this was not possible during a fit.

### 4.2 Other figures

| Figure | Before | After |
|---|---|---|
| Duration of a fit in the application: T-shirt / jeans / T-shirt + jeans / uniform | 18 / 19 / 40 / 65 s | 17 / 18 / 41 / 68 s |
| Finished fit until it is on the avatar | same frame | 10 to 11 ms (the next frame), of which 0.8 to 1.0 ms is the installation |
| First progress on screen | the first frame | the first frame |
| Cancel until the worker has ended: T-shirt, steps 1 to 60 | not possible | 1 to 26 ms. The upper limit is one solver step: about 0.1 s for T-shirt + jeans, 0.16 s for the uniform (calculated from the durations, not measured). A cancel during setup waits for the setup |
| CPU use of the whole script (a longer script after) | 1.2 cores | 1.9 cores |
| Peak memory (working set) | 175 MB | 201 MB; uniform 150 → 164 MB |
| 300 random starts, cancels, replacements and edits | | at most 2 workers; memory 71 MB at the start, 76 MB at most, 70 MB at the end; longest call on the main thread 118 ms |
| 60 replacements directly after one another | | at most 3 workers; longest call on the main thread 56 ms |

Before, the durations are frames times their median, because the fit was spread over frames; after, likewise.

## 5. Numerical correctness

Nothing in the solver, its settings, the fabric values, the garments or the acceptance limits was changed.

### 5.1 Every particle compared

`test_garment_fit_job` fits each garment on the main thread, as the application did before, and on the worker, while the main thread simulates another garment. The comparison covers the bytes of all positions and the reported figures.

| Garment | Particles | Steps | Seam gap (mm) | Stretch p95 | Inside the body | Worker runs | Difference |
|---|---|---|---|---|---|---|---|
| Set-in T-shirt | 1,722 | 420 | 0.0341 | 0.082355 | 0 | 3 | none |
| Jeans | 2,128 | 420 | 0.1403 | 0.087350 | 0 | 1 | none |
| Boxer briefs | 1,143 | 420 | 0.0870 | 0.092928 | 0 | 1 | none |
| T-shirt + jeans | 3,910 | 420 | 0.0281 | 0.052641 | 0 | 2 | none |

- **Cancel, then start again** (cancelled at step 1, at step 60 and with the result finished): no difference to an undisturbed fit.
- **A cancelled fit never counts as complete:** nothing could be taken from it, also when the cancel came after the last step.
- The construction fingerprint of the boxer briefs is unchanged: `0x40462b5dfd4e413a`.

### 5.2 The whole application, old against new

The same command line with both programs, comparing the printed fit result (steps, seam gap, particles inside the body):

| Garment | Seam gap (mm), both | Result |
|---|---|---|
| T-shirt (grown-on sleeve) | 0.000122878 | equal |
| Jeans | 0.140316 | equal |
| Boxer briefs | 0.0869809 | equal |
| Blouse | 0.0181343 | equal |
| Half-circle skirt | 0.000120151 | equal |
| School uniform with tie | 0.00208515 | equal |
| Saree outfit (300 steps) | 0.782631 | equal |
| Jeans with school shoes | the old one differs from run to run | section 1.6 |

**After the hand-over:** the T-shirt was then simulated for 62 frames of "ZD-ECN Walk" in both programs, and six of the frames were compared. No pixel of the 3D scene differs. The only differences are the new toolbar button and the step time shown in the status bar.

## 6. Regression

The full regression ran once over the finished Phase 16 build. **It is not clean:** the known failure is still there. No other test failed.

| | Phase 15 | Phase 16 |
|---|---|---|
| Full build | rc 0 | rc 0 |
| CTest registered | 143 | 148 |
| Excluded on the command line (`test_backend_client_live_server`, needs a running server) | 1 | 1 |
| Executed | 142 | 147 |
| Passed | 138 (141 after relinking three damaged programs) | **146** |
| Failed | 1 known, 3 could not start | **1 known** |
| Skipped / disabled | 0 / 0 | 0 / 0 |
| CTest exit code, duration | 8, 7,239 s | 8, 8,816 s |
| pytest | 510 passed, rc 0 | 510 passed, 0 failed, 0 skipped, rc 0, 947 s |

Command: `ctest --test-dir build -E test_backend_client_live_server --timeout 6000 -j 4`, and at the same time `python -m pytest python/tests tests -q -rs`. Logs: `D:\clo3d-p16\logs\ctest_full.log`, `full_LastTest.log`, `pytest_full.log`.

- **The known failure:** `test_boxer_briefs_motion_cloth`, exit code `0xc0000409` (its failed check aborts the program), `boxer_briefs_failures=11`. Its output is the same as in Phase 15, line by line, including the stretch in all eleven motions.
- **Compared with Phase 15:** the output of all 142 common tests was compared after removing times and memory addresses. 133 are identical. The other nine differ only in frame counts, button positions, counts that depend on speed, and one added check. No physical result differs (`compare_p15_p16.txt`).
- **New tests (5), all passed:** `test_garment_fit_job`, `test_desktop_async_fit`, `desktop_async_fit_ui`, `desktop_async_fit_close_ui`, `desktop_uniform_settings_ui`.
- **Conditions:** some single-file compilations and short fits for Phase 17 ran on the same computer during this run, which explains part of the longer duration. They did not touch the tested programs. The Phase 17 source changes made meanwhile are not part of this result.

## 7. Known limitations

- `test_boxer_briefs_motion_cloth` fails, as before (section 6).
- A fit still takes as long as before. The gain is that the application can be used meanwhile.
- One fit runs at a time. A new request replaces the running one; there is no queue.
- Simulating the worn garment runs on the main thread as before: walking jeans take 51 ms per frame, with or without a fit in the background.
- Up to three workers can exist per job for a moment: one running and two that are stopping. A further replacement waits for the oldest.
- No physical validation was done. Fabric properties remain estimates.

## 8. Remaining risks

- On a computer with one or two cores, the fit and the window compete. Only the machine in section 4 was measured.
- A new input that influences the fit must be added to the job's input and to the staleness rules. If someone forgets, a result could be installed that does not match. `ASYNC_FINAL_FIT.md` section 6 states the rule; the tests cover the present inputs only.
- The solver's result depends on the compiler and its floating-point settings, as described in earlier phases. Nothing about that changed.

## 9. Recommended next phase

1. Move the motion simulation of the worn garment to a worker. It is now the main reason for slow frames (51 ms for jeans).
2. Move planning off the main thread, with an immediate check for refusals.
3. A registered document style for the school uniform, on the shared command path.
4. A decision about the sock contact, with a before-and-after comparison over all footwear tests.
5. The open garment questions of the roadmap, first the boxer briefs' stretch in motion.
