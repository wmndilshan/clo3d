# Footwear Implementation Report (2026-11-07)

> **Superseded in part (2026-11-08).** Updated status (2026-11-08): see FOOTWEAR_FINAL_VALIDATION.md for current results. Superseded statements in this report, kept as written: the ground-excess cause and the "no IK" remedy (wrong; see FOOTWEAR_MOTION_VALIDATION.md note), "outfit loading not wired" (now wired), sock ease values, and the six-product scope.

Written for the engineer or agent integrating this work into the main tree.

**State:** implemented in worktree `D:\clo3d-footwear-worktree`, branch `feature/footwear-subsystem`, based on commit `1b16707`. **Nothing is committed or merged.** All changes are uncommitted in that worktree.

## 1. Result

| | |
|---|---|
| Products | Flip-flops, house slippers, sandals, school shoes, casual shoes, sneaker-style shoes |
| Socks | No-show, ankle, crew, knee-high, through the existing cloth pipeline |
| Full CTest, isolated build | **59 of 60 passed, rc = 8, 4,605 s.** All 14 footwear tests pass. The one failure, `test_layered_outfit`, already exists at the baseline commit (section 6) |
| Integrated with the live main tree | Patch applies (`main.cpp` by fuzz, section 7). `test_layered_outfit`, 5 footwear tests and `desktop_smoke` pass there. School uniform with shoes and socks runs and walks |
| Weakest results | No-show and knee-high socks exceed stretch p95 on 7 and 5 of 11 clips (up to 0.241 against 0.20). All products exceed ground excess on 3 clips (up to 7.26 mm against 5 mm) |

Architecture, fitting, collision, materials and motion detail are in the companion documents: `FOOTWEAR_ARCHITECTURE.md`, `FOOT_MEASUREMENT_AND_FITTING.md`, `SOCK_PATTERN_AND_SIMULATION.md`, `RIGID_FOOTWEAR_CONSTRUCTION.md`, `FOOTWEAR_COLLISION_AND_ATTACHMENT.md`, `FOOTWEAR_MATERIALS_AND_RENDERING.md`, `FOOTWEAR_MOTION_VALIDATION.md`.

## 2. Files changed

### Existing files (79 lines added, 3 removed)

| File | Change |
|---|---|
| `CMakeLists.txt` | `add_subdirectory(cpp/footwear)` |
| `apps/desktop/CMakeLists.txt` | Links `clo3d_footwear`; adds `desktop_footwear_smoke` |
| `apps/desktop/src/AppShell.h` | Include, setter, panel member, tab flag |
| `apps/desktop/src/AppShell.cpp` | The Footwear tab (4 lines) |
| `apps/desktop/src/ViewportRenderer.h` | `setFootwear`, floor at the footwear's ground, the draw call |
| `apps/desktop/src/main.cpp` | Session creation, per-frame `advance`, automation flags, waiting on the job |

No file under `cpp/physics`, `cpp/scene`, `cpp/avatar`, `cpp/geometry`, `cpp/garment` or `cpp/fitting` is modified, and neither is `SimulationSession.h` or `CharacterShaders.h`. No existing test or limit is changed.

### New files

- `cpp/footwear/`: `CMakeLists.txt`, `FootMeasurement.h`, `FootwearAttachment.h`, `FootwearBuildJob.h`, `FootwearCollision.h`, `FootwearDefinition.h`, `FootwearFactory.h`, `FootwearGeometry.h`, `FootwearMaterial.h`, `FootwearSerializer.h`, `FootwearTypes.h`, `SockGarments.h`.
- `cpp/footwear/tests/`: `test_foot_measurements`, `test_footwear_geometry`, `test_footwear_products`, `test_footwear_collision`, `test_footwear_materials`, `test_footwear_serialization`, `test_footwear_rendering`, `test_footwear_motion`, `test_sock_pattern`, `test_sock_motion` (`.cpp`), and two `*_known_limitations.inc`.
- `cpp/pattern/SockPatternGenerator.h`, `cpp/rendering/FootwearRenderer.h`, `apps/desktop/src/FootwearSession.h`, `apps/desktop/src/FootwearPanel.h`.
- `docs/engineering/`: the 8 footwear documents and `images/footwear/` (41 captures, about 3.5 MB each, 142 MB in total, since `PngWriter` does not compress).

The suggested tests `test_slipper_geometry`, `test_sandal_fitting` and `test_shoe_geometry` are covered within `test_footwear_products` and `test_footwear_geometry`.

## 3. Public API

```cpp
FootwearDefinition d = FootwearDefinition::make(FootwearKind::SchoolShoe, SockStyle::Ankle);   // typed configuration
FootwearBuild b = FootwearBuilder::build(d, characterAsset, progress);                         // or FootwearBuildJob::start / take
b.assembly.pose(poseEvaluation, skeletonPose, rig);                                            // every frame; a pure function of the pose
FootwearAssembly::groundY;                                                                     // the floor under the soles

FootMeasurer::measure(bindMesh, rig, FootSide::Left);                                          // frame, sections, measurements
FootwearCollision::measure(query, footBuild, skinnedVertices, rig, evaluation);                // read-only fit metrics
SockGarments::build(style, fit, design, bindMesh, rig);                                        // pattern, rest state, settings, regions
SockRetention::install(sim, collider, build.sock->retention, thickness);                       // after every copyStateFrom
SockPatternGenerator::develop(grid, crossScale); SockPatternGenerator::appendSock(...);        // body-agnostic
FootwearSerializer::save / load / embedInOutfit / loadFromOutfit;
FootwearMaterials::get(id);                                                                    // estimated presets
FootwearRenderer::draw(pipeline, frame, drawState);
ui::FootwearSession: apply, select, advance, simulate, pause, resetSock, drawState, groundY, display;
```

CLI flags are listed at the top of `apps/desktop/src/main.cpp`: `--footwear`, `--sock`, `--footwear-simulate`, `--footwear-file`, `--sock-stripes`, `--hide-left-foot`, `--hide-right-foot`, `--hide-sole`, `--footwear-collision`, `--footwear-measure`, `--footwear-wireframe`, `--footwear-tab`, `--orbit`, `--target`, `--no-floor`.

## 4. Decisions that an integrator should know

These are the places where the work departs from a simple reading of the brief, each from a measurement.

| Decision | Reason |
|---|---|
| The avatar is SMPL, not Antonia | The live code path loads SMPL. The brief's description is out of date |
| A sole is a rigid heel, a rigid toe and a flex zone, not one plate | The ball joint bends up to 60° in the clips |
| Worn surfaces take SMPL's pose correctives; the outsole does not | Correctives moved the heel pad 10 mm and toes through the cap by 9 mm |
| Sock rest state is a shaped 3D form, not the flat pattern | A heel has no exact development; local flattening strain stays high. Real socks are knit to shape. The brief allows a justified procedural construction |
| Socks need `SockRetention` | Without it the foot leaves the sock within a second on Walk (slip 437 mm) |
| Slip limits therefore check a mechanism, not a result | Slip is bounded by the retention radii by design. Stretch, seam gap and penetration are the results that can fail |
| The floor is lowered, the avatar is not raised | No skeleton, clip or threshold changes |
| All values are estimates | Ease, retention radii, material values and band ratios have no measured basis |

## 5. Motion and performance

Motion tables are in `FOOTWEAR_MOTION_VALIDATION.md`. Accurate quality, every frame, all 11 clips:

| Item | Within all limits | Exceeds |
|---|---|---|
| Each of the 6 products | 8/11 | Ground excess only, Walk, Dance step, Dance turn: 5.80–7.26 mm against 5 mm |
| Crew socks | 11/11 | – |
| Ankle socks | 9/11 | Stretch p95 0.2022, 0.2007 against 0.20 |
| Knee-high socks | 6/11 | Stretch p95 up to 0.241 |
| No-show socks | 4/11 | Stretch p95 up to 0.241 |

Every exceedance is named per clip and metric in the `.inc` files, so a test "pass" for these includes those named waivers. Causes of the sock exceedances have not been isolated. Interactive quality (reported, not gated) is within limits on 0–4 of 11 clips by style. No non-finite particles occurred.

| Cost | Measured |
|---|---|
| Rigid or hybrid geometry for a pair | About 160 ms |
| Sock pattern | 470–850 ms by style (up to 1,160 ms under load) |
| Sock fit | 0.8–8.2 s by style, on the worker |
| Rigid or hybrid pose, both feet | 0.47–1.06 ms per frame |
| Sock step, Accurate | No-show 36, ankle 62, crew 76, knee-high 113 ms per frame |
| Sock step, Interactive | No-show 18, ankle 30, crew 39, knee-high 59 ms per frame |
| Draw calls | One per region and foot: up to 22 for a shoe pair, plus up to 10 sock regions and detail meshes |

Timings ran with other work on the machine, so treat them as indicative. Render time was not measured separately. The application ran at 50–70 FPS with footwear alone (vsync) and 3.9 FPS with the Accurate school uniform and socks both simulating, where the uniform's step took 232 ms.

The test-only metrics cost 5–30 ms per frame and are not in the desktop path unless collision markers are on.

## 6. Tests

```powershell
cmake -S . -B build-footwear -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DFETCHCONTENT_FULLY_DISCONNECTED=ON `
  -DFETCHCONTENT_SOURCE_DIR_GLFW=D:/clo3d/build/_deps/glfw-src -DFETCHCONTENT_SOURCE_DIR_GLM=D:/clo3d/build/_deps/glm-src `
  -DFETCHCONTENT_SOURCE_DIR_IMGUI=D:/clo3d/build/_deps/imgui-src -DFETCHCONTENT_SOURCE_DIR_JSON=D:/clo3d/build/_deps/json-src
cmake --build build-footwear -j 6                                                   # rc = 0, 1,125 s
ctest --test-dir build-footwear -E test_backend_client_live_server --timeout 6000 -j 3   # rc = 8, 4,605 s
ctest --test-dir build-footwear -L footwear                                         # the footwear subset
```

Full run: 59 of 60 passed. Logs are in `build-footwear/logs/` (git-ignored) and `build-footwear/Testing/Temporary/LastTest.log`.

| Test | Result | Time s |
|---|---|---|
| `test_foot_measurements` | Passed | 4.9 |
| `test_footwear_geometry` | Passed | 3.1 |
| `test_footwear_products` | Passed | 6.2 |
| `test_footwear_collision` | Passed | 1.7 |
| `test_footwear_materials` | Passed | 0.8 |
| `test_footwear_serialization` | Passed | 1.7 |
| `test_footwear_rendering` | Passed | 3.5 |
| `test_sock_pattern` | Passed | 23 |
| `test_footwear_motion` | Passed, 18 named exceedances | 308 |
| `test_sock_motion_ankle` | Passed, 2 named | 285 |
| `test_sock_motion_crew` | Passed, 0 named | 388 |
| `test_sock_motion_no_show` | Passed, 7 named | 230 |
| `test_sock_motion_knee_high` | Passed, 5 named | 537 |
| `desktop_footwear_smoke` | Passed | 4.2 |
| `desktop_smoke` (existing) | Passed | 29 |
| `test_saree_kandyan_motion_cloth` (existing) | Passed | 2,316 |
| **`test_layered_outfit` (existing)** | **Failed, 0xc0000409** at `test_layered_outfit.cpp:94` | 72 |

**`test_layered_outfit` is not caused by this work.** It fails at the same assertion recorded for the 2026-11-06 run in `REPOSITORY_CLEANUP_REPORT.md`. This branch's diff touches none of its sources, the fix exists only in the main tree's uncommitted `GarmentSimulation.h` and `SareeOutfit.h` changes, and it **passes (rc = 0) in the integrated copy**, which has that fix and this patch.

## 7. Integration

**Do not `git merge` blindly.** The main tree has large uncommitted work on the same baseline. Tested procedure, performed on a scratch copy of the main working tree (never on `D:\clo3d` itself):

```bash
# In the footwear worktree: a patch of the code (docs copied separately).
git add -N cpp/footwear cpp/pattern/SockPatternGenerator.h cpp/rendering/FootwearRenderer.h apps/desktop/src/FootwearPanel.h apps/desktop/src/FootwearSession.h
git diff --binary -- . ':(exclude)docs' > fw.patch
git reset -q

# In the target tree. Everything except main.cpp applies cleanly:
git apply --exclude=apps/desktop/src/main.cpp fw.patch
# main.cpp: the live file differs in its flag list and has CRLF line endings.
sed -i 's/\r$//' apps/desktop/src/main.cpp                  # matches .gitattributes (eol=lf)
awk '/^diff --git a\/apps\/desktop\/src\/main.cpp/{p=1;print;next} /^diff --git/{p=0} p' fw.patch > main_only.patch
patch -p1 --fuzz=3 -N < main_only.patch                     # 8 hunks, all applied
```

Then:

1. Check the `main.cpp` result by eye. In the tested merge, the new option fields landed in the middle of `LaunchOptions`, which is valid but untidy; move them to the end of the struct.
2. Copy the docs and `images/footwear/` (consider compressing the images first; 142 MB is large for the repository).
3. Add the 8 documents to `docs/README.md` and the subsystem to `AGENTS.md` and `PROJECT_STATE.md`. These were left alone because the other agent has staged edits to two of them.
4. Rerun `ctest -L footwear` and the full suite.

### Conflicts and dependencies with the school-uniform work

| Item | Status |
|---|---|
| `main.cpp` | Textual overlap only, resolved by fuzz. Line endings differ |
| `AppShell.cpp/.h`, `ViewportRenderer.h`, `CMakeLists.txt` | Applied cleanly |
| School-uniform source files | No dependency in either direction; none modified |
| `MotionClothHarness.h` | Not used by footwear, which has its own tests |
| Running together | Verified in the integrated copy: `--garment school_uniform --footwear school_shoe --sock crew`, and walking with `--sock ankle --footwear-simulate --simulate` (`images/footwear/integration_school_uniform_*.png`) |
| Tie, frock or skirt against footwear | No collision; the skirt ends well above the shoes in those captures |
| School uniform completion | **Not re-verified after the other agent's later edits.** The copy was taken on 2026-11-07, and the main tree has changed since (66 status entries against 62). Repeat the procedure at integration time |

Integrated-copy results: build rc = 0; `test_layered_outfit`, `test_footwear_geometry`, `test_footwear_collision`, `test_footwear_serialization`, `test_footwear_products`, `test_sock_pattern` all rc = 0; `desktop_smoke`-equivalent run reported `fitted=1`. The motion tests and full suite were **not** run in the integrated copy.

## 8. Real captures

All in `docs/engineering/images/footwear/`, from `clo3d_desktop` with `--screenshot`. The two `comparison_*` sheets are assembled from those captures, unmodified apart from cropping to the viewport and adding labels.

| Required | Files |
|---|---|
| Bare foot reference | `bare_foot_reference`, `bare_foot_measurements` |
| Ankle and crew socks, front and side | `sock_ankle_front`, `sock_ankle_side`, `sock_crew_front`, `sock_crew_side` (also `sock_no_show`, `sock_knee_high`, `sock_simulated_fit`) |
| Flip-flops, slippers, sandals | `flipflop`, `slipper`, `sandal` |
| School and casual shoes | `school_shoe`, `casual_shoe` (also `sneaker`, `shoe_over_sock`) |
| Material close-ups | `closeup_shoe_material`, `closeup_sneaker_material`, `closeup_sock_knit` |
| Sole and strap detail | `sole_detail`, `sole_detail_school`, `strap_detail` |
| Walking | `motion_walk_shoes`, `motion_walk_socks`, `motion_walk_sandal` |
| Squat | `motion_squat_shoes`, `motion_squat_socks` |
| Spin | `motion_spin_shoes`, `motion_spin_flipflop` (also `motion_toe_stand_shoes`) |
| Comparisons | `comparison_alignment_bare_vs_fitted`, `comparison_collision_measurements`, plus their inputs `compare_*` |
| Application | `desktop_footwear_tab` |

Regenerate with `build-footwear/shots2.sh` (git-ignored; flags as in that script).

## 9. Known limitations

**Physics and fit**

- One validated body. Nothing shows compatibility with other proportions.
- No biomechanics: no IK, no ground reaction. Soles dip into the floor by up to 7.26 mm beyond the bare foot's own depth in three clips.
- Hybrid means kinematic: no shoe material mechanics and no upper deformation beyond following the skin.
- Footwear does not collide with garments, with socks, or with the other foot. Trouser hems can pass through shoes, and a sock under a shoe has no per-frame metric.
- Flip-flops and slippers cannot come off, in motions where real ones would.
- The toe post passes through the toe relief by up to 13.8 mm, because the template has no toe gap.
- Sock retention bounds slip by design, with estimated radii. The sock's panels are a layout, not flat rest lengths. The knit is isotropic.
- Three of four sock fits stop at the step cap rather than meeting the convergence criterion, with closed seams.

**Visual**

- Sock toe end: slightly pinched, with small skin spots at the tip in some views and poses.
- Tongue: a slightly blocky flap.
- Sandal straps: mild faceting. Sneaker and shoe uppers: soft creases over the vamp.
- Ribbing is shading, and tread reads faintly on a dark sole.

**Not done against the brief**

- Loading an outfit does not apply embedded footwear in the desktop app. `loadFromOutfit` exists and is tested; the tab has Save, Load and "Add to outfit file".
- No separate material preview view.
- Not reduced to a metric: sole orientation over time, and toe-box and heel clearance under motion (`FOOTWEAR_MOTION_VALIDATION.md`).
- Render time and background construction overhead are not measured separately.

## 10. Acceptance criteria

| # | Criterion | Status |
|---|---|---|
| 1 | Independent from garment pattern code where appropriate | Met. Socks use the cloth path deliberately |
| 2 | Fits the SMPL avatar | Met |
| 3 | Left and right | Met, each from its own measurements |
| 4 | Socks use the cloth pipeline | Met, with a shaped rest state and retention |
| 5 | Slippers and sandals use rigid geometry | Met, with a flex zone |
| 6 | Viable shoe representation | Met, kinematic hybrid |
| 7 | Follows avatar motion | Met |
| 8 | Collision and attachment validated | Met for the declared metrics; gaps in section 9 |
| 9 | Configurable materials and rendering | Met |
| 10 | Saved and loaded | Met for files; outfit loading not wired into the desktop |
| 11 | Desktop selection and inspection | Met, without a separate material preview |
| 12 | Motion tests pass declared criteria | **Partly.** The tests pass, with 32 named exceedances; only crew socks meet every limit on every clip |
| 13 | Existing garment tests unchanged | Met: no test edited. One pre-existing failure at the baseline (section 6) |
| 14 | School-uniform changes not lost | Met: `D:\clo3d` was not edited, apart from registering this worktree and branch in its `.git` |
| 15 | Integrable without architectural conflicts | Met on a copy; repeat at integration |
