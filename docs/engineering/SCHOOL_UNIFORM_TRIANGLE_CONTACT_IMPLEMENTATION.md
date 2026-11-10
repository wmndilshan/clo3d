# School Uniform: Triangle-Level Body/Cloth Contacts

> **Update 2026-11-09.** Hand contacts got a feasibility filter: only hand vertices with at least 6 mm clearance to the rest of the body. That clears Walk, Pop hits and Squat, but Mandiya, Moonwalk and Spin go over the 15 mm seam-gap limit at about 3× the step time, so hand contacts stay off. The kinematic tie knot now takes part in the head/neck group. Details: `SCHOOL_UNIFORM_HAND_SKIRT_CONTACT_FEASIBILITY.md`, `SCHOOL_UNIFORM_TIE_REMAINING_FAILURES.md`.

Status on 2026-11-08. Particle projection keeps cloth *particles* out of the body. A body feature narrower than the particle spacing, such as a finger or the edge of a hand, can pass through a cloth triangle between its particles, and the chin can cut the tie. `test_arm_cloth_intersection` already showed this: 52 intersecting pairs with vertex penetration 0. This is the response that resolves such crossings.

Code: `cpp/fitting/BodyClothTriangleContact.h`; wiring in `GarmentSimulation` (`ClothSimSettings::bodyTriangleGroups`); garment groups in `SchoolUniformGarments::build`. Tests: `test_body_collision_contacts`.

**In production for the school uniform:** the head and neck against the tie, which is on. The forearms and hands against the skirt and lower bodice are implemented and tested but **off**. In motion they cost 3-4× the step time and opened seams by up to 38 mm, and in Dance mandiya they made arm-skirt contact worse, because there the hand is sunk 80 mm into the thigh (below).

## Contacts

Kinematic body, cloth corrected through its inverse masses. For a contact with cloth point p = sum b_k x_k, normal n and violation C:

dx_k = b_k w_k / sum(b_j² w_j) · C · n

| Primitive | Normal | Signed distance | Used when |
|---|---|---|---|
| Body vertex q vs cloth face | Face normal, turned to the outside of the body at q (sign of n_face · n_q) | Of q's orthogonal projection onto the face, inside the triangle | \|n_q · n_face\| >= 0.5 |
| Body edge vs cloth edge | Perpendicular to both edges, turned to the body's outside (averaged edge normal) | Between the interior closest points | Interior closest points; not parallel; \|n · n_edge\| >= 0.5 |

Cloth vertex vs body face is the existing particle projection, and body triangles are never moved.

**Depth window.** A violation deeper than `maxDepth` (8 mm) plus the clearance (3 mm) is not this pass's. From the back of a hand, the skirt behind the palm appears about 22 mm "inside", and it must not be pulled through the hand. Deeper crossings stay and are reported.

**Adjacent contacts.** Of all contacts in a pass, each particle takes only its largest correction, not the sum or the average. Sums overcorrect. Averages were measured to fall behind a finger moving 6 mm per substep, because the many small contacts of its sides diluted the tip's.

**Predictive, inside the iterations.** After prediction, the substep's body pose is set and candidate pairs within 5 mm of contact are found. They are re-solved after every constraint iteration (the solver's existing contact hooks), and a full solve with up to 4 passes ends the substep. Measured through `XPBDClothSolver`: with only the end-of-substep solve, stretch pulled the cloth back through a 3 mm/substep finger on every substep, and after 8 substeps the crossing was beyond the window (36 pairs). Re-solved in the iterations: 0 pairs.

**Continuous detection** was evaluated and not implemented as a separate sweep. Predictive candidates plus the depth window cover motion up to about the window per substep: a hand at 3 m/s moves 6 mm per Accurate substep. Faster motion, or an already-crossed state, is not recovered.

## Tests (`test_body_collision_contacts`, all pass)

| Case | Result |
|---|---|
| Finger through a cloth sheet between particles, no pass | 35 intersecting pairs |
| Finger rising through the sheet, 3 mm/substep, real XPBD solver | 0 pairs every frame |
| Same, 6 mm/substep | 0 pairs |
| Same run repeated | Bitwise identical |
| Near miss: tip 5 mm below the cloth | No contact, nothing moves |
| Touching: tip 1 mm below (inside the 3 mm clearance) | Pushed 2.4 mm at most; 0 pairs |
| One vertex, one triangle, b = (0.06, 0.46, 0.48) | Corners move C·b_k/Σb²; triangle point moves exactly 2.0000 mm |
| Rod rising into a cloth edge, no vertex facing the cloth | 73 edge-edge contacts, 0 pairs |
| Back of a hand, cloth 2 mm off the palm | Stays on the palm side, 0 pairs |
| Invalid start: finger already 20 mm through | Not lifted over the tip (highest cloth 1.2 mm against a 20 mm tip); 35 → 32 pairs remain: **not recovered** |
| A wide body pressing on many vertices of one triangle | 138 contacts, largest particle move 2.08 mm |

## Hands and fingers against the skirt (off)

Accurate, exterior collision. "Skirt frames" = frames with any arm-skirt triangle intersection (`ArmClothIntersector`).

| Configuration | Walk | Squat | Spin | Dance mandiya | Step time |
|---|---|---|---|---|---|
| No hand contacts | 89 frames, gap 1.65 mm | 68, 1.47 mm | 120, 1.84 mm | 109, 1.76 mm | 540-600 ms |
| Whole arm vs all cloth | 2, gap 18.3 mm | 38, 19.6 mm | 80, 54.9 mm | 124, 77.6 mm | 2,700-2,900 ms |
| Forearm + hand vs trunk cloth | **0**, 5.4 mm | 39, 9.3 mm | 69, 26.5 mm | 102, 52.2 mm | 1,390-1,640 ms |
| Same, 2 mm step cap | 6, 5.2 mm | not run | 75, 15.0 mm | **205**, 38.4 mm | 1,720-2,100 ms |
| Same, 1 mm step cap | not run | not run | 97, 13.7 mm | **258**, 16.3 mm | 2,050-2,220 ms |

- Walk is fixed by it: 89 → 0 frames.
- **Dance mandiya gets worse with the cap.** At frame 44 its hand is sunk 80 mm into the thigh (`SCHOOL_UNIFORM_UNIFIED_COLLISION_DESIGN.md`, section 1). The skirt there has no valid place, and the hand contact and the thigh's projection push it in opposite directions. The seam gaps open at 0.60-0.73 s, the same moment.
- The whole arm against all cloth includes the sleeves wrapped around the upper arm, which are handled by projection anyway. That variant gave millions of contacts.

So this group stays off (`SchoolUniformConfig::handContacts = false`, desktop "Hand / skirt triangle contacts", diagnostic `--tri-contacts 1`). **Hands and fingers still pass into the skirt** in the default configuration. Final counts are in `SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md`.

What would be needed: resolving the body's own self-intersection (hand into thigh) before cloth contact, and a cheaper candidate search than a hash rebuilt every pass.

## Head and neck against the tie (on)

See `SCHOOL_UNIFORM_TIE_HEAD_COLLISION.md`. The same pass with the head and neck segments against the tie's triangles. It removes the blade-through-face intersections in Jump (4 → 0 pairs) at about 4% step time.
