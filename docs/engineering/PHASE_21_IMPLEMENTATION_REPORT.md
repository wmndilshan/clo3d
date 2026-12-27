# Phase 21 implementation report: are the two cloth options ready? (2026-12-27)

The brief for this work was titled "Phase 20 - Cloth Physics Validation, Reliability & Performance". The two options it examines were already committed as phase 20 (`1a59cdb`), so this is phase 21 here.

How the options work: [`CLOTH_CROSSING_GUARD.md`](CLOTH_CROSSING_GUARD.md), [`TRIANGLE_MEMBRANE.md`](TRIANGLE_MEMBRANE.md). Earlier phase: [`PHASE_19_IMPLEMENTATION_REPORT.md`](PHASE_19_IMPLEMENTATION_REPORT.md).

**Decision**

| Option | Status | Why |
|---|---|---|
| "Cloth stays on its side" (`crossingGuard`) | **Keep as an option.** Useful for ordinary outfits of two garments. Not a default | 39 % fewer crossings over designed outfits. But single scenes can get worse (dress over trousers, squat; saree, bend), there is no help for thick layers, and it costs 33 to 85 ms per frame |
| "Stretch along the threads" (`threadStretch`) | **Experimental.** Not a default | the mechanics are right, but slim trousers fail the squat, and no fabric that ships has a measured shear value |

Both stay off by default. **Nothing here was validated against real cloth.**

## 1. What was changed

- **A defect fixed.** Cloth pushed by the guard was never checked against the body. In one run of 54 it ended 33.3 mm inside. It now gives way to the body like all other cloth. A new check fails on the old code and passes on the new.
- **The guard takes 37 to 40 % less time**, on identical inputs. The search for near cloth was replaced; the collision checks are the same.
- **Three Python failures resolved.** `test_outfit_workflow`, `test_tee_jeans_workflow` and `test_create_edit_fabric_save_reopen_undo_fit` had failed since `98e1cdd`, which made an approval apply the plan that was shown. The tests sent a different plan under the same words. The tests now use different words for different plans. No check was changed, nor was the agent.
- **A new check for background work:** an outfit with both options on is fitted on a worker thread and on the main thread, then moved for 60 frames. Every bit is equal.
- **A fault in the application fixed.** While garment work runs in the background, a progress block stands above the rows of the outfit and pattern panels. When the work ended, the block vanished and all rows jumped up by 92 pixels. A click at that moment reached the wrong field: an inseam of 0.74 went into "Hip ease". The rows now stay where they are while the pointer is over the panel (`steadyGarmentWorkBar`). One case remains: when work starts while the panel is scrolled to the very top, the block still pushes the rows down. The block dates from phase 16.
- **The phase 19 report is complete**; its missing regression section is filled in from the logs of that run.

No solver default, limit, waiver, fabric, body offset or garment construction was changed.

## 2. What was found out

- **Single runs mislead.** Starts that differ by 0.01 mm give very different numbers of crossings. The phase 20 finding that the guard made two of six movements worse came from single runs. With three starts each, one of the two improves (cuffed top, Walk); for the other (slim trousers, Squat) the difference is small and may be chance.
- **The guard helps ordinary outfits:** ×0.61 crossings over all designed outfits (0.45 to 0.83). Runs over a limit fell from 19 to 14 of 54; the cuffed top over slim trousers from 3 of 9 to none.
- **It does not solve thick layers.** A loose denim top over a tee, and three garments, fail every run with and without it. A dress over trousers in a squat had more crossings with it (404 against 157), and fails either way.
- **The saree blouse can open a seam for a moment**, by 16 to 32 mm: 3 of 22 runs without the guard, 2 of 22 with it. The guard is not the cause. In the run that was traced, the arm pushed one point of a stitch by 38 mm and left the other where it was; the repair that follows usually closes such a gap, but not always. Designed garments avoid this with `joinedSeams`, which moves a stitch as one point. The saree does not use it. The regression test uses one start and does not show the fault.
- **The membrane does not fail because it is unfinished or because of the shear guess.** The springs seem to hold slim trousers partly by stiffness along the warp that nobody asked for.

## 3. Tests

**Complete regression, 2026-12-27**, before the panel fix; engine and Python code are the final ones:

| | Result |
|---|---|
| CTest | 153 of 155 passed |
| pytest | 542 passed, 0 failed, 148 subtests passed |
| Motion results of the registered garments (tee, skirt, jeans, shorts, briefs, boxer briefs, blouse, sarees, uniform) | equal to phase 19 line for line, run times left out |
| Boxer briefs fingerprint | unchanged, `0x40462b5dfd4e413a` |

`test_backend_client_live_server` was left out; it needs a running server.

**After the panel fix**, only the application was changed, so all 19 desktop tests were run again: 19 passed. Then the outfit builder and the texture preview passed three more times each, crash recovery twice.

| Failure | Kind | State |
|---|---|---|
| `test_boxer_briefs_motion_cloth` | known, before this phase | **open** |
| Three Python tests named in section 1 | known, from phase 19 | fixed |
| `desktop_outfit_builder_ui` | found by the complete run; the fault is from phase 16 and showed about every second time (5 of 12 runs) | fixed; 6 of 6 short runs and 4 of 4 full runs pass |
| `desktop_texture_preview_ui`, `desktop_recovery_kill_restart` | introduced by the first version of the panel fix, which left an empty gap | fixed before the commit |
| Saree blouse seam gap | found by repeated starts, not by any test | **open** |

**Experimental findings:** all tables on crossings, cost and stretch in the two documents. **Physically validated: nothing.**

## 4. Limitations

- One computer (i7-6700HQ), one body, three movements. Costs on other hardware are not known.
- Three starts per scene show large effects only. Differences of 10 or 20 % in one scene are not evidence.
- The membrane was compared in single runs.
- CPU solver only, for both options.
- The assistant never turns either option on for a new design; the user does.

## 5. Next steps, in order

1. Thick layers: sleeves and tops that give way to what is under them. This is why the hard outfits fail.
2. The saree blouse seam: try `joinedSeams` on the saree. That changes a registered garment, so it needs its own decision and the full saree tests.
3. The guard's search on several processor cores.
4. Repeated starts as a regular test for a few outfits, so that chance is not taken for progress or damage.
5. Laboratory values for warp, weft and shear of a few cloths, and one real garment to compare with. Without that, the membrane should stay experimental.

Raw results: `D:\clo3d-p21\logs\` (`e_base.txt`, `e_final.txt`, `e_extra.txt`, `e_gap.txt`, `gap2.txt`, `mem.txt`) and `D:\clo3d-p20\logs\` (`ctest.log`, `pytest.log`, `LastTest_p21.log`, `desktop_p21b.log`, `ui\`).
