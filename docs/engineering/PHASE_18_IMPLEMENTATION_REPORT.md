# Phase 18 implementation report: garments built like sewn clothing (2026-12-25)

How it works now: [`GARMENT_COMPOSER.md`](GARMENT_COMPOSER.md) (construction, seams, friction), [`GARMENT_INSPECTION.md`](GARMENT_INSPECTION.md) (fit check), [`STUDIO_RENDERING.md`](STUDIO_RENDERING.md) (the 3D view). This report records what was changed, tested and measured. Earlier phase: [`PHASE_17_IMPLEMENTATION_REPORT.md`](PHASE_17_IMPLEMENTATION_REPORT.md).

**In short**

- Garments made from a description now have darts, gathers, waistbands, cuffs, stand collars, facings and zips. All are ordinary, editable pieces and seams.
- The default trousers and the long jumpsuit, which failed in motion in Phase 17, now pass Walk and Squat within the unchanged limits. The squat margin of the trousers is small (19.8 % of 20 %).
- The assistant was tested with a real language model (Gemini) for the first time, from the request to the fitted garment.
- Not everything improved: the front bodice is stretched more over the chest at rest than in Phase 17 (2.2).

| Dress with darts and back zip, front and back; gathered dress; denim skirt with waistband |
|---|
| ![Dresses and skirt](images/phase18/dresses_and_skirt.png) |

| Top with cuffs, stand collar and front zip; one-shoulder jumpsuit; trousers; tee over a skirt |
|---|
| ![Shirt, jumpsuit, trousers, outfit](images/phase18/shirt_jumpsuit_trousers_outfit.png) |

| Planned by Gemini: wide trousers, dinner dress, 1950s dress |
|---|
| ![Garments planned by a language model](images/phase18/language_model_garments.png) |

The dark line across the white tee is the skirt's waistband coming through (see 3). Single pictures: [`images/phase18/`](images/phase18/).

## 0. Starting point

- Branch `main`, HEAD `8dc35d5`, with the uncommitted work of Phases 14 to 17. The worktree was saved in `D:\clo3d-p18\baseline\` before the first edit. Nothing was committed.
- Build tree `D:\clo3d-p16\build` (MinGW-w64 GCC 12.2, `-O2`).

## 1. Implemented and verified

### 1.1 Construction

| Part | How it is made |
|---|---|
| Waist darts | cut into bodice and skirt, sewn shut, aligned across the waist seam |
| Gathers | the skirt's waist edge is cut up to 1.5 times as long and drawn up in the seam |
| Waistband, cuffs, stand collar | separate double pieces, sewn on; the collar meets the zip |
| Facings | a second layer, 4 cm deep, on open neck and armhole edges of woven bodices |
| Zip | cuts the panel in two; an opening in the pattern, sewn shut in the simulation, drawn with teeth and tape stitching |
| Seat | the back waist rises 4 cm to the centre back |
| Bodice | front and back are longer at the centre by what the bust and shoulder blades need; the side seam follows the body's girth |

All parts can be set in the "Design a garment" form, by a command and by the assistant. Layers and facings of any piece can be edited in the pattern panel. A part that does not fit the garment is refused with the reason.

### 1.2 Seams and contact

Both are document settings: off by default, on for garments the designer creates. Older documents and the registered garments build as before.

- **Pressed seams.** Cloth used to turn at a seam like a hinge. It now resists bending there with twice the fabric's stiffness. On the test dress the 95th-percentile angle at the seams fell from 142 to 75 degrees.
- **Contact friction** depends on contact pressure (Coulomb) instead of a fixed loss of slip per substep.
- **Held waists** are spread evenly round the body and bound level. The local strain of a trouser waist went from between -21 and +38 % to 0.2 %.

The solver equations, defaults, tolerances and the 8 mm body offset were not changed.

### 1.3 The assistant

- It chooses construction for the request and says why: darts or stretch cloth, a zip where the garment could not be put on otherwise, more ease for squatting.
- It tests movement when the request asks for it, and keeps a change only if the measured result is better.
- **Language model.** `gemini-flash-lite-latest`, through the project's existing provider. In a planning test 8 of 8 answers were valid designs. Three requests were then run to the fitted garment on the final engine:

| Request (shortened) | Chosen by the model | Result |
|---|---|---|
| Fitted navy dress for a dinner, easy to put on | back zip | 0 serious findings, 152 s |
| High-waisted wide trousers to squat and walk in | high waist, 58 % leg ease, Walk and Squat | pass 12.7 % / 17.1 %, 0 serious, 61 crossing triangles, 325 s |
| 1950s dress, gathered skirt, square neck, cotton | gather 1.5, cotton jersey | 2 serious stretch findings; advises a zip for woven cloth, 104 s |

- Real answers showed two errors that the offline planner had not: trousers with a 10 cm inseam, and motion clips in the wrong field. Both are handled and tested. Other unknown fields are still refused.
- `GEMINI_MODEL` selects the model. Other Gemini models were tried and answered with overload or quota errors, so nothing is claimed about them. No other provider was called.
- **Data sent:** the request, the tool descriptions and a summary of the scene. That summary can contain the stored path of the open document; this was already so and was not changed.

### 1.4 Drawing

Stitch lines at hems and seams, zip teeth and tape. A weak light from the camera, so that the back of a garment can be read. Drawing does not affect the simulation.

### 1.5 Errors found

| What was seen | Cause | Now |
|---|---|---|
| The application froze on a garment with a zip | an endless loop when drawing short dashes; new in this phase | fixed, tested |
| One outfit fit crashed | with two self-colliding garments, contact read past the end of a list; the code is older, Phase 17 outfits could reach it | fixed; the new test fails on the old code |
| Waist seam 5 to 7 cm above the natural waist in front | no extra length over the bust | level |
| Cloth stood out like wings under the arms | side seam ignored the body's girth | side seams at most 28 mm off the body; small points remain |
| 16.7 mm gap at a trouser waist without pressed seams | the raised back waist was bound point by point | 0.00 mm |
| Up to 94 crossing triangles in a gathered dress | the waist seam started folded under | 0 |
| A script typed a value into the wrong field of the outfit panel, in some runs | the late message of a stopped build replaced the last answer and moved the rows below it; a user could be hit as well; the panel code is older | the message no longer replaces the answer, and its room is fixed |

## 2. Quality measured

### 2.1 Movement

Motion limits of the project, unchanged: stretch 20 %, depth in the body 15 mm, seam gap 15 mm. Same ten designs as in Phase 17, new cut. Stretch is the 95th percentile at the worst moment.

| Garment | Walk, Phase 17 | Walk, now | Squat, Phase 17 | Squat, now |
|---|---:|---:|---:|---:|
| Trousers | **24.1 % fail** | 14.7 % | **23.9 % fail** | 19.8 % |
| Long jumpsuit, short sleeves | 19.2 % | 13.6 % | **21.6 % fail** | 18.3 % |
| Playsuit | 15.2 % | 12.5 % | 19.1 % | 16.6 % |
| Dress | 6.5 % | 10.5 % | 7.3 % | 12.5 % |
| Long-sleeved dress | 10.0 % | 10.7 % | 10.5 % | 13.0 % |
| Skirt | 7.6 % | 9.5 % | 6.9 % | 10.4 % |
| Tee | - | 14.1 % | - | 16.1 % |
| One-shoulder dress | - | 9.5 % | - | 10.1 % |
| Strapless dress | - | 9.2 % | - | 9.5 % |
| One-shoulder jumpsuit | - | 13.0 % | - | 16.4 % |

All pass. The greatest depth in the body is 8.0 mm. The widest seam gap is 10.6 mm (long-sleeved dress, walking).

**Why the trousers pass now.** Three things changed together: the seat is longer, the waist is held evenly, and the default cut is wider (50 % ease at the thigh instead of 16 %, 23 % at the hip instead of 8 %). The wider cut is a large part of it. **Slim trousers still fail** in a squat, at about 28 %. The limits of the default trousers in both clips are now enforced by a test.

**Dresses and skirts stretch more in motion than before**, within the limits.

### 2.2 At rest

Production CPU solver, 420 steps, 25 mm spacing. "Serious" is the fit check's own level.

| Garment | Largest seam gap | Stretch, 95th percentile | Crossing triangles | Serious findings | Phase 17: stretch / serious |
|---|---:|---:|---:|---:|---:|
| Tee | 0.00 mm | 5.8 % | 0 | 0 | 6.1 % / 0 |
| Dress | 0.01 mm | 5.6 % | 0 | 1 | 2.8 % / 0 |
| One-shoulder dress | 0.01 mm | 4.9 % | 0 | 1 | 3.0 % / 0 |
| Strapless dress | 0.00 mm | 2.1 % | 0 | 1 | 1.6 % / 0 |
| Long-sleeved dress | 0.10 mm | 6.0 % | 3 | 1 | 5.1 % / 0 |
| Skirt | 0.00 mm | 1.6 % | 0 | 0 | 0.9 % / 0 |
| Trousers | 0.00 mm | 6.0 % | 30 | 0 | 9.2 % / 0 |
| Playsuit | 0.11 mm | 6.9 % | 9 | 1 | 7.3 % / 0 |
| One-shoulder jumpsuit | 0.13 mm | 4.4 % | 2 | 1 | not comparable (short legs) |
| Long jumpsuit, short sleeves | 0.10 mm | 6.5 % | 4 | 4 | 10.2 % / 1 |

In all ten, no particle is inside the body and no cloth triangle passes through the skin.

**Worse than Phase 17:**

- Serious stretch findings on seven of the ten, up to 13.9 % on one bodice panel, mostly lengthwise over the chest. The bodice now sits against the body and its waist stays level; before, it could pull the waist up and stand away at the sides. A real pattern gives this length with a bust dart, which is missing here. That the dart would solve it is an expectation, not a result.
- 30 crossing triangles on the wider trousers (2 before), in folds at the inner thighs.

These are the designs as first drafted. The assistant refits them; its results for the pictures above:

| Garment | Seam gap | Serious findings | Movement |
|---|---:|---:|---|
| Dress with darts and zip | 0.02 mm | 1 (front bodice 10.1 %) | |
| Gathered dress with zip | 0.11 mm | 0 | |
| Denim skirt with waistband | 0.03 mm | 0 | |
| Trousers | 0.00 mm | 0 | Walk 14.7 %, Squat 18.7 % |
| One-shoulder jumpsuit with zip | 0.11 mm | 0 | Walk 13.3 %, Squat 16.2 % |
| Tee over denim skirt | 0.02 mm | 2 (38 crossing triangles at the waistband) | |
| Top with cuffs, collar, zip | 0.01 mm | 3 (collar and one cuff, 12 to 19 %) | |

## 3. Not verified, approximate or missing

- **Nothing is validated against real cloth.** Fabric values, skin friction and seam stiffness are estimates. The figures describe this simulation on one neutral avatar.
- **A waistband shows through a close tee** worn over it (38 crossing triangles).
- **Small bands** (collar, cuffs) keep a local stretch of up to 19 %.
- **A held waist does not ride down** in a squat, as a real one does. Two models of that were tried and rejected: one tore the waist (39 to 43 %), one opened seams by 7 mm.
- **Missing:** bust darts, pleats, linings, pockets, buttons, lapels, grading. Gathers go up to 1.5 times. A zip does not open in the simulation.
- **Skirt flare** is cut in at the side seams and falls into a fold there. Trouser hems and side seams show small points of cloth.
- **Fits still sway** when they reach the step limit.
- **The language model** was tested with a handful of requests to one small model. Its answers vary between runs.
- **GPU physics** was not touched and stays experimental.

## 4. Performance

| | Measured |
|---|---|
| Studio frame, 1400 x 900, GTX 950M, garment standing | 6.4 to 7.2 ms median, up to 8.2 ms 95th percentile, with a compiler running beside it |
| Fit, 420 steps, three at once | 45 s (skirt) to 136 s (long-sleeved dress), with a compiler running beside it |
| Assistant, three requests with the language model | 104 to 325 s, almost all of it fitting |

Phase 17 measured 5.8 to 6.4 ms per Studio frame for two scenes, and 39 to 108 s for the same fits. The machine was busier this time, so the difference is not a measure of the new code. The integrated GPU was not measured again.

## 5. Tests

Build tree `D:\clo3d-p16\build`, final engine source.

| | Command | Exit code | Result |
|---|---|---:|---|
| Build | `mingw32-make -j2` (desktop files `-j1`) | 0 | |
| CTest, full | `ctest --test-dir D:/clo3d-p16/build -E test_backend_client_live_server --timeout 6000 -j 4` | **8** | 150 executed, 1 excluded: **147 passed, 3 failed**; 7,858 s |
| CTest, desktop tests after the fix below | `ctest ... -R desktop -j 3` | 0 | 17 of 17 passed |
| Python | `python -m pytest python/tests tests -q -rs` | 0 | **530 passed**, 0 failed, 0 skipped; 797 s |
| Python tests that drive the application, after the fix | two files | 0 | 11 passed |

**The full run was not clean.**

| Failed in the full run | Cause | Now |
|---|---|---|
| `test_boxer_briefs_motion_cloth` | known: `boxer_briefs_failures=11`, 0xc0000409, same output as in Phase 17 | **still fails** |
| `desktop_texture_preview_ui` | two new switches in the pattern panel pushed the texture fields out of view | switches moved to their own section; passes |
| `desktop_outfit_builder_ui` | the late message of a stopped build (1.5); it failed in 3 of 6 runs | fixed; passes, and the affected part passed 9 of 9 repeats |

After that run only two panel files of the application changed (`PatternWorkspacePanel.h`, `OutfitWorkspacePanel.h`). All desktop tests were run again; the 133 others were not, because they do not use these files. There is therefore no single full run of the final source.

The BoxerBriefs fingerprint `0x40462b5dfd4e413a` is unchanged. **Compared with Phase 17,** 133 of 149 common tests have identical output after removing times and paths. The others differ in frame counts, positions of controls, and the garments of the designer. Where tests print fit results of registered garments, the values are equal. New: `test_garment_construction`.

Logs: `D:\clo3d-p18\logs\` (`ctest_full.log`, `full_LastTest.log`, `pytest_full.log`, `ctest_desktop3.log`, `compare_p17_p18.txt`).

## 6. Files

New: `cpp/fitting/tests/test_garment_construction.cpp`, this report, `images/phase18/`.

Changed, engine: `GarmentComposer.h`, `GarmentSimulation.h`, `GarmentDocument.h`, `GarmentDetails.h`, `PatternModel.h`, `PatternCommands.h`, `OutfitBuilder.h`, `FabricPresets.h`, `SewnGarmentBuilder.h`, `DeformableBodyCollider.h`, `ClothTriangleCollision.h` and its test, `cpp/fitting/CMakeLists.txt`.

Changed, application: `DesignForm.h`, `PatternWorkspacePanel.h`, `OutfitWorkspacePanel.h`, `SimulationSession.h`, `ViewportRenderer.h`, `CharacterShaders.h`, `tests/ui/design_garment.json`.

Changed, Python: `design_request.py`, `garment_designer.py`, `langgraph_agent.py`, `tool_registry.py`, `llm_provider.py`, `test_garment_designer.py`.

Raw results: `D:\clo3d-p18\` (`logs\final_ten.txt`, `logs\final_find.txt`, `logs\gem_e2e3.txt`, `final3`, `gemini`, `shots`).

## 7. Next steps, in order

1. A bust dart, judged by the lengthwise stretch over the chest (2.2).
2. A waist that can ride down on the body, so that slim trousers can pass a squat.
3. Contact between the layers of an outfit at thick edges such as waistbands.
4. Measured fabric values: weight, stretch, bending and friction of a few real cloths, before any claim about realism.
5. A larger, repeatable test of the assistant with language models.
