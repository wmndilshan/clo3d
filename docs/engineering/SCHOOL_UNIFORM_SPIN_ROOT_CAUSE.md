# School Uniform: Spin Winding Root Cause

Status on 2026-11-08. In ZD_ECN Spin (Accurate), the bodice wound around the torso and the skirt was pulled up: waist rise 108.6 mm with the legacy collider, 131.6 mm with the arm-side rule, and a bodice yaw about the torso of 114-170°. It is a different failure from the Dance mandiya roll-up (`SCHOOL_UNIFORM_ROLLUP_ROOT_CAUSE.md`), and it has a different cause.

**Cause: the friction reference was wrong on the first substep of every frame.** Body friction removes part of a contact particle's tangential motion *relative to the body* over the substep. The body's motion was taken as (body now − `queryPrev_`). `update()` leaves the collider's query pose at the *end* of the new frame, and the first `setInterpolation()` then copied that end pose into `queryPrev_`. So on substep 1 of each frame, friction saw the body move *backwards* by 7/8 of the frame's motion, and dragged every contact particle against the motion. In a spin this drag is tangential, so the cloth lags the torso by a little every frame and winds up.

**Fix:** `DeformableBodyCollider::setSubstepFrictionReference(true)`. On the first substep after `update()`, `queryPrev_` is the start-of-frame pose (`previous_`). It is opt-in (`ClothSimSettings::bodyFrictionSubstepReference`) and enabled for the school uniform. Every other garment keeps the legacy reference: see "Other garments".

## Evidence

Controlled runs, Accurate Spin, one variable at a time, deterministic (repeat runs are bitwise identical):

| Collider | Friction | Friction reference | Waist rise | Bodice yaw (max) |
|---|---|---|---|---|
| Legacy | 0.3 | legacy | 108.6 mm | 170° (114° at the worst rise) |
| Legacy | 0.3 | **substep** | **42.3 mm** | see final validation |
| Arm-side rule | 0.3 | legacy | 131.6 mm | 143° |
| Exterior + mode 4 | 0.3 | legacy | 116.0-127.8 mm | |
| Exterior + mode 4 | **0.0** | legacy | **49.7 mm** | |
| Exterior + mode 4 | 0.6 | legacy | 88.9 mm | |
| Exterior + mode 4 | 0.3 | **substep** | **35.0 mm** | 16° |

- **The fix alone removes the winding on the legacy collider** (108.6 → 42.3 mm). Collision geometry is not the cause.
- **Friction is necessary for the failure, and non-monotonic.** No friction, no winding (49.7 mm). With the legacy reference, more friction (0.6) also removes more of the *forward* relative motion in the 7 later substeps of each frame, which partly offsets the backward drag of the first (88.9 against 116-128 mm). That pattern fits a reference error. It does not fit a physical friction effect, which would grow with friction.
- **Unit test** (`test_body_collision_contacts`, friction reference): a particle resting on a body that moves +30 mm over 3 frames, friction 1.0. Legacy reference: the particle ends at **−10.1 mm**, moving against the body. Substep reference: **+30.0 mm**, with the body.

## Hypotheses ruled out

| Hypothesis | Test | Result |
|---|---|---|
| The tie winds the bodice | No tie | 118.7 mm: still winds |
| The skirt drags the bodice | Waist seam cut | 149.4 mm: still winds |
| Arm capture (the Mandiya mechanism) | Arm-side rule; exterior + mode 4 | 131.6 / 116-128 mm: no help |
| Linear interpolation of a rotating collider | Skinned pose at the half frame vs the collider's midpoint | Spin: max 5.2 mm, p99 1.7 mm, median 0.07 mm. Too small |
| Cloth inertia, the physical effect | Friction 0 | No winding without friction: not inertia alone |

The interpolation measurement (`diagnostic_body_collision_geometry --interp-error`) shows large chords in other clips: Dance step max 108 mm and Pose point 64 mm, against medians of 0.1 and 0.001 mm. These are discontinuities in the clips, single frames where the pose jumps, not rotation. They are recorded as a clip-data limitation; nothing was changed.

## Not done

The brief listed a character-local simulation frame and rotational inertia scaling as experiments. Neither was implemented: with the reference fixed, Spin is within the guard and the bodice no longer winds, so there was no remaining effect to attribute to them. Scaling inertia would also change the physics of every turning clip. If a residual lag is found later, these are the next experiments.

## Other garments

The legacy reference is a defect for every garment that has body friction in motion. It was **not** changed for them, because the brief requires other garments to keep their behaviour unless they opt in, and their tests and waivers were tuned on it. It should be switched on for each garment after its own regression run (`PROJECT_STATE.md`, next work).

## A second defect found on the way

Exterior + mode 4 with the legacy reference went **non-finite** in Spin: the 42 tie-blade particles, from t = 2.567 s. Traced phase by phase (temporary instrumentation, since removed), the NaN appeared in the tie-frock layer pass of `ClothTriangleCollision`. `closestOnTriangle` divides by the triangle's area, so a collapsed (zero-area) frock triangle gave NaN barycentrics. Every "closer than best" test then accepted the NaN candidate, because NaN compares false, and wrote it into both the position and the start position. Fixed in the shared helper: a zero-area triangle returns its nearest corner, and the candidate loops reject non-finite distances. For any valid triangle the results are unchanged. The same run is finite after the fix. Collapsed frock triangles still occur, at most 2-9 per frame in the runs measured.
