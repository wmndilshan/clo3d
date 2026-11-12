# Post-Merge Baseline (2026-11-11)

This is the reference state for further garment development after the footwear merge. All results below are fresh, on the source stated here.

## Source

| | |
|---|---|
| Branch | `main`, in sync with `origin/main` |
| HEAD | `b3732fc` (Merge pull request #1 from `feature/footwear-subsystem`) |
| History | `5b73f1b` (main: briefs and earlier work) ← `c1ff820` (main merged into the footwear branch: the conflict resolution) ← `b3732fc` (PR merge, fast-forward of local main on 2026-11-10 22:36) |
| Working tree | HEAD **plus one uncommitted fix to `apps/desktop/src/main.cpp`** (below), the pre-existing uncommitted school-uniform images and review folders, untracked `docs/engineering/images/garment_library/`, and the one-line whitespace change in `python/providers/parametric_provider.py` (untouched) |
| Not touched | `D:\clo3d-footwear-worktree` and `D:\clo3d-footwear-integ3` (read only, for comparison) |

## Merge inspection

The merge changed these shared files relative to main `5b73f1b`:

| File | Change | Assessment |
|---|---|---|
| `CMakeLists.txt` | `add_subdirectory(cpp/footwear)` | Correct |
| `apps/desktop/CMakeLists.txt` | Links `clo3d_footwear`; adds `desktop_footwear_smoke` | Correct |
| `cpp/avatar/MotionController.h` | Optional joint overlay; `clipPose()` factored out of `currentPose()` | Off by default, and the pose is then exactly the old computation (the crossfade starts from `clipPose()`) |
| `cpp/rendering/RenderPipeline.h` | Surface-shader override | Null by default: the old shader |
| `apps/desktop/src/AppShell.*`, `ViewportRenderer.h` | Footwear tab, footwear drawn after the garment, floor at the footwear ground; saving and loading an outfit also writes and reads its footwear | Existing garment list intact, including `BoxerShorts` and `Briefs` |
| `apps/desktop/src/main.cpp` | Footwear CLI and session | **Two conflict-resolution defects; did not compile** (below) |

The merge left all garment code unchanged (`cpp/fitting`, `cpp/physics`, `cpp/pattern` except the new `SockPatternGenerator.h`, `BodyLandmarks.h`, `SimulationSession.h`). There are no conflict markers anywhere in the tree.

### Regression found and fixed: `main.cpp` did not compile at `b3732fc`

The clean build failed (return code 2) on two defects:

1. The `LaunchOptions` declaration line lost three members: `collisionDiagnostics`, `noFoldShading` and `collapseStudio`. They are still parsed and used, giving 7 compile errors.
2. Two leftover lines from the conflict opened a second, unclosed `if (launch.smokeFrames >= 0 …)` block in front of the original, which also incremented `smokeFrame` a second time. The result was "expected '}' at end of input".

**Fix** (uncommitted, 2 edits): restore the three declarations, and keep the single block that also waits for `footwear.busy()`.

After the fix, `main.cpp` matches the validated integration source in `D:\clo3d-footwear-integ3\src` except for:

- comment order;
- main's own `--garment boxer_shorts` and `--garment briefs` lines, which belong there.

### Footwear content on main differs from the 91/91 integration evidence

`main` contains the footwear subsystem as of `a55659c`. The later footwear reliability round in `D:\clo3d-footwear-integ3` is **not on main**:

- 3 tests: `test_footwear_coverage`, `test_footwear_collar_continuity`, `test_footwear_sock_containment`;
- the `diagnostic_strap_fit` diagnostic;
- changes to `FootwearCollision.h`, `FootwearContact.h`, `FootwearFactory.h` and `FootwearGeometry.h`;
- a rewritten known-limitations list, which includes the loafer measurement correction;
- the audit and final-validation documents.

Applying that round to main is the user's decision. It was not applied here.

**Consequences:**

- The integration workspace's 91/91 result does not describe main.
- The footwear status reported in that work, such as "loafer passes after measurement correction", must not be assumed for main until that round is on main.
- `FOOTWEAR_FINAL_VALIDATION.md` exists only as an uncommitted file in the footwear worktree.

## Verification

Commands:

- **Configure:** `cmake -S . -B build-main-post-merge -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_COMPILER=D:/mingw64/bin/c++.exe -DCMAKE_C_COMPILER=D:/mingw64/bin/gcc.exe -DCMAKE_MAKE_PROGRAM=D:/mingw64/bin/mingw32-make.exe`. This is the same configuration as earlier baselines, in a new and empty directory.
- **Build:** `cmake --build build-main-post-merge -j 6`.
- **Desktop smoke:** `ctest --test-dir build-main-post-merge -R "desktop_smoke|desktop_footwear_smoke" --output-on-failure`.
- **Full CTest:** `ctest --test-dir build-main-post-merge -E test_backend_client_live_server --timeout 14400 -j 3 --output-on-failure -V`.

| Step | Result |
|---|---|
| Configure | rc 0 (256 s) |
| Build at HEAD as committed | **rc 2**: `main.cpp` errors (above) |
| Build with the fix | rc 0; `clo3d_desktop.exe` sha256 prefix `e22dcc1ba8c29bb5` |
| Desktop smoke | rc 0: `desktop_smoke` 29.7 s, `desktop_footwear_smoke` 7.7 s |
| Registry | 92 tests. `test_backend_client_live_server` is registered `DISABLED` (needs a live backend), so it is excluded by the established convention |
| **Full CTest** | **rc 0: 91 of 91 passed, 0 failed, 0 not run; 8,773 s** |

Selected garment results from that run:

| Test | Result |
|---|---|
| `test_school_uniform_motion_cloth` | Passed (2,728 s) |
| `test_school_uniform_tie_clip_jump` | Passed |
| `test_boxer_shorts_motion_cloth` | 0 gated failures (the Dance mandiya stretch waiver stands) |
| `test_briefs_motion_cloth` | 0 gated failures (the Spin penetration-fraction waiver stands) |
| `test_briefs_garment`, `test_motion_metrics` | Passed |
| `test_layered_outfit` | Passed (233 s) |
| Jeans and shorts motion | Passed |
| 29 footwear tests (products, heels, Roman sandals, socks, motion, interaction, serialisation, rendering, desktop footwear smoke) | All passed **with main's `a55659c` footwear content and its own known-limitation lists** |

Earlier evidence, not reproduced here and on different source:

- 62/62 on `5b73f1b` (2026-11-10, pre-merge);
- 91/91 in the integration workspace, with the later footwear round.

Python was not run: no Python source changed.

**Environment:** Windows 10, MinGW-w64, RelWithDebInfo, `-j 3` (timings are under parallel load).

## Application checks

These use the real desktop app (`build-main-post-merge`, `--smoke-frames N --wait-fit --view3d --collapse-studio`). Images are in `images/post_merge/`. The saved outfits are copies of `D:\clo3d-footwear-integ3\persist\*.json`.

| Check | Command (key options) | Result |
|---|---|---|
| Garment and footwear together | `--garment briefs --footwear sneaker --sock crew` | Fit 420 steps, 0/638 inside the body; briefs, socks and sneakers rendered (`briefs_sneaker_crew.jpg`) |
| Heel height | `--garment jeans --footwear stiletto --heel-height 70` | Fitted; raised-heel foot posture rendered with the jeans (`jeans_stiletto70.jpg`) |
| Outfit with footwear, load | `--outfit persist_stiletto70.json` | "Footwear from …: Persistence stiletto 70"; saree outfit plus shoes (`outfit_stiletto70.jpg`) |
| Invalid footwear in an outfit | `--outfit persist_invalid.json` (heel 0.5 m) | Rejected: "footwear definition: heel height out of range"; the outfit loads without footwear (`outfit_invalid.jpg`) |
| Legacy outfit without footwear | `--outfit persist_old_no_footwear.json` | Loads; no footwear (`outfit_legacy_nofootwear.jpg`) |
| Missing footwear file | `--footwear-file does_not_exist.json` | Exits with code 2: "cannot read …" |
| Motion playback with footwear | `--garment briefs --footwear school_shoe --sock ankle --footwear-simulate --clip "ZD-ECN Walk" --simulate`, 60 frames | Runs to t = 0.98 s; renders (`briefs_walk_sneaker.jpg`; despite the file name, the shoe is the school shoe) |
| Construction tree | Desktop UI | Shows the selected garment's name |

**Not checked interactively:** clicking through the Footwear tab and the Garment tab by hand, and saving an outfit from the UI. Saving is covered by `test_footwear_serialization` and the saree outfit tests.

## Inventory (from source)

**Garments** (`GarmentKind`): grown-on tee, set-in sleeve tee, A-line skirt (reference), half-circle skirt, legacy shell, jeans, denim shorts, blouse, saree blouse, saree outfit (with petticoat; dupatta and shawl as draped textiles), school uniform, boxer shorts, briefs.

**Footwear** (`FootwearKind`, 17 products):

- open and flat: flip-flop, house slipper, sandal;
- closed: school shoe, casual shoe, sneaker, loafer, Mary Jane;
- Roman sandals: Roman, gladiator, Roman ankle, gladiator calf;
- heeled: stiletto pump, block-heel pump, wedge, platform, ankle-strap heel.

**Socks:** no-show, ankle, crew, knee-high.

**Persistence:** the saree outfit JSON (v1/v2) with embedded footwear. Single garments are not persisted.

## Garment status carried forward (unchanged by the merge)

| Garment | Status |
|---|---|
| School uniform | Accurate 11/11 strict. Known limitations: Interactive Pose point one-frame 18.4 mm seam gap; Interactive Jump one tie crossing; the standard tie above the neck in 13/231 Jump frames; hand–skirt contacts off |
| Boxer shorts | Accurate 10/11 strict (Dance mandiya stretch waived, 22.8%); Interactive 5/11 |
| Briefs | Accurate 10/11 strict (Spin penetration fraction waived, 2.19%); Interactive 6/11; the fit-stage gate (15%) is provisional; positive hip ease; not calibrated |

## 2026-11-11 (later): integrated baseline with the footwear reliability round

**This section supersedes the 91/91 baseline above as the reference for further work.**

### Port

The footwear reliability round from `D:\clo3d-footwear-integ3` was ported selectively, as authorised by the user. Its change set is `round_2026-11-10_changes.patch`, scoped to `cpp/footwear/`.

**Checks before porting:**

- Main's `cpp/footwear` equalled the patch base, because the merge left the footwear subsystem at `a55659c`.
- The integration workspace still matched the source manifest of its 91/91 run (all 270 files).
- Each hunk was read.
- `git apply --exclude='docs/*'` was used on the working tree only; `docs/` was not applied and nothing was committed.

**Afterwards:** every `cpp/footwear` file equals the validated source, ignoring line endings. `apps/desktop/src/main.cpp` (the compile fix) and every file outside `cpp/footwear` are untouched by the port.

| Ported change | Content |
|---|---|
| Coverage measurement (`FootwearCollision.h`) | A closed shoe covers the foot below its collar line (> 5 mm below the nearest collar point), not "ahead of a fraction of the foot". This is the loafer measurement correction. It also checks the pumps' and Mary Jane's heel counters, which were previously unchecked |
| Sock containment (`FootwearContact.h`) | A sock inside a shoe is kept within the shell walls only (upper, toe cap, heel counter), not the double-sided collar binding tube |
| Collar continuity (`FootwearFactory.h`) | The low-vamp collar blends from the quarter onto the foot over 90 mm, smoothed along the loop. It used to step 28–35 mm |
| Back stay (`FootwearFactory.h`, `FootwearGeometry.h` `hugPathVarying`) | The ankle-strap and Roman back stay lies on the skin and lifts only over the rings it crosses. It used to be held 9–16 mm off |
| New tests | `test_footwear_coverage`, `test_footwear_collar_continuity`, `test_footwear_sock_containment`; diagnostic `diagnostic_strap_fit`; interaction tests `saree_over_sandal` and `uniform_over_school_shoe` |
| Known limitations (`footwear_motion_known_limitations.inc`) | The loafer `outside_depth` entries are removed: a measurement artifact, and the loafer now passes, with outside depth ≤ 0.56 mm against 6 mm in all clips. **36 pump `outside_depth` entries are added:** exposed by the corrected check, named individually, known failures, not fixed. The heel `ground_excess` and pump `shell_depth` entries remain, with re-measured values |

No test threshold was changed. Test-file changes add diagnostic output only.

### Source of the result

HEAD `b3732fc` plus these uncommitted changes:

- `apps/desktop/src/main.cpp` (the compile fix);
- the 11 modified and 4 new `cpp/footwear` files listed above.

The pre-existing user files are unchanged: school-uniform images, review folders, the `parametric_provider.py` whitespace change, and the untracked image folders.

The source was snapshotted before the build. Garment-library edits made after the build finished are not in the tested binaries.

### Verification

| Step | Command | Result |
|---|---|---|
| Focused footwear and interaction (incremental `build-main-post-merge`) | `ctest -R "test_footwear_(collar_continuity|coverage|sock_containment|heels|contact|collision|motion|.*_over_.*|sock_in_school_shoe_ankle)$" -j 3` | **14 of 14 passed**, 2,930 s. Includes `uniform_over_school_shoe` on main's current uniform (the integration had tested it on the `b71701f` uniform) |
| Configure (new directory `build-main-integrated`) | Same command as above, with `-B build-main-integrated` | rc 0 |
| Build | `cmake --build build-main-integrated -j 6` | rc 0; desktop sha256 prefix `351aac354bd87c14` |
| Desktop smoke | `ctest --test-dir build-main-integrated -R "desktop_smoke\|desktop_footwear_smoke"` | rc 0 |
| Registry | | 97 tests; `test_backend_client_live_server` is `DISABLED` and excluded |
| **Full CTest** | `ctest --test-dir build-main-integrated -E test_backend_client_live_server --timeout 14400 -j 3 --output-on-failure -V` | **rc 0: 96 of 96 passed, 0 failed, 0 not run; 11,423 s** |

Selected times from that run:

| Test | Time |
|---|---|
| `test_school_uniform_motion_cloth` | 3,169 s |
| `test_footwear_motion` | 1,570 s |
| `test_footwear_uniform_over_school_shoe` | 1,861 s |
| `test_footwear_saree_over_sandal` | 1,950 s |
| `test_boxer_shorts_motion_cloth` | 408 s |
| `test_briefs_motion_cloth` | 280 s |
| The three new footwear tests | under 10 s each |

### Footwear status on main now

| | Products |
|---|---|
| Within limits | Flip-flop, slipper, sandal, school shoe, casual shoe, sneaker, four Roman sandals, Mary Jane, **loafer (after the measurement correction)** |
| Known failures, named per clip and not fixed | Heel `ground_excess` (5.0–7.1 mm against 5 mm); pump `shell_depth` (12.6–18.1 mm against 12 mm); **pump `outside_depth` (9–41 mm against 6 mm, newly exposed by the corrected check)** |

The sock and garment interaction limitations are as recorded in `FOOTWEAR_FINAL_VALIDATION.md`. That document is in the footwear worktree, uncommitted, and was not copied.

The avatar has no toe joints. No biomechanical or high-heel validation is claimed.
