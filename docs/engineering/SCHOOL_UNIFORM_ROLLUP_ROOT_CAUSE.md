# School Uniform Bodice Roll-Up: Root Cause

> **Update, later on 2026-11-08: the arm-side rule below is superseded.** It is no longer the default; it remains available as `SchoolUniformConfig::Collision::ArmSideRule`. The default is now the exterior collision (`SCHOOL_UNIFORM_UNIFIED_COLLISION_DESIGN.md`): a winding-number exterior hull with side-keeping projection (`ArmSideRule` mode 4). The mechanism found here still stands. The default keeps Mandiya's waist rise at 34.4 mm **without** leaving cloth in the arm: reference depth 2.9 mm, against 45.7 mm for the rule below. Two findings below were incomplete:
> - The rule's "33-39 mm" depth was itself under-reported by the old hull. By the winding-number reference it was 44-52 mm on every clip.
> - Spin was not twist from physics. It was a friction-reference defect (`SCHOOL_UNIFORM_SPIN_ROOT_CAUSE.md`), and with it fixed Spin's rise is 43.0 mm.
>
> The text below is the record of the earlier investigation, unchanged.

Status on 2026-11-08 (first investigation). This investigates the bodice roll-up in ZD_ECN Dance mandiya (Accurate): the waist seam rose 224.2 mm and the tie crossed the frock with 21 of 42 particles.

**The cause is in collision projection, not the garment.** Where the arm sinks into the torso, cloth on the trunk is pushed out to the far side of the arm. It then drapes over the arm, and the arm lifts it like a lever. A local projection rule fixes Dance mandiya (rise 38.4 mm, crossing 2 of 42). It does not fix Spin, which has a different cause, and it raises penetration depth to 33-39 mm on 9 clips. See "What the fix costs".

Code: `DeformableBodyCollider::ArmSideRule` (`cpp/scene/DeformableBodyCollider.h`), `ClothSimSettings::armSide*` (`cpp/fitting/GarmentSimulation.h`), and the trunk flags in `SchoolUniformGarments::build` (`cpp/fitting/SchoolUniformGarments.h`). Regression test: `test_school_uniform_rollup`. Unit test: `test_arm_side_rule`.

## Mechanism

The collider projects each particle to the nearest point of an overlap-aware hull. Arm and torso triangles that lie inside the other part are culled, so in the armpit and along the side of the trunk the hull is the union of the two.

1. In Dance mandiya the arms come down against the sides of the trunk, and the upper arm sinks into the torso volume.
2. A trunk cloth particle that the arm now covers is inside the hull. Its nearest hull surface is often the *outer* face of the arm, not the torso under it. The projection moves the particle there.
3. The cloth is then hanging over the arm. When the arm rises, the hull pushes that cloth up with it. The skirt is gathered into the waist seam, so the whole bodice goes up too.
4. This repeats over several swings until the waist seam is at the chest and the tie is trapped inside the bodice.

Measured in the diagnostic, Accurate Dance mandiya, rule off and on:

| | Rule off | Rule on |
|---|---|---|
| Worst waist rise | 224.2 mm at 3.60 s | 38.5 mm at 0.13 s (the fit settle) |
| Skirt particles on the far side of an arm, worst frame | 166 | 5 |
| Bodice particles on the far side of an arm, worst frame | 105 | 65 |
| Largest lift of cloth by the upper arm in one frame | 43.8 mm | 5.2 mm |
| Largest lift by the torso | 43.4 mm | 11.5 mm |
| Bodice yaw at the worst rise | 9.1° | 1.9° |

The yaw is small: this is not twist.

## How it was found

One variable was changed at a time, through `diagnostic_school_uniform_motion` (Accurate, same binary, same fit). All of these runs are of Dance mandiya.

| Change | Worst rise mm | What it shows |
|---|---|---|
| None (baseline, run 3 times) | 224.2, 224.2, 224.2 | Deterministic |
| Tie removed | 227.3 | The tie does not cause it |
| Placket open (button-only) | 220.3 | The placket does not cause it |
| Waist seam cut | 225.7 | The bodice still rises; with the seam cut, the skirt no longer restrains it |
| Armscye seams cut | 225.5 | Not the sleeves pulling the bodice |
| Body friction 0 | 253.1 | Not friction drag |
| No overlap culling | 220.8 | The overlap hull does not cause it alone |
| Hands excluded from collision | 218.0 | Not the hands |
| Forearms excluded | 243.0 | Not the forearms |
| Upper arms excluded | 310.0 | Removing the arm entirely is worse: cloth falls through the arm |
| Arms excluded | 346.5 | Same |
| Legs or thighs excluded | 250.1, 249.7 | Not the legs. Depth 186-322 mm, so these runs are not otherwise valid |

Excluding body parts could not isolate it. Each exclusion removes a support as well as a lifter. Per-frame dumps showed the cloth on the far side of the arm, and the lift columns showed the upper arm doing the lifting. That led to the rule below. These runs confirm it:

| Rule variant | Worst rise mm |
|---|---|
| Arm pushes trunk particles only from faces that face the torso, bodice and skirt (mode 1) | 189.6 |
| Trunk particles never pushed by the arm, bodice only (mode 2) | 217.4 |
| Mode 2, skirt only | 41.8 |
| Mode 2, bodice and skirt | 50.3 |
| Mode 2, bodice below armpit − 4 cm plus skirt | 38.5 |
| Same, below armpit − 8 cm | 38.5 |
| Same, below armpit − 12 cm | 41.8 |
| Mode 2 with facing −0.3 / −0.6 / −0.9 | 38.5 / 38.5 / 103.6 |
| Mode 3 (walk back along the arm) | 38.5, but stretch p95 16.6% against 11.2% and peak speed 36.2 against 22.4 m/s |

The skirt is the main lifter: the skirt-only rule gives 41.8 mm, and the bodice-only rule changes almost nothing. The bodice-only result and the cut-waist result are consistent with the gathered skirt dragging the bodice up through the waist seam. That last step is an inference from these runs, not a separate measurement.

## The fix

`ArmSideRule`, mode 2, used only by the school uniform (`SchoolUniformConfig::armSideRule = true`):

- **Trunk particles** are flagged per garment. For this frock: the skirt, plus the bodice more than 4 cm below the armpit. The armpit is the highest flat y of the front side seam. Sleeves, collar, tie and the upper bodice are not flagged.
- For a trunk particle, the torso surface comes from a tree built without arm triangles. The arm can push it only from a face whose normal faces the torso (facing above −0.6). It never pushes it more than 30 mm. The torso projection runs last.
- Everything else, including all other garments, projects exactly as before. `test_arm_side_rule` checks that an unflagged particle and a collider without overlap parts give identical results.

**Not changed:** the XPBD equations, defaults and iterations, the fixed-point scale, the GPU solver, the tie length, the closed placket, the 2% crossing limit and the 10% ceiling. Nothing is pinned or frozen. No particle is hidden from any metric.

The 30 mm push limit was added after the first version (no limit) gave Jump a 51 mm seam gap. 12 mm brought the Mandiya roll-up back (140.4 mm). 20 mm and 30 mm both fixed it; 30 mm gave the lower Jump rise (78.6 against 94.0 mm).

## Results, Accurate

| Clip | Worst rise before | After | Crossing before | After |
|---|---|---|---|---|
| Dance mandiya | 224.2 | **38.4** | 21 (50%) | **2 (4.8%)** |
| Spin | 108.6 | **131.6** (worse) | 5 | **6** (14.3%, over the ceiling) |
| Jump | 81.6 | 78.6 | 6 | 1 |
| Dance step | 76.5 | 71.3 | 1 | 1 |
| Dance turn | 57.8 | 58.3 | 2 | 2 |
| Others | 38.2-42.6 | 38.2-41.2 | 0-2 | 0-2 |

Full tables: `SCHOOL_UNIFORM_MOTION_VALIDATION.md`.

## Spin: a different cause, not fixed

Spin's rise comes with the bodice turning about the body: bodice yaw is 114° at the worst rise without the rule and 142° with it. The torso spins, and the cloth winds around it and shortens upward. Removing the tie (118.7 mm) or cutting the waist (149.4 mm) does not help. The rule makes Spin worse (108.6 to 131.6 mm). Why it does is not established. The captures show a wound bodice ([t = 2.00 s](images/school_uniform_motion_review/spin_a323_t2.00.png)).

**There is no fix for Spin.** `test_school_uniform_rollup` reports it as a failure and does not skip it.

## What the fix costs

**Penetration depth went from 5-8 mm to 33-39 mm on 9 of 11 Accurate clips.** This is now the main reason `test_school_uniform_motion_cloth` fails. The diagnostic splits the depth by the body part the particle is inside:

| Accurate, worst frame | Rule off | Rule on |
|---|---|---|
| Inside an arm | 4.9-7.9 mm | 33.4-38.6 mm (7.9 and 4.2 in Dance step and turn) |
| Inside anything else | 5.1-8.0 mm | 3.7-7.6 mm |

These are trunk particles the rule no longer lets the arm push. They sit on the torso, inside the sunk arm, up to the 30 mm push limit plus the collision distance. On the torso the cloth is in the right place: the arm and torso volumes overlap there, and the cloth is between them. But the metric counts depth against the whole hull, and it is right to count it. The arm visibly passes through the cloth at the side. Nothing was excluded from the metric to make this pass.

Also worse with the rule:

- **Interactive Jump crossing went from 5 to 19 of 42 (45.2%).** Interactive is reported, not gated, and this was not investigated.
- Accurate Dance mandiya seam gap went from 1.26 to 5.50 mm, and its penetrating count from 14 to 29.
- Pose point arm-skirt frames went from 8 to 44 (`SCHOOL_UNIFORM_ARM_SKIRT_COLLISION.md`).

## Open questions

1. Whether a rule that projects trunk cloth to the torso *and* moves it out of the arm sideways, rather than leaving it inside, would keep the roll-up fixed without the depth. Not tried.
2. Why the rule makes Spin worse.
3. Whether other garments show the same capture. The blouse, saree and tees use the same collider. They were not examined, and the rule is off for them.
4. The roughly 38 mm rise in calm clips at 0.13 s is the fit settling on the first frame. It is the same with the rule on and off, and it was not investigated further.
