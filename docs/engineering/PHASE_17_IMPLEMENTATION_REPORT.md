# Phase 17 implementation report: garments from a description, checked and improved (2026-12-24)

How it works now: [`GARMENT_COMPOSER.md`](GARMENT_COMPOSER.md) (design to pattern), [`GARMENT_INSPECTION.md`](GARMENT_INSPECTION.md) (what is wrong with a fit), [`STUDIO_RENDERING.md`](STUDIO_RENDERING.md) (the 3D view). This report records what was changed, tested and measured. Earlier phase: [`PHASE_16_IMPLEMENTATION_REPORT.md`](PHASE_16_IMPLEMENTATION_REPORT.md).

**In short:** a sentence or a form now produces an ordinary, editable, sewn pattern. The application fits it, lists what is wrong and where, and the assistant changes the design and fits again when that helps. Tops, dresses, skirts, trousers and one-piece garments can be made. The 3D view has shadows and smooth cloth.

| "Make a fitted white short-sleeve tee and a long denim skirt" | "Design a red one-shoulder jumpsuit with full-length legs and a zip" | The same jumpsuit, cloth stretch |
|---|---|---|
| ![Tee and denim skirt](images/phase17/outfit_studio.png) | ![One-shoulder jumpsuit](images/phase17/jumpsuit_studio.png) | ![Stretch: grey none, red 15 % and more](images/phase17/jumpsuit_stretch.png) |

Both were made by the assistant with the offline planner. It reported that the zip was not made. Further pictures, Studio and classic: [`images/phase17/`](images/phase17/).

## 0. Starting point

- Branch `main`, HEAD `8dc35d5`. The worktree was saved in `D:\clo3d-p17\baseline\` before the first edit.
- Build tree `D:\clo3d-p16\build` (MinGW-w64 GCC 12.2, `-O2`), as in Phase 16. The Phase 16 binaries are kept in `D:\clo3d-p16\phase16_bin\`.

## 1. Implemented and verified

### 1.1 What is new for the user

| Before | Now |
|---|---|
| A garment that is not in the library had to be drawn point by point | "Design a garment": type, neckline, shoulders, sleeves, ease, lengths, cloth, colour |
| The assistant could edit a pattern, not make a new kind of garment | "Make a fitted white short-sleeve tee and a long denim skirt" gives a fitted outfit |
| A fit gave a seam gap and a stretch figure | "Fit check" lists each problem with its piece, its place on the body and what to change |
| Flat-shaded 3D view, no shadows | Studio rendering: cast shadows, smooth cloth, thread relief, 4x anti-aliasing; the earlier look is one switch away |
| Strain visible only as a number | "Show cloth stretch" colours the cloth by strain |

### 1.2 How it is built

- **One model.** The designer issues one command, `compose_garment`, on the same command path as the panels, the CLI and the assistant. The result is an ordinary pattern document. Undo, preview, approval, save and hand editing work as before.
- **Hand edits are protected.** A redraft over hand edits is refused unless it is asked for.
- **Pattern engine:** curved outlines that the mesher could not reproduce are meshed with the outline as fixed edges. Seams can carry a further layer. Sleeves, legs and skirts have their own placement.
- **Self-contact** is an option of a document, off by default and on for garments the designer creates. Existing documents and registered garments do not use it.
- **Assistant:** `design_garment`, `improve_garment_fit` and `apply_fit_proposal`. A change to an open garment is only proposed until the user approves it.

### 1.3 Errors of this phase, found by looking and measuring

| What was seen | Cause | Now |
|---|---|---|
| Skirt hems curled under, 72 crossing triangles on a skirt | the bulge of a curved hem was arranged around the whole body | 0 crossing triangles; turned-under area 11 % to below 0.5 % |
| Crotch seams opened with self-contact (3.6 and 8.5 mm) | sewn points were pushed one by one | they move together: 0.01 and 0.23 mm |
| Sleeved jumpsuits overstretched | fitted with the arms straight out | own fitting pose: arms lowered, legs apart |
| One-piece garments pulled lengthwise | no extra torso length | `torso_ease`, 4 cm unless said; the assistant can raise it |
| Drafting a long-sleeved dress at 18 mm took close to a minute | up to seven remeshings of the garment per piece | under 2 s |
| The assistant failed on larger garments | a result line was longer than 64 KB | fixed, with a test |
| "Create a pattern ..." went to the new designer instead of the pattern tools | word rules too broad | earlier requests keep their route; tests added |
| The tabs of the outfit panel were pushed out of view | "Fit check" stood at the top | it now stands with the results |

### 1.4 An older crash, fixed

Renaming a garment in the outfit panel could end the application. The panel went on reading the document it had just replaced (`OutfitWorkspacePanel::selectedGarment`); the same lines are in HEAD. The cause was read from the stack trace of a crash that occurred once in 23 repeats under load. The first full run of this phase had crashed in the same test, without a trace; that it was the same error is likely, not proven.

`SimulationSession` now keeps a replaced document until the next frame, for every edit and not only for renaming. A new test (`scenarioEditWhileReading`) checks this directly. After the fix, 24 repeats under the same load ran without a crash.

## 2. Quality measured

Ten designs, fitted by the production CPU solver at 25 mm spacing. "Crossing" counts cloth triangles that pass through other cloth.

| Garment | Particles | Largest seam gap | Stretch, 95th percentile | Crossing triangles | Serious findings |
|---|---:|---:|---:|---:|---:|
| Tee, short sleeves | 1,453 | 0.00 mm | 6.1 % | 0 | 0 |
| Dress, scoop neck | 1,894 | 0.00 mm | 2.8 % | 2 | 0 |
| One-shoulder dress | 1,930 | 0.00 mm | 3.0 % | 0 | 0 |
| Strapless dress | 1,775 | 0.07 mm | 1.6 % | 0 | 0 |
| Long-sleeved V-neck dress | 3,368 | 0.02 mm | 5.1 % | 0 | 0 |
| Skirt | 1,258 | 0.00 mm | 0.9 % | 0 | 0 |
| Trousers | 2,137 | 0.01 mm | 9.2 % | 2 | 0 |
| Playsuit, V-neck | 1,703 | 0.17 mm | 7.3 % | 2 | 0 |
| One-shoulder playsuit | 1,619 | 0.15 mm | 7.3 % | 2 | 0 |
| Long jumpsuit, short sleeves | 3,310 | 0.23 mm | 10.2 % | 0 | 1 |

In all ten, no particle is inside the body and no cloth triangle passes through the skin. The serious finding on the long jumpsuit is lengthwise pull over the chest (15.3 % on the front bodice); the inspector suggests more torso length.

**The mesh size still matters.** At 18 mm instead of 25 mm a playsuit has a 95th-percentile stretch of 10.8 % and four serious stretch findings; seams (0.11 mm) and body contact stay good. A dress at 18 mm keeps 4.0 %, with no crossing triangles.

### 2.1 Movement

General motion limits of the project, unchanged (stretch 20 %, depth in the body 15 mm, seam gap 15 mm).

| Garment | Walk: result, stretch | Squat: result, stretch |
|---|---|---|
| Dress | pass, 6.5 % | pass, 7.3 % |
| Long-sleeved dress | pass, 10.0 % | pass, 10.5 % |
| Skirt | pass, 7.6 % | pass, 6.9 % |
| Playsuit | pass, 15.2 % | near the limit, 19.1 % |
| Long jumpsuit | near the limit, 19.2 % | **fail, 21.6 %** |
| Trousers, default ease | **fail, 24.1 %** | **fail, 23.9 %** |
| Trousers in denim with more ease (leg 0.28, hip 0.16) | pass, 17.8 % | near the limit, 18.8 % |

The last row is another garment, not a repair of the default one. It was measured with a slightly earlier build of this phase. The failures are in stretch only. The greatest measured depth in the body is 8.0 mm (dress, walking; limit 15 mm), and the widest seam gap is 7.9 mm (long jumpsuit, squat; limit 15 mm).

## 3. Not verified, approximate or missing

- **Trousers are at the stretch limit in motion.** See 2.1. The limit was not changed and no default was tuned to pass it.
- **No fit reaches "settled"** within the 420 steps: hems still sway by 7 to 20 mm per half second. The inspector says so each time.
- **Nothing here is validated against real cloth.** Fabric values are estimates. The figures describe this simulation on the neutral avatar.
- **The blocks are simple:** no darts, closures, pockets, collars, pleats or gathers. Whether a closed garment can be put on is not checked.
- **The assistant's language** was tested with the offline word-rule planner only. No language model was called in this phase.
- **GPU physics** was not touched and stays experimental. The GPU work of this phase is rendering only.
- **Visible in the pictures:** small points of cloth under the arms of sleeveless pieces, and shoulder seams that stand up slightly on sleeved ones. Both come from the simple blocks.
- **Smooth cloth is drawing.** It can hide a small intersection; the fit check and the classic view show the simulated triangles.

## 4. Performance

**The application now asks for the dedicated GPU.** On a laptop with two GPUs it was given the integrated one. Rendering only; the fit runs on the CPU as before.

Median time of a whole frame, GPU included, at 1400 x 900 without display sync (`--frame-times`, 150 frames, avatar standing):

| Scene | Intel HD 530, classic | Intel HD 530, Studio | GTX 950M, classic | GTX 950M, Studio |
|---|---:|---:|---:|---:|
| Tee and skirt | 9.1 ms | 37.0 ms | 1.9 ms | 6.4 ms |
| Long-sleeved dress | 8.2 ms | 34.3 ms | 1.8 ms | 5.8 ms |

Studio frames of all scenes measured: 27 to 37 ms on the integrated GPU, 5.2 to 6.8 ms on the dedicated one. The pictures of the two GPUs agree: no pixel differs by more than 16 of 255 levels. **On a machine with only an integrated GPU of this class, Studio rendering runs at about 30 frames a second or less;** the classic view is the faster choice there.

Fitting (420 steps, 25 mm, self-contact on, three garments fitted at once): 39 s (skirt) to 108 s (long-sleeved dress). Self-contact adds about 65 % to a fit. An outfit of tee and skirt took 217 s with it and 132 s without. Full contact with the skin surface is possible but slow: 414 s for a dress, against 61 s. The fit check itself takes 0.06 to 0.16 s.

An assistant run is mostly fitting: 256 s for the jumpsuit (three versions; serious findings 1 to 0, penalty 3.60 to 2.34) and 206 s for the tee and skirt.

## 5. Tests

Final source, build tree `D:\clo3d-p16\build`, nothing else running:

| | Command | Exit code | Result |
|---|---|---:|---|
| Build | `mingw32-make -j3` | 0 | |
| CTest | `ctest --test-dir D:/clo3d-p16/build -E test_backend_client_live_server --timeout 6000 -j 4` | **8** | 150 registered, 1 excluded, 149 executed: **148 passed, 1 failed**, 0 skipped, 0 disabled; 7,866 s |
| Python | `python -m pytest python/tests tests -q -rs`, with the built engine and desktop application | 0 | **526 passed**, 0 failed, 0 skipped; 915 s |

The failure is `test_boxer_briefs_motion_cloth` (`boxer_briefs_failures=11`, exit code 0xc0000409). It is the known one, with the same output as in Phase 16. The BoxerBriefs fingerprint `0x40462b5dfd4e413a` is unchanged.

**Compared with Phase 16:** 147 tests are common to both runs. After removing times and paths, 131 have identical output. The other 16 all passed in both runs. They differ in frame and poll counts, button positions, new state fields, the share of changed pixels in the picture of a running fit, one message that now names the added fit pose, and one added scenario. Where these tests print fit results, the values are equal. New: `test_garment_composer`, `desktop_design_garment_ui`.

**The first full run was not clean:** 4 of 149 CTest tests and 3 of 403 Python tests failed (`python/tests` only; that run left out the `tests` folder).

| Failed in the first run | Cause |
|---|---|
| `test_boxer_briefs_motion_cloth` | known, unchanged |
| `desktop_document_lifecycle_ui` | crash, see 1.4 |
| `desktop_recovery_kill_restart` | outfit tabs out of view, see 1.3 |
| `desktop_design_garment_ui` (new) | the drop-downs of the form were not known to the test driver |
| three Python tests of the assistant | requests sent to the wrong tool, see 1.3 |

Logs: `D:\clo3d-p17\logs\` (`ctest_full.log`, `full_LastTest.log`, `pytest_full.log`, `compare_p16_p17.txt`; the first run in `first_run\`; the crash trace in `rename_crash_trace.txt`).

## 6. Files

New:

- `cpp/fitting/GarmentComposer.h`, `cpp/fitting/GarmentInspector.h`, `cpp/garment/ConstrainedTriangulation.h`, `cpp/rendering/StudioPass.h`
- `apps/desktop/src/DesignForm.h`, `apps/desktop/src/GarmentWorkUi.h`, `apps/desktop/tests/ui/design_garment.json`
- `python/design/` (`garment_designer.py`, `design_request.py`, `document_store.py`), `python/tests/test_garment_designer.py`
- `cpp/fitting/tests/test_garment_composer.cpp`
- `GARMENT_COMPOSER.md`, `GARMENT_INSPECTION.md`, `STUDIO_RENDERING.md`, this report, `images/phase17/`

Changed, main ones: `PatternModel.h`, `PatternCommands.h`, `GarmentDocument.h`, `GarmentSimulation.h`, `OutfitBuilder.h`, `OutfitPose.h`, `ClothTriangleCollision.h`, `SewnGarmentBuilder.h`, `ProceduralClips.h`, `MotionController.h`, `ClothRenderer.h`, `CharacterShaders.h`, `RenderPipeline.h`, `ViewportRenderer.h`, `AppShell*.cpp`, `main.cpp`, `SimulationSession.h`, `OutfitWorkspacePanel.h`, `PatternWorkspacePanel.h`, `test_desktop_document_lifecycle.cpp`, `engine_cli.cpp`, `engine_client.py`, `llm_provider.py`, `tool_registry.py`, `langgraph_agent.py`.

Raw results: `D:\clo3d-p17\` (`eval\final_all`, `eval\motion4`, `logs`, `shots`).

## 7. Next steps, in order

1. Trousers: a better crotch and seat block (more seat length for sitting and squatting), judged by the motion limits.
2. Darts and gathers in the composer; they are what separates these blocks from real bodices.
3. Fabric values from measurements, before any claim about realism.
4. A settling criterion that separates sway from drift, so that fits can end earlier.
5. The assistant with a language model, with the same tests.
