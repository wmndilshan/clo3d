# Editing Lifecycle and Recovery (phases 15 and 16)

How the application tracks unsaved work outside the garment document, protects it, and brings it back after a crash. The garment document itself is described in [`OUTFIT_DOCUMENT_ARCHITECTURE.md`](OUTFIT_DOCUMENT_ARCHITECTURE.md), section I. Results: [`PHASE_15_IMPLEMENTATION_REPORT.md`](PHASE_15_IMPLEMENTATION_REPORT.md), and [`PHASE_16_IMPLEMENTATION_REPORT.md`](PHASE_16_IMPLEMENTATION_REPORT.md) for the school uniform and the final fit.

## 1. What a user can edit, and how it is protected

| Data | Edited through | Saved in | Unsaved changes | Undo / redo | Asked before |
|---|---|---|---|---|---|
| Garment document (pattern, outfit, registered style) | commands | `.clo3d.json` project | flag set by every command | command history | New, Open, garment switch, Load outfit, Restore, Close |
| Saree outfit (blouse, drape, design, fabrics) | widgets, in place | outfit file | content comparison | content snapshots | Load outfit, Restore, Close |
| Footwear and socks | widgets, in place | own file, or the outfit file | content comparison | content snapshots | Load footwear, Load outfit if the file has footwear, Restore, Close |
| Accessories worn | Add / Update / Remove / Clear | own file, or the outfit file | content comparison | content snapshots | Load accessories, Load outfit if the file has accessories, Restore, Close |
| School uniform (phase 16) | widgets, in place | own file | content comparison | content snapshots | Load uniform, Restore, Close |
| Camera, lighting, playback, display options, imported BVH clips | widgets | nowhere | none | none | never: view state |

The school uniform's file (`clo3d.school_uniform`, `cpp/fitting/SchoolUniformSettings.h`) holds its garment settings and its colours. A missing field keeps the default; a wrong type, an unknown choice or a newer version refuses the file. Loading builds and fits the uniform again. The frock's fabric is the general fabric choice of the Garment tab and is not in the file. The uniform is still not a garment document: it has no commands, no pattern editing and no agent tools. A registered document style remains roadmap work.

Not covered: an accessory that is being configured but was not added or updated yet, and the blouse colour / roughness of the Outfit tab (a view option; the outfit file has no field for it).

## 2. Settings: state derived from content

`SettingsHistory` (`cpp/core/SettingsHistory.h`) compares the text a save would write with the text last saved or loaded. Panels write directly into the settings, so a flag would have to be set by every widget, and one forgotten widget would lose work silently. Consequences:

- Changing a value and changing it back is not an unsaved change.
- One gesture is one undo step: while a control is held, only the unsaved state follows; the step is recorded on release.
- Choosing another product (which replaces the whole definition) or "Clear Outfit" needs no question, because it can be undone.

`EditingContexts` (`apps/desktop/src/EditingContexts.h`) owns the four histories, their files and their question.

## 3. One question per kind of work

`EditingContexts::request(action, settings, document, run)` is the entry point for anything that replaces settings or ends the application.

1. If the settings the action replaces have unsaved changes: "Unsaved settings" (Save and continue / Discard changes / Cancel).
2. Then, if the action also replaces the garment document: the document's own guard ("Unsaved changes").
3. `run` executes once both agree, and applies everything together.

Rules, all tested:

- Cancel at either step changes nothing. Discard at step 1 discards nothing until the action really runs.
- An answer is valid for one exact state. An edit after the question makes it stale; an edit between steps 1 and 2 brings question 1 back.
- A Discard is never remembered for a later action.
- A failed save keeps the question open.
- Files are read and checked completely before anything is asked or changed.

Before phase 15, a "Load outfit" that was interrupted by the document question loaded the saree **without** the footwear and accessories in the file.

## 4. Files

`atomicWriteFile` (`cpp/core/AtomicFile.h`): temporary file in the same folder, flush to disk, rename over the target. Used by outfit, footwear and accessory files and by recovery copies (the garment document already had its own). The outfit file is written once, complete; before, it was truncated and rewritten up to three times.

A file that this session did not read or write in its present form is copied to `<path>.history/` before it is replaced (`keepOverwrittenFile`, as for documents).

## 5. Recovery copies

While anything is unsaved, `RecoverySession` keeps one copy of **all** unsaved work (document and settings, same moment) in its own folder: `%LOCALAPPDATA%\CLO3D Atelier\recovery`. Project files are never written.

| Question | Answer |
|---|---|
| When is a copy written? | On the first frame after a change, then at most every 5 s while there are changes. Also when Windows announces the end of the session |
| What can be lost? | Changes made in the last 5 s plus the time of the write |
| Which thread? | Text is collected on the main thread; writing and flushing happen on a worker. Only the newest request counts |
| When is it removed? | When nothing is unsaved, and on a normal close |
| How is a dead session recognised? | Each session holds a lock file open. The operating system releases it when the process ends, however it ends |
| Two applications at once? | A running one's copy is never offered. A dead one's copy is claimed by the first application that starts |
| Interrupted or damaged copy? | Atomic write; length and checksum in the header. An unusable copy is listed with the reason and cannot be restored |
| Ended in the middle of a write? (phase 16) | The next start completes the replacement if the temporary file is whole, and removes it if it was cut off. Files of a running application are left alone |
| How long are copies kept? | Undecided: until the user decides. Restored or discarded: moved to `handled/`, newest 10 kept |

**Restoring** brings the work back as *unsaved changes*. It goes through the same questions as any replacement, and it is all or nothing.

- If the project file is still the one the work was based on, the work keeps that name. Saving then keeps the previous file in `.history/`.
- If the file has changed or is gone, the work comes back without a name, so it cannot overwrite the newer version. The dialog says so.
- The old copy is retired only after the new session has written its own copy.

**Not recovered:** undo history, the fitted cloth (the garment is built and fitted again), view state. A fit that was running is not resumed; the restored garment is fitted from the start.

**Options:** `--no-recovery`, `--recovery-dir DIR`, `--recovery-interval S`. Automated runs (`--ui-script`, `--smoke-frames`, `--render`, `--screenshot`) keep no copies unless `--recovery-dir` is given.

## 6. Background work

| Operation | Runs on | Belongs to | Out of date / replaced | Failure or exception |
|---|---|---|---|---|
| Document outfit build | worker | document generation + build key | result discarded | reported; installed garment stays |
| Saree outfit build | worker | the running request; replacing the garment stops it | told to stop, not waited for (phase 16) | reported; the garment on the avatar stays (phase 16) |
| Footwear build | worker | the running request; a new one stops it (told to stop, not waited for: phase 16) | only the last one is shown | reported; footwear on the avatar stays (exceptions: since phase 15) |
| Final fit (phase 16) | worker | document generation + build key | result discarded | reported; installed garment stays |
| Recovery copy | worker | the session | newest request wins | counted, tried again after the interval |
| Assistant request, job polling | background thread | the chat | never applied to the open document: the user opens the result through the guard | reported in the chat; an unreadable answer no longer ends the application |
| Service jobs (Python) | event loop / own process | job id | cancelled jobs stay cancelled | a failed notification no longer turns a finished job into a failed one; running tasks are referenced until done |
| Render job (Python) | own process | job id | | written under a temporary name; the previous picture stays unless the new one is verified |

Saving, opening and accessory construction are synchronous on the main thread.

**Stopping a document outfit build does not wait for it.** The assembly notices a cancel only between fitting chunks, not while it sets up a garment. Each build therefore has its own state object (`BackgroundJob::Run`), shared only with its worker. A replaced build is told to stop and left to finish alone; its result is destroyed with its state object. At most two such workers can exist at once; a third request waits for the oldest. The destructor joins all of them. Since phase 16 all background jobs of the desktop share these rules (`cpp/core/BackgroundJob.h`); see [`ASYNC_FINAL_FIT.md`](ASYNC_FINAL_FIT.md).

Planning an outfit (building every garment's pattern) still runs on the main thread when a build starts, because the action reports a refused plan at once and leaves the document unchanged.

## 7. Where to look

- Tests: `test_editing_lifecycle`, `test_desktop_editing_contexts`, `desktop_settings_lifecycle_ui`, `desktop_recovery_kill_restart` (kills and restarts the real application), `python/tests/test_job_reliability.py`.
- Latencies: `bench_document_lifecycle`; frame times: `frames_begin` / `frames_end` steps of a UI script.