# School Uniform Implementation Report

A Sri Lankan-*style* white school frock with a gathered skirt and a separate tie, built through the real pattern, sewing, fitting, XPBD and rendering pipeline. It is not an official specification: school uniforms differ, and colours and the tie are configuration.

## Current status (2026-11-10, fifth phase)

**Tie reliability improved; hand/skirt issue remains.** Details: `SCHOOL_UNIFORM_RELIABILITY_FINAL.md`, `GARMENT_LIBRARY_VALIDATION.md`.

- **Full CTest** in a clean build: 59/59 passed.
- **Accurate:** all 11 clips strict, with **no tie waivers**.
  - Crossings are now confirmed by the frock's generalized winding number. The Spin open-hem event and the Mandiya inward-pleat events were not crossings.
  - Jump's genuine 1.3 mm crossing is removed by a garment-scoped detect margin of 1.0.
- **Still open:**
  - the standard tie rises over the face in Jump (13/231 frames). The optional `tieClip` (off by default) removes it but has 1/42 crossings in Squat;
  - hands pass into the skirt; hand contacts are off;
  - Interactive Pose point: one frame with an 18.4 mm sleeve seam gap, a regression from the margin change, reported.

## Status after the fourth phase (historical, 2026-11-10)

**Tie reliability improved; hand/skirt issue remains.** In a clean build (`build-school-uniform-final`), full CTest passes 57 of 57 (`-E test_backend_client_live_server`). The desktop smoke test passes. Details: `SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md` (fourth phase), `SCHOOL_UNIFORM_FINAL_TIE_RELIABILITY.md`.

- **Tie, Accurate:**
  - 8 of 11 clips meet the 2% crossing limit strictly.
  - Jump (1 of 42), Spin (1) and Dance mandiya (2) exceed it. They are within only under their unchanged 10% ceiling, so they are **not** strict passes.
  - Jump and Mandiya are genuine one-frame crossings, 1.3 and 3.6 mm deep. Spin's is a parity artifact at the open hem, still counted.
  - Knot × neck and blade × face are 0 in all 11 clips.
- **Tie, Interactive:** 0 crossings and 0 knot × neck in all 11 clips. Interactive Spin was 5 crossings and 11 pairs.
- **Crossing measurement corrected:** most of the earlier "real" crossings were the tie beside the garment, not behind it. A crossing must now also be covered by the frock, and a controlled unit test covers the change. The waiver list was narrowed from 10 clips to 3.
- **Knot follower contact:** no longer capped per application (re-placed every substep anyway). This removed Interactive Spin's knot × neck.
- **Hands still pass into the skirt:** 2–162 frames per Accurate clip. Hand contacts stay off; no variant measured is within every limit (`SCHOOL_UNIFORM_HAND_SKIRT_FINAL_ANALYSIS.md`).
- **Jump:** the blade swings up to 164.6° in front of the collar, with no head intersection. This is a visual limitation.
- **General limits:** within on all 22 runs. Seam gap at most 2.76 mm in Accurate (was 9.51 mm). Accurate step time 410–466 ms.

## Status after the third phase (historical, 2026-11-09)

**Improved but not motion-ready.** `test_school_uniform_motion_cloth` **passes** (22 runs, 0 failures) and `test_school_uniform_rollup` passes, on the final source (`SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md`). It is not motion-ready because:

- hands still pass into the skirt (1-177 frames per Accurate clip; 76 frames with the hand sunk in the thigh are an avatar/motion-data problem);
- the tie crossing limit (2%) is met on 9 of 11 Accurate clips only: Jump 2.4% and Spin 7.1% are real crossings within their unchanged waivers;
- Interactive Spin shows a 5-particle crossing and 11 knot × neck pairs (reported, not gated);
- the tie still flies up in front of the face in Jump;
- an Accurate step takes 470-680 ms.

What changed in this phase:

- **The Toe stand failure was a classifier false positive.** All 7 events had the tie in front of the frock. Crossings are now confirmed by layer parity, and the classifier's count is still printed (`SCHOOL_UNIFORM_TIE_REMAINING_FAILURES.md`).
- **Knot × neck: 8-26 pairs → 0** in all 11 Accurate clips. The kinematic knot takes part in body contact. Now gated, with blade × face.
- **Spin's real tie crossings fell 5 → 3**: tie/frock layer contacts are solved in the iterations.
- **Hand contacts: feasibility measured** (65% of intersection frames have room for the cloth). They stay off: 3× the cost and seam gaps over 15 mm in 3 clips (`SCHOOL_UNIFORM_HAND_SKIRT_CONTACT_FEASIBILITY.md`).
- **Friction reference rolled out per garment:** the grown-on tee is enabled; every other garment regressed and stays off (`GARMENT_BODY_FRICTION_ROLLOUT.md`).

## Status after the second phase (historical, 2026-11-08)

**Improved but not motion-ready.** The collision architecture was replaced, and Spin's winding was found and fixed. `test_school_uniform_motion_cloth` now fails on **1 of 22 runs**: Accurate Toe stand, 1 tie particle crossing of 42, not waived. It failed on 9 before. `test_school_uniform_rollup` passes. Full CTest: 56 of 57 passed.

| Area | Before this phase | Now |
|---|---|---|
| Body collision | Legacy overlap hull + arm-side workaround (mode 2, 30 mm push limit) | Winding-number exterior hull + side-keeping projection (mode 4). The old modes are kept for comparison |
| Cloth inside the body (reference, Accurate) | 36-52 mm on every clip, in both modes | at most 8.8 mm |
| Mandiya roll-up | 224 mm (legacy) / 38.5 mm with 45.7 mm of cloth in the arm | 34.4 mm, 2.9 mm inside |
| Spin | 108.6-131.6 mm, bodice wound 143-170° | 43.0 mm, yaw at most 26-27°. **Cause: friction reference error** |
| Seam gaps | Moonwalk 18.1 mm (legacy) | at most 2.2 mm Accurate, 2.15 mm Interactive |
| Tie | Blade through the face in Jump (arm-side mode) | No blade-face intersection; knot × neck remains |
| Hands in skirt | 211/292 frames in Walk (arm-side) | 89/292; triangle response built, off |
| Tie crossing | Within the ceiling on 10 clips | Within the ceiling on all waived clips; **Toe stand 2.4%, unwaived, fails** |
| Step time, Accurate | 380-480 ms | 504-603 ms |

Documents for this phase:

- `SCHOOL_UNIFORM_COLLISION_BASELINE.md`
- `SCHOOL_UNIFORM_UNIFIED_COLLISION_DESIGN.md`
- `SCHOOL_UNIFORM_TRIANGLE_CONTACT_IMPLEMENTATION.md`
- `SCHOOL_UNIFORM_SPIN_ROOT_CAUSE.md`
- `SCHOOL_UNIFORM_TIE_HEAD_COLLISION.md`
- `SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md`

**Shared code changed** (opt-in, other garments unaffected unless they ask):

- `DeformableBodyCollider`: exterior hull, winding number, mode 4, substep friction reference, region prefilter, accessors.
- `GarmentSimulation`: settings and contact hooks.
- `BodyColliderSetup`: passes regions.
- **`ClothTriangleCollision`: NaN fix for collapsed triangles. This changes behaviour only where the result was NaN before.**

The blouse, saree, tee, skirt, jeans and shorts tests all pass in the full run.

**Known defect left in other garments:** the legacy friction reference (`SCHOOL_UNIFORM_SPIN_ROOT_CAUSE.md`). It should be enabled per garment after each one's regression run.

## Status after the first phase (historical, earlier on 2026-11-08)

**Improved but not motion-ready.** The bodice roll-up in Dance mandiya has a found cause and a fix. But `test_school_uniform_motion_cloth` now fails on 9 of 11 clips, because of a cost of that fix. Spin still rolls up, from a different cause.

| Area | State |
|---|---|
| Pattern | Works. 12 panels, 22 seams, gathering exact at every tested ratio |
| Fit at rest | Good. Gap 0.044 mm, p95 7.95%, 0 of 3,796 inside the body |
| White rendering | No clipping. Fold contrast and weave are faint |
| Tie at rest | Good. No crossings, knot held, blade free |
| Bodice roll-up | **Fixed in Dance mandiya** (waist rise 224.2 to 38.4 mm). **Not fixed in Spin** (131.6 mm, from twist) |
| Tie in motion | Worst Accurate crossing 6 of 42 (Spin), was 21 (Mandiya). Over the 2% limit on 10 of 11 clips, under the waiver, and Spin over the 10% ceiling. **Tie flies over the face in Jump** |
| General limits in motion | **Penetration depth 33-39 mm on 9 Accurate clips**, against 15 mm. Moonwalk's waist gap is fixed (17.76 to 0.35 mm) |
| Arms in the skirt | Now measured. Fewer frames in 7 clips, more in 4. Hands still pass into the skirt |

Details: `SCHOOL_UNIFORM_ROLLUP_ROOT_CAUSE.md`, `SCHOOL_UNIFORM_ARM_SKIRT_COLLISION.md`, `SCHOOL_UNIFORM_MOTION_VALIDATION.md`.

## Decision for the owner

**The arm-side rule trades the roll-up for depth.** With the rule on (the default), the bodice stays at the waist in Dance mandiya. In 9 clips, though, trunk cloth stays inside the arm where the arm sinks into the torso, up to about 39 mm deep. With it off (`SchoolUniformConfig::armSideRule = false`, desktop checkbox, or `--no-arm-side`), depth is within limits, the bodice rolls to the neck in Mandiya and Moonwalk's waist seam opens 17.76 mm. I kept it on, because the roll-up is the worse defect to look at, and the depth is real and is reported, not hidden. Neither setting is motion-ready.

The placket stays closed below the top button (`closedPlacket = true`), as before.

## Tests

Full CTest on the final source, 2026-11-08, `-E test_backend_client_live_server`, `-j 3`: **54 of 56 passed, 2 failed**, in 5,793 s.

| Test | Result |
|---|---|
| `test_school_uniform_pattern`, `_fitting`, `_tie`, `_rendering` | Pass |
| `test_arm_cloth_intersection` (new) | Pass |
| `test_arm_side_rule` (new) | Pass |
| `test_school_uniform_motion_cloth` | **Fail: 9 clips over the depth limit, and Spin over the crossing ceiling** |
| `test_school_uniform_rollup` (new) | **Fail: Spin 131.6 mm over the 100 mm guard.** The control (rule off) still rolls up, 224.2 mm. Mandiya 38.4 mm, Jump 78.6 mm. The repeat is bitwise identical |
| The other 48 tests, including all saree, blouse, tee, skirt, jeans, shorts, GPU and desktop tests | Pass |

Both failures exit with `0xc0000409`, which is how a failed `CLO3D_CHECK` aborts on this toolchain. `test_backend_client_live_server` needs a live server and was excluded, as in earlier runs. No Python was changed, so the Python tests were not run.

## What was built

- `cpp/pattern/SchoolUniformPatternGenerator.h`: the pattern.
- `cpp/fitting/SchoolUniformGarments.h`: sizing, arrangement, sewing, materials, tie attachment, and the arm-side trunk flags.
- `DeformableBodyCollider::ArmSideRule` and `enableArmSideQueries()`: an optional projection rule for flagged particles, off unless a garment asks for it. `GarmentSimulation` passes it through `ClothSimSettings::armSide*`. Other garments are unaffected: their settings leave it off.
- `cpp/fitting/ArmClothIntersection.h` and `cpp/geometry/TriangleIntersection.h`: the arm-cloth intersection measure, reading positions only.
- `diagnostic_school_uniform_motion`: a diagnostic executable, not a test. It writes per-frame CSVs and has one flag per controlled experiment.
- Presets `SchoolCotton` and `TieWoven`, estimated, not calibrated. Existing presets are unchanged.
- `RunOptions::onFrame` in `MotionClothHarness.h`, empty by default.
- Render-only weave, fold shading and tie patterns.
- Desktop: Garment tab controls (closed placket, arm-side rule, tie angle and fabric), `--garment school_uniform`, `--open-placket`, `--no-arm-side`, `--capture-frames`, `--collapse-studio`, `--no-fold-shading`. `--clip` with an unknown name exits with an error.

Nothing changed in the XPBD equations, solver defaults or iterations, the fixed-point scale, the GPU solver, existing garments, SMPL, the 11 motions or the general limits. The known list still waives only crossing, up to the same 10% ceiling.

## Mistakes found during validation

Recorded because each one could have produced a wrong conclusion.

1. **Screenshots were of the wrong garment.** A build stopped on corrupt objects, so the desktop app was older than the tie change. All images were recaptured.
2. **Motion screenshots showed no motion.** `--clip Jump` matched no clip name and silently stayed in the A-pose. That now exits with an error.
3. **A passing metric hid a visible failure.** The tie through the placket counted as Opening.
4. **Gathering stitches looked better by the numbers** while the seam visibly opened (`SCHOOL_UNIFORM_FITTING.md`).
5. **Wrong frame labels.** Jump and Spin run about 1 s ahead in the app, so the first motion-review file names gave the wrong clip time. They were renamed from the app's frame and clock.
6. **A cause stated too early.** I first said the bodice and skirt were two independent lifters. The skirt-only rule (41.8 mm) showed the skirt is the main one. I also first read Moonwalk's waist gap as the same capture. The worst frame does not show that.

## Screenshots

In `images/`:

- 15 application captures of the final garment: `school_uniform_front`, `_back`, `_left`, `_right`, `_bodice_tie_closeup`, `_collar_knot_closeup`, `_waist_gathers_closeup`, `_skirt_hem_closeup`, `_walk_accurate`, `_jump_accurate`, `_spin_accurate`, `_mandiya_accurate`, `_wireframe`, `_normals_material`, `_no_fold_shading`. All were recaptured from the final binary. `_mandiya_rollup` was removed: the roll-up it showed is fixed, and it is kept as `motion_review/baseline_dance_mandiya_t3.47.png`.
- `images/school_uniform_motion_review/`: 83 motion-review captures across all 11 clips, and 5 rule-off baseline frames, with `manifest.csv`.
- `school_uniform_pattern_layout.png` is drawn from the generator's output. It is **not** an application capture.

**Not delivered:** a seam-inspection view (`--inspect` only works for the saree) and a flat view in the application (the 2D editor is not wired to this generator). The Studio panel in every capture reads "Garment Type: T-Shirt", a fixed label.

## Other known limits

- The knot is a flat, narrow attached section, not a tied knot, and it sits about 2 cm under the fitted neck.
- The tie angle only sets the placement. Gravity brings the blade back to about the centre after the fit.
- The tie is 32 cm by default, chosen because of crossings.
- Accurate takes 363-413 ms per frame under test load. It is an offline mode.
- Validated on one body only, the SMPL neutral. Fabric values are estimates, and nothing is compared with a real garment.

## What to do next

1. Remove the depth cost of the arm-side rule: move trunk cloth out of the arm sideways, along the torso, instead of leaving it inside. Not tried.
2. Find the Spin roll-up mechanism. It goes with the bodice turning 114-142° about the body. Find also why the rule makes it worse.
3. Hands through the skirt need cloth-triangle contact with the body, which is a new collision path.
4. Investigate Interactive Jump: crossing went from 5 to 19 of 42 with the rule.
5. Decide limits for waist rise and arm-skirt intersection, and whether Opening should be gated.
6. Check whether the blouse and the saree show the same arm capture. They use the same collider.
