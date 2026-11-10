# School Uniform Collision: Baseline (Phase A)

Recorded on 2026-11-08, before any change of this phase. It fixes the starting point for `SCHOOL_UNIFORM_UNIFIED_COLLISION_DESIGN.md` and `SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md`.

## Workspace

| | State found |
|---|---|
| Branch | `main` |
| HEAD | `30e7b4b` "feat: improve the core engine" (wmndilshan, 2026-11-08 07:43 +0530) |
| Working tree | **clean**: no staged, unstaged or untracked files |
| Footwear worktree | `D:/clo3d-footwear-worktree` at `a55659c` on `feature/footwear-subsystem`, not touched |

This differs from the handoff, which described HEAD `1b16707` with uncommitted work. The owner had committed all of that work as `30e7b4b`. It was checked to be the handed-over source: the hash of the five key files (`SchoolUniformGarments.h`, `DeformableBodyCollider.h`, `GarmentSimulation.h`, `SchoolUniformPatternGenerator.h`, desktop `main.cpp`) is `32c59d3a76fa6972`, the same as in the motion-review `manifest.csv`. So the last full CTest of the previous phase was run on exactly this source:

| Full CTest, previous phase, this source | |
|---|---|
| Command | `ctest --test-dir build -E test_backend_client_live_server --timeout 7000 -j 3` |
| Result | exit code 8, **54/56 passed**, 5,793 s |
| Failed | `test_school_uniform_motion_cloth` (9 clips over the 15 mm depth limit, Spin crossing over the 10% ceiling); `test_school_uniform_rollup` (Spin 131.6 mm over the 100 mm guard) |

The build was up to date, `cmake --build` rebuilt nothing. It was not rerun in full before the changes. Instead, its school-uniform numbers were reproduced with the diagnostic on the same binary.

## Reproduced

`diagnostic_school_uniform_motion`, Accurate. The arm-side rule was the default at the time:

| Clip | Run | Waist rise | Depth (metric) | Worst gap | Matches the previous matrix |
|---|---|---|---|---|---|
| Dance mandiya | rule off | 224.2 mm | 7.51 mm | 1.26 mm | yes, exactly |
| Dance mandiya | rule on | 38.5 | 36.85 | 5.50 | yes |
| Spin | rule on | | 35.14 | 1.05 | yes |
| Walk | rule on | 38.2 | 36.19 | 0.66 | yes |
| Moonwalk | rule on | 38.3 | 33.54 | 1.63 | yes |
| Jump | rule on | | 38.63 | 1.91 | yes |

## New baseline measurements

These did not exist before this phase:

- **Body geometry**: closed and manifold, but self-intersecting by 18-52 mm at every armpit, and 80 mm hand-in-thigh in Dance mandiya. The legacy hull exposes 234-326 buried triangles per clip and calls 23-39% of the points inside the body near the armpit outside (`SCHOOL_UNIFORM_UNIFIED_COLLISION_DESIGN.md`, sections 1-2).
- **Reference penetration** (winding number): the legacy metric under-reports. Dance mandiya with the rule off: 7.51 mm reported, 45.97 mm by the reference. With the rule on, every clip is about 45 mm by the reference. Final per-clip baseline values for both modes, from the final binary, are in `SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md` (legacy and arm-side columns).
- **Tie and head**: knot × neck triangle intersections in every clip, and in Jump the blade above the neck in 12-25 of 231 frames (`SCHOOL_UNIFORM_TIE_HEAD_COLLISION.md`).
- **Interpolation chord error**: Spin max 5.2 mm (`SCHOOL_UNIFORM_SPIN_ROOT_CAUSE.md`).

## Captures inspected

`images/school_uniform_motion_review/`: the rule-off Mandiya baseline at t = 3.47 s (bodice at the neck), the rule-on Mandiya frames (bodice at the waist; skirt bunched, a sleeve flaring), Spin at t = 2.00 s (wound bodice), Jump at t = 1.03 s (tie over the face). The file names give the app frame and the app clock. Jump and Spin run about 1 s ahead of the clip in the app, and clips loop. The clip times used in the documents are the harness's.
