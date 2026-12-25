# Fitting in the background

How the desktop fits a garment without stopping the application (phase 16). For engineers who change the simulation session, the fit, or the UI around them. Measurements and test results: [PHASE_16_IMPLEMENTATION_REPORT.md](PHASE_16_IMPLEMENTATION_REPORT.md).

## 1. The idea

Two garments can exist at once:

- **The worn garment** is the one on the avatar. It is simulated, shown and measured on the main thread.
- **The candidate** is being built or fitted. It belongs to a worker until it is finished.

`SimulationSession::installCandidate()` is the only place where the worn garment changes. It replaces the garment, its simulation, its body collider and its reports together, between two frames. Until then the worn garment stays usable.

The solver is the same CPU solver with the same calls in the same order: `setupSewn`, `beginFit`, `advanceFit(1)` until done, `finishFit`. Only the thread is different.

## 2. What a fit owns

| Input | Ownership |
|---|---|
| Garment (mesh, seams, settings) | shared, `const` on both sides |
| Body collider | the fit's own copy, already in the garment's fitting pose. The solver moves its collider in every substep, so sharing one would be a data race |
| Footwear the cloth touches | its own copy, posed for the fit |
| "Settle again": the worn cloth | copied when the fit starts; the worn one goes on |
| Simulation | created on the worker, handed over with the collider when the fit has ended |

The worker has no reference to the session, the document, the UI or OpenGL.

## 3. Life of a fit

`BackgroundJob` (`cpp/core/BackgroundJob.h`) holds the rules for all background work of the desktop: document outfit build, saree outfit build, footwear build, final fit.

- **States:** idle, running, ready, failed, cancelled. The main thread looks once per frame.
- **Cancel:** the fit checks between two steps, never inside a step and not during setup. It ends after the current step, not at once.
- **Replace:** the old fit is told to stop and is left to end alone. Its result can reach nothing.
- **Bounded:** at most two stopping workers and one running worker per job. A further replacement waits for the oldest.
- **Closing the application:** the destructor stops and joins every worker. No thread is detached.
- **Failure:** an exception, a setup that has no cloth, or a cloth that is not finite ends the fit as failed, with the reason. Nothing is installed.

## 4. When a finished fit is not installed

| What changed | What happens |
|---|---|
| Document replaced (New, Open, another garment) | the fit is stopped when the document is replaced |
| Document edited so that the garment is different | the text says "outdated"; the result is discarded when it is ready. Undo to the fitted state makes it valid again |
| Name, fabric colour and similar edits | none of the fit's inputs: the result is installed |
| Cloth quality, pose correctives, joint overlay, hull culling, footwear | the work starts again by itself with the new input |
| Avatar motion | the fit has its own pose and is not affected. After the installation the avatar goes to the fitting pose, and the chosen or playing motion goes on from there |
| Cancelled, also in the moment it finished | never installed |

The document part of this check is the document generation together with the build key (everything the garment is computed from), not the revision alone.

## 5. What the user can do meanwhile

| Action | Policy |
|---|---|
| Camera, view options, motion, simulating the worn garment, saving, renaming | allowed |
| Editing the document | allowed; the running result may become outdated (section 4) |
| Fit again, another garment, a rebuild, New, Open | the new request replaces the running one. Unsaved changes are asked about first |
| Cancel fit / Cancel build | stops at the next safe point; the worn garment stays |
| Closing the application | asks only about unsaved work |

The 3D window and the studio tabs show the same text (`GarmentWorkUi.h`): which garment is being fitted, the solver's step and the most steps it may take, and which garment the avatar wears if that is not the same. The bar is steps done divided by the most steps. A fit can end earlier than that.

While the avatar wears nothing (the first garment after the start), the cloth being fitted is shown on it. This is a preview and not a result.

**Agents, CLI and manual edits** use the same design commands as before. Fitting never changes the document, so there is no second way to change it.

## 6. Rules when changing this code

- Change the worn garment only in `installCandidate()`.
- Give the worker copies or `const` shared data. If a new input influences the fit, add it to the job's input and decide in section 4 what happens when it changes (`bodyInputs()`, or the build key).
- Keep the calls into the solver as they are. `test_garment_fit_job` compares every particle with the main-thread path, bit for bit.
- Do not wait for a worker in a frame.

## 7. Tests

| Test | Covers |
|---|---|
| `test_garment_fit_job` | bitwise equality with the main-thread fit, repeated runs, cancel then restart, failures, replacement stress and worker count |
| `test_desktop_async_fit` | the session without a window: every row of section 4, cancel, failure, stress |
| `desktop_async_fit_ui` | the real application through its widgets, comparing the drawn 3D scene |
| `desktop_async_fit_close_ui` | closing the application during a fit |
| `measure_fit_responsiveness.json` | frame times (a measurement, not a test) |

Tests hold a fit at a chosen step (`setFitTestHook`, or `fit_control` in a UI script) instead of sleeping.
