# Phase 19 implementation report: fit, movement and measured cloth (2026-12-25)

How it works now: [`GARMENT_COMPOSER.md`](GARMENT_COMPOSER.md) (construction, moving on the body), [`FABRIC_MEASUREMENTS.md`](FABRIC_MEASUREMENTS.md) (laboratory records), [`GARMENT_INSPECTION.md`](GARMENT_INSPECTION.md) (fit check). This report records what was changed, tested and measured. Earlier phase: [`PHASE_18_IMPLEMENTATION_REPORT.md`](PHASE_18_IMPLEMENTATION_REPORT.md).

**In short**

- Slim trousers pass Walk and Squat within the unchanged limits on the standard avatar (18.8 % of 20 %; 28.4 % before). The waist now slides and tilts when the wearer bends. **On the smallest of five body shapes they still fail, by a little (20.4 %).**
- All ten designs of Phase 18 stretch less, at rest and in motion. Serious fit findings fell from 10 to 1.
- Waistbands no longer come through a top at rest. In a deep bend, garments worn over each other still cross for moments, and **a cuffed top over slim trousers fails the motion limit**.
- A fabric can carry a laboratory record. Every number is shown as measured, derived or estimated.
- A real language model could not change an existing design at all (0 of 16 requests). It now can (43 of 48), and an approval applies exactly what was shown.
- **Nothing is validated against real cloth or real garments.**

| Slim trousers and tee, front and back; tee over a skirt with a waistband; darted dress; slim jumpsuit |
|---|
| ![Garments](images/phase19/garments.png) |

| Slim trousers with a tee in a squat; slim jumpsuit in a squat |
|---|
| ![Squat, trousers](images/phase19/squat_outfit.png) |
| ![Squat, jumpsuit](images/phase19/squat_jumpsuit.png) |

## 1. A correction to Phase 18

The Phase 18 report explained the serious stretch of the front bodice by the missing bust dart. **That was mostly wrong.** The strain sat in the rows beside the shoulder, armhole and side seams. The two sides of a seam were pushed off the body one by one and then pulled together again, which left tension that nothing balanced. Treating the points of one stitch as one point removed most of it.

Bust darts were added as well. Measured on a woven dress with the final model, they do **not** lower the stretch:

| Woven dress | Stretch at rest | Walk |
|---|---:|---:|
| without bust darts | 2.9 % | 7.2 % |
| with bust darts | 2.9 % | 8.8 % |

They are kept because they shape the front as a tailor would, and can be turned off (`bust_dart: none`). The earlier report was left as it was.

## 2. Implemented

### 2.1 Fit and movement

Two new document settings, `joinedSeams` and `movingFit`. **Off for every older document and registered garment, on for garments the designer creates.** Both are in the pattern and outfit panels under "Seams and friction".

| What | Before | Now |
|---|---|---|
| Seams on the body | each side pushed separately | one stitch meets the body as one point |
| Friction | held cloth however hard it was pulled | cloth slips when the pull exceeds what friction can hold |
| Waist | fixed to the skin | a ring that slides, tilts and tightens as the body widens; an elastic gives, a sewn band first uses up its ease |
| Cloth between arm and trunk | inside one of them | halfway between, when there is no room for both distances |
| Trouser legs while sewing | could pass through each other | each stays on its side |
| Slim legs | only a narrow ease | a drafted shape (`leg_shape: slim`) with room at knee and seat |
| Garments over each other | the inner garment's edges came through | the outer one also keeps clear of the inner one's points and edges, 9 mm apart instead of 6 |

The solver equations, defaults, tolerances and the 8 mm body offset were not changed.

### 2.2 Measured fabrics

- Records can be loaded from the library or a file, in the application, by command and by the assistant.
- A table shows each value with its source. "Compare with the readings" pulls simulated strips beside the measured points.
- A fabric never becomes "verified" through a command. Synthetic test records are shown as synthetic.
- **No measurement was made in this phase.** Of the four records that ship, two come from literature and two are synthetic. None has shear or skin friction.
- The cotton twill record contradicts itself: it states 1,850 N/m, its own curve gives 2,840 N/m at 5 %. The curve is used, with a warning.
- The solver's stretch is linear, so it matches a curve at one strain only. For the twill the strips are about 7 % off the readings at 5 % strain and up to 228 % too stiff at 1 %.

### 2.3 The assistant

- **Changing a design.** The model names only what changes (`change_garment`). The agent copies the rest from the document and uses the same preview, approval and design command as every other change. Pieces edited by hand stay protected.
- **Approval applies what was shown.** Before, the model was asked again after the approval and could answer with other numbers: 38 % leg ease was shown and 42 % applied in one test. The shown plan is now kept and applied, once, while the document is unchanged. This also affected earlier phases.
- What the request says and the model leaves out is filled in ("front fly", the sleeves of a sweatshirt, cotton that is not jersey).
- The fit check offers alternatives and construction ("bust dart: side"), not only more ease.
- Outfits: the assistant now sees each garment's design.

## 3. Results

Production CPU solver, 25 mm spacing, 420 fitting steps, neutral avatar. Motion limits of the project, unchanged: stretch 20 %, depth in the body 15 mm, seam gap 15 mm, 2 % of points in the body. Stretch is the 95th percentile; in motion at the worst moment. All figures use the designs as first drafted, without the assistant's refit.

### 3.1 The ten designs

| Garment | At rest, P18 | now | Serious, P18 | now | Walk, P18 | now | Squat, P18 | now |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Tee | 5.8 % | 3.7 % | 0 | 0 | 14.1 % | 9.2 % | 16.1 % | 10.6 % |
| Dress | 5.6 % | 3.2 % | 1 | 0 | 10.5 % | 7.0 % | 12.5 % | 8.0 % |
| One-shoulder dress | 4.9 % | 3.0 % | 1 | 0 | 9.5 % | 6.4 % | 10.1 % | 6.8 % |
| Strapless dress | 2.1 % | 1.8 % | 1 | 0 | 9.2 % | 6.3 % | 9.5 % | 7.8 % |
| Long-sleeved dress | 6.0 % | 4.3 % | 1 | 0 | 10.7 % | 8.3 % | 13.0 % | 9.2 % |
| Skirt | 1.6 % | 1.4 % | 0 | 0 | 9.5 % | 6.6 % | 10.4 % | 7.0 % |
| Trousers | 6.0 % | 3.4 % | 0 | 0 | 14.7 % | 11.7 % | 19.8 % | 15.7 % |
| Playsuit | 6.9 % | 3.8 % | 1 | 0 | 12.5 % | 9.3 % | 16.6 % | 11.4 % |
| One-shoulder jumpsuit | 4.4 % | 3.6 % | 1 | 0 | 13.0 % | 10.3 % | 16.4 % | 11.8 % |
| Long jumpsuit, short sleeves | 6.5 % | 4.4 % | 4 | 1 | 13.6 % | 10.5 % | 18.3 % | 14.7 % |

All pass. The widest seam gap in motion is 0.0 mm (10.6 mm before). The greatest depth in the body is 8.0 mm. Crossing triangles at rest: trousers 13 (30 before), but the tee has 8 (0 before) and the playsuit 7 (9 before).

### 3.2 Slim legs

| | Walk | Squat | Largest slide of the waist |
|---|---:|---:|---:|
| Old cut, 16 % thigh and 8 % hip, Phase 18 model | 22.6 % fail | 28.4 % fail | held |
| Same cut, new model | 16.9 % | **21.9 % fail** | 47 mm |
| `leg_shape: slim` | 14.6 % | 18.8 % | 31 mm |
| Long jumpsuit, slim | 11.2 % | 16.1 % | - |

So the pass comes from both: the waist that moves, and a cut with more room (28 % thigh, 16 % hip). **The result depends on estimated numbers.** With twice the assumed grip of the waist, slim trousers reach 20.9 % and fail.

### 3.3 Other body shapes, Squat

| Body (chest) | Tee | Dress | Slim trousers | Long jumpsuit |
|---|---:|---:|---:|---:|
| Standard (102 cm) | 10.6 % | 8.0 % | 18.8 % | 14.7 % |
| larger (118 cm) | 11.1 % | 8.0 % | 16.2 % | 13.2 % |
| **smaller (90 cm)** | 11.9 % | 11.1 % | **20.4 % fail** | 16.0 % |
| slender (79 cm) | 9.0 % | 7.8 % | 16.3 % | 14.8 % |
| heavy (120 cm) | 13.5 % | 8.2 % | 18.4 % | 12.8 % |

At rest the 90 cm body has serious findings on the dress (1) and the jumpsuit (3), and the 79 cm body on the jumpsuit (1). Four more points of thigh ease bring the slim trousers of the 90 cm body to 19.7 %. The default was not widened for that one body.

### 3.4 Garments over each other

Triangles of one garment passing through the other.

| Outfit | At rest, P18 model | now | Squat, P18 model | Squat, now | Walk, now |
|---|---:|---:|---|---|---|
| Tee over skirt with waistband | 4 | 0 | 16.3 %, up to 83 | 11.9 %, up to 42, none at the end | 11.0 %, up to 26 |
| Tee over slim trousers with waistband | 13 | 0 | **26.6 % fail**, up to 93 | 17.5 %, up to 53 | 15.6 %, up to 25 |
| Cuffed top over slim trousers | - | 0 | - | **28.0 % fail**, up to 172 | **29.4 % fail**, up to 167 |

**The cuffed top fails.** The hand passes close to the thigh, there is no room for a cuff and trouser cloth between them, and the narrow cuff is stretched. The same top alone reaches 8.4 % in Walk. The Phase 18 model fails too, differently: 25.2 % and a 30.4 mm open seam. At rest it has 2 serious findings: folds of the bodice pass through each other at waist and hips.

### 3.5 The assistant

| Test | Result |
|---|---|
| Changes to a design, Gemini, before | 0 of 16 |
| Changes to a design, Gemini, now | 43 of 48 (15 of 16 on the requests used while building it, 28 of 32 on the others) |
| New garments, Gemini, on 18 unseen requests | 14 of 18; two of the misses are now filled in from the words, two were invalid values that are now accepted or asked again. Not scored a second time on unseen requests |
| Offline reader, unseen requests, scored once before correcting it | 34 of 40, then 22 of 30 on a second set |
| Offline reader, all 142 requests after correction | 142 (now a regression test, so no measure of unseen wording) |

Counted strictly. Among the misses are "shorter sleeves" answered with short instead of elbow sleeves, and a different shade of navy.

Eight requests were run from the words to the fitted garment with `gemini-flash-lite-latest`. All eight gave a garment with closed seams and nothing in the body. Seven had no serious finding, one had one (overalls). Where movement was asked for, both clips passed (slim trousers 13.9 % and 17.7 %, overalls 11.3 % and 15.7 %). Three changes were run on the real engine: refused without approval, applied with it. The model answered some calls with "overloaded" and was asked again. No other model or provider was tested.

**Data sent to the provider:** the request, the tool descriptions, and a summary of the scene including the design and, as before, the path of the open document.

## 4. Known limitations

- **All cloth, grip and friction values are estimates** unless a record says otherwise, and a record does not validate a garment.
- **Cuffs and sleeves against trousers** (3.4). Outfits cross for moments in deep bends.
- **Slim trousers on small bodies** (3.3).
- **A waist that slid down does not climb back** when the wearer stands up. It stops after 8 cm at most.
- **Seen in the pictures:** the hem of a tee worn over trousers rolls up in the squat and stays rolled; slim trouser hems come to a point above the foot; the slim jumpsuit folds sharply at the hips.
- **Collars and cuffs** still carry the highest local stretch.
- The tee and the playsuit still move about 12 mm in the last 30 fitting steps. The cause was not found.
- Stretch is linear per direction, without hysteresis; bending has no friction of its own.
- No pleats, linings, pockets, buttons, lapels or grading.
- The GPU solver was not touched and stays experimental.

## 5. Tests

*Filled in on 2026-12-27 (Phase 21) from the logs of the run on 2026-12-25: `D:\clo3d-p19\logs\ctest_full.log`, `full_LastTest.log`, `pytest_full.log`. Nothing was run again for this section.*

**Complete regression of this phase, 2026-12-25:** CTest 150 of 153 passed. pytest 539 passed, 3 failed, 148 subtests passed. `test_backend_client_live_server` was left out; it needs a running server.

| Failed | Status then | What it was |
|---|---|---|
| `test_boxer_briefs_motion_cloth` | known before this phase | the boxer briefs exceed the stretch limit in motion. Still open |
| `desktop_async_fit_ui`, `desktop_design_garment_ui` | new in this run | the scripts did not find a button. The 3D view of the test window was 107 and 98 pixels wide; it is 586 in runs that pass. Why the window was that small is not known. No check on the garments had failed |
| `test_outfit_workflow`, `test_tee_jeans_workflow`, `test_create_edit_fabric_save_reopen_undo_fit` (pytest) | **introduced by this phase** (`98e1cdd`) | since that commit an approval applies the plan that was shown (2.3). These tests sent a different plan with the approval, under the same words, and expected the new one |

**Later runs:** both desktop scripts passed unchanged in the complete run of Phase 20 (2026-12-27). The three Python tests were corrected in Phase 21 and pass; the agent was not changed.

## 6. Files

New: `MeasuredFabric.h`, `MeasuredFabricUi.h`, `design_changes.py`, `test_garment_behaviour.cpp`, `test_garment_layers.cpp`, `tests/ui/measured_fabric.json`, `test_design_requests.py` with `data/design_requests.json`, `test_design_changes.py`, `FABRIC_MEASUREMENTS.md`, this report, `images/phase19/`.

Changed, engine: `GarmentSimulation.h`, `DeformableBodyCollider.h`, `ClothTriangleCollision.h`, `GarmentComposer.h`, `GarmentInspector.h`, `GarmentDocument.h`, `PatternCommands.h`, `OutfitBuilder.h`, `FabricMeasurementData.h`, `BodyLandmarks.h`, `engine_cli.cpp`; `test_pattern_design.cpp` (two type names qualified, no check changed).

Changed, application: `AppShellStudio.cpp`, `AppShell.h`, `DesignForm.h`, `GarmentWorkUi.h`, `PatternWorkspacePanel.h`, `OutfitWorkspacePanel.h`, `SimulationSession.h`, `main.cpp`.

Changed, Python: `design_request.py`, `garment_designer.py`, `langgraph_agent.py`, `tool_registry.py`, `llm_provider.py`, `tool_permissions.py`.

Commits: `b717508` (Phases 14 to 18, as covered by the Phase 18 regression), `629aa20` and later (this phase). Raw results: `D:\clo3d-p19\` (`logs\final1.txt`, `finalB*.txt`, `ofinal.txt`, `dart*.txt`, `cuff_*.txt`, `gc*.txt`, `e2e_*.txt`; `gemini`, `final`, `shots`).

## 7. Next steps, in order

1. Sleeves and cuffs that give way to a garment under them instead of being squeezed (3.4).
2. Measured values for a few real cloths, including shear and skin friction, and the grip of a real waistband. Then one real garment compared with its simulation. Without this no claim about realism is possible.
3. A curve instead of one stiffness per direction, once there are measurements that need it.
4. Slim cuts that take their ease from the body instead of a fixed share.
5. The assistant with a second model, on requests it has not seen.
