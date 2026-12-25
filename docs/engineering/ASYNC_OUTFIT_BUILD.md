# Asynchronous Outfit Build (2026-11-06)

> **Changed in phase 16 (2026-12-23), see [`ASYNC_FINAL_FIT.md`](ASYNC_FINAL_FIT.md).** The settle after the build now also runs on a worker. While an outfit is prepared, the avatar keeps the garment it wears; the unfitted blouse is no longer shown. `cancel()` no longer waits for the worker. The text below describes the first version.

## Problem
Selecting or rebuilding a saree outfit ran `SareeOutfit::build` on the UI thread. That build fits the blouse alone, fits the petticoat alone and lays out the drape. It blocked the desktop for 10–20 s (legacy) or about 23 s (layered outfit). The settle that follows was already incremental (time-boxed to 30 ms per frame).

## Design (`cpp/fitting/OutfitBuildJob.h`)
| Concern | Solution |
|---|---|
| Work off the UI thread | `OutfitBuildJob::start` runs `SareeOutfit::build` on a `std::thread`. |
| Shared data | None. The worker receives **copies** of the landmarks, the pose joints, the collider posed in the fitting pose, and the outfit definition. The live simulation, the session collider and the render thread are never touched. |
| Progress | Atomic fraction, plus the phase name under a mutex: blouse fit, saree drape, petticoat fit, saree setup, ready. Phase end times are recorded. |
| Cancellation | Atomic flag checked through `SareeOutfit::Progress` between fitting chunks (10 steps). `cancel()` joins, `requestCancel()` does not block. The destructor cancels and joins. |
| States | Idle → Building → Ready, Failed or Cancelled; `take()` and `acknowledge()` return to Idle. |
| Hand-over | `take()` on the main thread moves the result out. `SimulationSession::pollOutfitJob` then sets up the simulation (`installGarment`) on the main thread. The renderer uploads meshes on its OpenGL thread as for every garment. The worker never calls OpenGL. |
| UI while building | The unfitted saree blouse is shown, and the fitting pose is held. The Outfit tab shows a progress bar (phase and elapsed time) and a Cancel button. Camera, panels and every other control stay interactive. Selecting another garment cancels the job. "Build in the background" can be switched off (synchronous build). |
| Automated runs | `--wait-fit` and the motion start treat a running job as fitting. `--sync-outfit` forces the synchronous build. |

## Measured (`test_layered_outfit async`, Nivi layered outfit)
The figures are the test's `METRIC async_*` lines, quoted in `PHASE_FINAL_IMPLEMENTATION_REPORT.md`. The test checks:
- the build completes with progress: more than 10 polls at 50 ms with the polling thread free, and at least 3 phases seen;
- the result is **bit-identical** to the synchronous build (placed positions);
- cancellation after 1.5 s reaches Cancelled within 3 s, `take()` returns nothing and the error is "cancelled";
- failure: a 2 m saree reports Failed with "saree length too short…" and no result;
- destroying a running job cancels and joins it.

Main-thread cost after hand-over: the simulation setup (solver initialisation, collision setup, initial-contact scan), shown in the Outfit tab as "simulation setup … ms". The settle then runs incrementally as before.

## Not covered
- The 300-step settle is still on the main thread (incremental, 30 ms per frame), so the outfit settles over a few seconds of interactive frames.
- Memory: the job holds one extra copy of the collider and the outfit build until the hand-over.
