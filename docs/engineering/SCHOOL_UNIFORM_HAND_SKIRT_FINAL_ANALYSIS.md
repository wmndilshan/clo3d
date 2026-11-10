# School Uniform: Hand–Skirt Contacts, Final Analysis

Status on 2026-11-10. This document follows [SCHOOL_UNIFORM_HAND_SKIRT_CONTACT_FEASIBILITY.md](SCHOOL_UNIFORM_HAND_SKIRT_CONTACT_FEASIBILITY.md). The feasibility measurement, the selective-response experiment and their tables are not repeated here.

## Decision

**Hand contacts stay off** (`SchoolUniformConfig::handContacts = false`). No new hand-contact implementation was added in this phase.

The feasibility-filtered response (`minBodyClearance` 6 mm, one pass) is the best variant measured, and it does work in calm clips: Walk 69 → 1 frames, Pop hits 55 → 0, Squat 55 → 7. But as a garment setting it fails other limits:

- the seam gap goes over the 15 mm limit in Dance mandiya (15.72 mm), Moonwalk (15.85 mm) and Spin (15.69 mm);
- Spin goes over the 10% tie ceiling;
- the step time is about 3×.

Robust means within every limit in every clip. No variant measured meets that, so it is not enabled.

What would be needed:

- a contact that yields to the seams, for example one solved inside the constraint iterations with a compliance instead of a post-step correction;
- a cheaper candidate search: one cloth hash per substep, contacts kept across substeps, and candidates restricted to hand vertices near the skirt's bounding box.

None of these is implemented.

## Final configuration: measured hand/arm–skirt intersections

These come from the full CTest run in `build-school-uniform-final` (`test_school_uniform_motion_cloth`, `METRIC arm_cloth`): exact arm × skirt triangle intersections, with contacts off. They are reported, not gated, and not hidden.

| Clip | Accurate: frames with an intersection | Depth (mm) | Interactive: frames | Depth (mm) |
|---|---|---|---|---|
| Walk | 74 / 292 | 0.0 | 77 / 292 | 0.0 |
| Jump | 2 / 231 | 0.0 | 1 / 231 | 0.0 |
| Squat | 52 / 255 | 0.9 | 55 / 255 | 0.3 |
| Spin | 84 / 231 | 3.7 | 105 / 231 | 3.6 |
| Dance step | 38 / 292 | 0.0 | 43 / 292 | 0.0 |
| Dance mandiya | 82 / 292 | 0.5 | 122 / 292 | 0.0 |
| Dance turn | 7 / 262 | 0.0 | 9 / 262 | 0.0 |
| Moonwalk | 162 / 292 | 7.3 | 155 / 292 | 7.7 |
| Pop hits | 6 / 292 | 0.0 | 1 / 292 | 0.0 |
| Pose point | 10 / 231 | 0.0 | 1 / 231 | 0.0 |
| Toe stand | 28 / 231 | 0.0 | 11 / 231 | 0.0 |

The counts moved against the earlier phase because the cloth trajectory changed slightly, mainly from the knot follower contact (`SCHOOL_UNIFORM_FINAL_TIE_RELIABILITY.md`):

- Pop hits went from 55 to 6 frames.
- Dance turn went from 52 to 7.
- Moonwalk went from 177 to 162.

No hand-specific change caused these drops. They should not be read as a fix.

Where a configuration is infeasible, it is still documented, not forced. The earlier measurement found 76 frames with the hand inside the thigh (Dance mandiya, down to −85.7 mm; Moonwalk) and 176 pinch frames.

## Limits and other garments

- **Seam gap**, with hand contacts off: at most 2.76 mm in Accurate (Moonwalk). It was 9.51 mm before this phase, and the limit is 15 mm.
- **Step time**, Accurate: 410–466 ms; Interactive: 200–224 ms. Both measured in the CTest run, which ran 57 tests in sequence.
- **Friction rollout, unchanged:** the school uniform and the grown-on tee have friction on; every other garment has it off (`GARMENT_BODY_FRICTION_ROLLOUT.md`).
