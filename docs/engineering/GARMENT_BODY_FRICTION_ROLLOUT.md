# Garment-by-Garment Body Friction Reference Rollout

Status on 2026-11-09. Enabled after regression: **school uniform** (earlier phase) and **grown-on T-shirt**. Every other garment keeps the legacy reference, because each showed at least one regression in its own motion tests. Nothing changed globally: `ClothSimSettings::bodyFrictionSubstepReference` defaults to `false`, and each garment builder sets it explicitly, with the reason in a comment.

## The defect

Body friction (`DeformableBodyCollider::project`) removes a fraction of a contact particle's tangential motion *relative to the body* over the substep. The body's motion is (contact point now − the same barycentric point on `queryPrev_`). `queryPrev_` should be the body at the start of the substep. Substeps 2-8 of a frame get that right. On substep 1, `update()` had already moved the query pose to the end of the new frame, and the first `setInterpolation()` copied that end pose into `queryPrev_`. So on substep 1 friction saw the body move *backwards* by (1 − 1/n) of the frame's motion, and dragged contact cloth against the motion.

`setSubstepFrictionReference(true)` uses `previous_` (the start-of-frame pose) as `queryPrev_` on the first substep after `update()`.

How the pieces fit:

- **Body pose:** start and end are both skinned vertex positions; substeps interpolate them linearly (vertex chord; the chord error is measured in `SCHOOL_UNIFORM_SPIN_ROOT_CAUSE.md`, at most 5 mm in Spin).
- **Contact-point velocity:** the same triangle and barycentric point on both poses. So translation, rotation and limb motion are all represented, at the vertices.
- **Same pose for geometry and friction:** collider geometry and the friction reference use the same interpolated pose. With triangle contacts on (school uniform), the pose is set in the contact detection hook, once per substep.

## Tests (`test_body_collision_contacts`, all through `DeformableBodyCollider::project`)

| Case | Legacy reference | Corrected |
|---|---|---|
| Body translates +30 mm over 3 frames, particle resting on top, friction 1 | particle −10.13 mm | +30.00 mm |
| Body rotates 12° about its axis, particle on the side | −0.91° | 11.39° |
| Limb swings 8° about a pivot at its end, particle near the far end | 7.34° | 7.94° |
| Body reverses (+10 mm, then −10 mm) | −1.22 mm, then −0.19 mm | +10.00 mm, then 0.00 mm |
| Substep timing within one +16 mm frame | first substep −13.99 mm | every substep +2.000 mm |
| Static body, particle at rest | drift 0 | drift 0 |
| Static body, particle sliding 16 mm, friction 0.5 | 8.42 mm kept | 8.42 mm kept (identical: real friction unchanged) |

## Garments using body friction

Every fabric preset sets a body friction of 0.1-0.3, so every garment is affected.

| Unit | Builder | Friction | Collider | Motion coverage |
|---|---|---|---|---|
| School uniform | `SchoolUniformGarments::build` | 0.3 | exterior hull | `test_school_uniform_motion_cloth`, `_rollup` (11 clips, Accurate + Interactive) |
| Grown-on T-shirt | `AvatarGarments::fittedTee` | 0.3 | overlap hull | `test_setin_tee_motion_cloth`, comparison block (11 clips, Accurate only) |
| Set-in T-shirt | `AvatarGarments::setInSleeveTee` | 0.3 | overlap hull | `test_setin_tee_motion_cloth` (11 clips, Accurate + Interactive) |
| Half-circle skirt | `AvatarGarments::circleSkirt` | 0.3 | overlap hull | `test_revised_skirt_motion_cloth` (11 clips, Accurate + Interactive) |
| A-line skirt | `AvatarGarments::skirt` | 0.3 | overlap hull | `test_revised_skirt_motion_cloth`, reference block (11 clips, Accurate only) |
| Jeans, shorts | `TrouserGarments::jeans` / `::shorts` | 0.1 (denim) | overlap hull | `test_jeans_motion_cloth`, `test_shorts_motion_cloth` (11, both modes) |
| Blouse | `BlouseGarments::blouse` | 0.25 | overlap hull | `test_blouse_motion_cloth` (11, both modes) |
| Saree outfit: saree blouse, petticoat, saree, dupatta/shawl | `SareeOutfit::build` (one simulation) | per material | overlap hull | `test_saree_nivi/kandyan_motion_cloth` (8 clips, both modes), `test_layered_outfit` |
| Saree blouse alone | `SareeBlouseGarments::build` | 0.2 | overlap hull | **no motion harness** (`test_saree_blouse` is static) |
| Petticoat alone | `PetticoatGarments::build` | 0.3 | overlap hull | **no motion harness** |
| Legacy shell | `GarmentSimulation::setupShell` | 0.3 (default) | full mesh | **no motion harness** for this flag |

`test_zdecn_motion_cloth` runs a historical reference configuration (`ClothSimSettings{}`), not a garment's settings, so it is not affected. Its results were identical before and after (11/11 rows unchanged), which confirms the flag was the only change. Static fits hold a still body (`snapToCurrent`, no interpolation), so the reference cannot affect them. `test_garment_fitting`, `test_trouser_garments`, `test_blouse_garment`, `test_saree_blouse`, `test_saree_outfit` and `test_draped_textiles` all passed with every candidate on.

## Rollout

**Method.**

- **Baseline:** the full CTest run on the identical source (2026-11-08, all flags off except the school uniform).
- **Candidate:** the flag turned on in every builder above that has a motion harness. Each motion test simulates its garments separately, so each garment's rows reflect only its own flag. The one exception is the saree outfit, which is one simulation and one unit.
- **Rule:** the flag is kept only if, in every mode the harness runs,
  1. no row that was within limits goes out of limits, and
  2. no row gets a new limit exceedance.

**Results**, rows within limits, baseline → candidate:

| Garment | Accurate | Interactive | Rows that got worse | Decision |
|---|---|---|---|---|
| School uniform | (validated 2026-11-08) | | | **enabled** |
| Grown-on T-shirt | 11 → 11 | not run by the harness | none (worst gap +0.39 mm; p95 Dance mandiya 14.6 → 17.1%) | **enabled** (Accurate evidence only) |
| Set-in T-shirt | 11 → 11 | 8 → 7 | Interactive Spin 28 → 44 particles penetrating (2.6%), Pop hits p95 14.7 → 21.6% | off |
| Half-circle skirt | 11 → 11 | 9 → 8 | Interactive Dance step p95 19.6 → 24.0%, depth 0 → 7.5 mm | off |
| A-line skirt | 7 → 8 (Spin better) | not run | Dance turn gap 3.4 → 16.7 mm (new exceedance); p95 worse on 3 failing clips (to 26-27%) | off |
| Jeans | 6 → 5 | 2 → 2 | Accurate Jump p95 19.5 → 20.2% | off |
| Shorts | 9 → 10 (Spin better) | 6 → 6 | Interactive Squat p95 19.7 → 20.1% | off |
| Blouse | 11 → 11 | 7 → 7 | Interactive Spin and Pop hits out (gap 12.8 → 15.8-16.1 mm); Walk and Toe stand in | off |
| Saree outfit (Nivi) | 4 → 3 | 2 → 2 | Dance turn p95 17.3 → 21.6%; Spin depth 14.7 → 21.3 mm, Mandiya p95 21.5 → 25.1% (beyond their waivers): 4 test failures | off |
| Saree outfit (Kandyan) | 4 → 5 (Spin better) | 2 → 2 | Jump blouse gap 1.4 → 16.2 mm: 1 test failure | off |
| Saree blouse, petticoat alone; legacy shell | | | untested (no motion harness) | off |

**Changes that were not regressions** are recorded so they are not lost. With the corrected reference, the saree's under-blouse crossings fell sharply: Nivi Spin 42 → 10, Kandyan Jump 53 → 6, Kandyan Spin 31 → 7. The shorts and the A-line skirt each gained a passing Spin.

**Reading these results.** Many of the regressions are small moves across a limit: jeans Jump 19.5 → 20.2%, shorts Squat 19.7 → 20.1%. Each comes from one deterministic run, and earlier phases showed that small changes move single clips' worst values a lot. These garments were tuned, and their waivers set, on the legacy reference. The defect is real for all of them (the unit tests do not depend on the garment). But switching it on changes their dynamics, and the rule above keeps it off until each garment is re-validated, with its waivers and settings reviewed, on the corrected reference. The shared implementation was not changed to make any garment pass.

## State

| Garment | `bodyFrictionSubstepReference` | Where |
|---|---|---|
| School uniform | true | `SchoolUniformGarments.h` (exterior collision) |
| Grown-on T-shirt | true | `AvatarGarments::fittedTee` |
| Set-in T-shirt, half-circle skirt, A-line skirt | false, explicit with reason | `AvatarGarments.h` |
| Jeans, shorts | false, explicit | `TrouserGarments::jeans` / `::shorts` |
| Blouse | false, explicit | `BlouseGarments.h` |
| Saree outfit | false, explicit | `SareeOutfit::build` |
| Saree blouse, petticoat alone; legacy shell; `ClothSimSettings{}` users | false (the default) | |

Final verification of this state: the full CTest run on the final source (`SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md`, `PROJECT_STATE.md`).

**Owner decision.** Changing the global default is not proposed. It would need the regressions above resolved one garment at a time.
