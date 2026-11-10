# School Uniform: Reliability, Final (2026-11-10)

This document follows [SCHOOL_UNIFORM_FINAL_TIE_RELIABILITY.md](SCHOOL_UNIFORM_FINAL_TIE_RELIABILITY.md) and [SCHOOL_UNIFORM_HAND_SKIRT_FINAL_ANALYSIS.md](SCHOOL_UNIFORM_HAND_SKIRT_FINAL_ANALYSIS.md).

Build: clean directory `build-garment-expansion` (configure command in section 6).

## 0. Baseline reproduced

Before any change in this phase, I reran the diagnostic matrix (Accurate, 11 clips, `--tie-trace`) on the binary built from the starting source. It reproduced the handoff exactly:

- **Confirmed crossings:** Jump 1, Spin 1, Dance mandiya 2, every other clip 0.
- **Jump:** 29 of 231 frames with a blade particle above the neck joint; swing 164.6°.
- **General limits:** within on all 11 clips. Depth at most 7.52 mm, seam gap at most 2.76 mm, stretch p95 at most 14.7%.

One discrepancy with the handoff's working tree: `python/providers/parametric_provider.py` had one trailing-whitespace line added after the handoff (03:44). It is not part of this work and was left untouched.

## 1. Crossing classification: generalized winding number

**The problem.** The previous rule required the particle to be covered by the frock, tested as an odd number of frock layers on an outward ray. On an open garment that ray can enter the flared skirt and leave through the open hem, which reads as "covered".

**The method.** The generalized winding number of the frock (Jacobson, Kavan & Sorkine-Hornung 2013): the signed solid angle the oriented frock subtends at the particle, over 4π. It is implemented in `LayerPenetrationClassifier::windingNumber`.

- **Orientation is topological** (`orientComponents`). Within each edge-connected component, triangles are made consistent across shared edges. Each component is then flipped as a whole to agree with the body normal at the first frame.
- **No ray direction.** The value varies smoothly: about 1 inside the garment shell, about 0.5 across an opening, about 0 beside or in front of the garment.
- **Folds keep their true sign.** Because the orientation is topological, the reversed middle layer of a fold counts correctly.

**Confirmed crossing (`TieMonitor::cover = Winding`, default).** A blade particle counts only if all three hold:

1. the classifier reports a crossing;
2. an even number of frock layers lies toward the nearest body point (unchanged);
3. the winding number is above 0.5.

The previous definitions remain available for comparison (`Cover::OutwardRay`, `Cover::None`). The raw classifier count (`crossing_unconfirmed`), the count rejected by the cover test (`crossing_uncovered`) and every per-particle value (`TIECROSS`) are still printed.

**Controlled tests** (`test_layer_penetration_classifier`, all passing):

| Case | Winding | Expected |
|---|---|---|
| Open shell (bodice cylinder over a flared skirt, every other triangle mis-wound), under the bodice | 0.799 | > 0.5 |
| Under the skirt | 0.717 | > 0.5 |
| In front of the bodice | −0.125 | < 0.5 |
| Outside, just above the flare (ray parity there: 1, "covered") | −0.170 | < 0.5 |
| Below the hem | 0.315 | < 0.5 |
| In the hem plane | 0.487 | about 0.5 |
| Inward pleat pocket (opens to the outside) | −0.217 | < 0.5: exterior |
| Outward pleat pocket (opens to the body side) | 0.858 | > 0.5: interior |

The input winding of the triangles does not change the result: the shell with every third triangle flipped gives the same value.

**What the reclassification found** (all events traced):

- **Spin**, particle 3771 at t = 1.950 s: winding −0.17 class. It is outside, the open-hem artifact. **Not a crossing.**
- **Dance mandiya**, particles 3769 and 3770 at t = 4.083 s: **winding −1.03**.
  - The layers toward the body are bodice panel 1, then skirt panel 5, and one more panel-1 layer lies outward.
  - The bodice is folded around the tie as an inward pleat whose pocket opens to the outside.
  - The tie is on the exterior side. **Not a crossing.**
  - The previous phase called these genuine. That was wrong: outward ray parity counted the pleat's outer leaf as covering the tie.
- **Jump**, particle 3783 at t = 1.000 s: **winding 0.889.** This one is genuine, see section 2.

## 2. The genuine Jump crossing: fixed by earlier contact detection

The event, from `diagnostic_school_uniform_motion --tie-trace`:

| | |
|---|---|
| Clip / frame | Accurate Jump, t = 1.000 s (one frame only; no neighbouring frame has winding > 0.5) |
| Particle | 3783, mid-blade, at (0.0250, 1.2170, 0.0513); previous frame (0.0162, 1.1854, 0.0639) |
| Triangle / panel | 236, face region, bodice front panel 0; normal (0.228, 0.474, 0.850) |
| Signed distance | −1.32 mm, inside the 4 mm layer contact band |
| Layers | 0 toward the body, 1 outward; winding 0.889 |
| Velocities | tie (0.40, 2.50, −0.56) m/s, frock (−0.08, 2.08, −0.29) m/s: the tie moves 0.42 m/s up and 0.27 m/s into the frock, relative to it, at take-off |

**Experiments** (Accurate Jump, garment-scoped layer-contact settings):

| Setting | Confirmed crossings | Other |
|---|---|---|
| Baseline (detect margin 0.5, 1 pass, 4 mm) | 1 | |
| `passes = 2` | 1 | identical to the baseline: passes do not apply to the in-iteration contacts |
| thickness 5 mm | 1 | knot drift 9.24 mm |
| **`detectMargin = 1.0`** | **0** | swing 165.4°, frames above the neck 13 |

**Fix.** `detectMargin = 1.0` for the uniform's tie/frock layer pair, set in `SchoolUniformGarments`. Contacts are recorded up to 2× the layer thickness instead of 1.5×, so a blade approaching at 0.3 m/s is caught before it reaches the frock. This is garment-scoped, and nothing global changed.

**Measured on all 11 Accurate clips** (diagnostic matrix):

- confirmed crossings 0 everywhere;
- knot × neck and blade × face 0;
- depth at most 7.86 mm, seam gap at most 2.55 mm, stretch p95 at most 14.8%, knot drift at most 8.84 mm.

**The waiver list in `test_school_uniform_motion_cloth` is now empty.** Every Accurate clip is gated at the unchanged 2% limit.

**Interactive** (4 substeps, reported, not gated): Jump has 1 genuine crossing, particle 3791 at t = 1.583 s. The blade has flipped over the shoulder and sits 1.21 mm behind bodice panel 1, winding 0.929. Spin has 0.

## 3. Jump: the tie swinging up over the face

**Measure.** `frames_above_neck` counts frames with any blade particle above the neck joint along the torso axis. Standard tie: **29 of 231 frames**, swing up to 164.6°. In the front-camera captures the blade covers the face. There is no face or neck intersection, and the head clearance is at least 7.7 mm.

**Cause.** At take-off the knot pulls the light blade up and the stretch rebound overshoots. After that the tie and body are both in free fall, so nothing brings the blade down until landing. Real ties do this; schools use tie clips or bars for exactly this reason.

Not changed: the standard tie's mass, stiffness, length or attachment. These are garment defaults, and pinning or shortening the tie is excluded.

**Option: tie clip** (`SchoolUniformConfig::tieClip`, default **off**). One row of blade particles, `tieClipDepth` below the top of the tie, follows the bodice front with its fitted offset, as a clip or tie bar would. The blade above and below it stays free cloth.

| Clip depth (from the top of the tie) | Jump: frames above the neck | Swing | Crossings | Knot drift |
|---|---|---|---|---|
| none (standard) | 29 / 231 | 164.6° | 0 (with section 2) | 8.64 mm |
| 0.15 m | 16 / 231 | 124.9° | 0 | 8.36 mm |
| **0.20 m** | **0 / 231** | 60.6° | 0 | 8.53 mm |

**All 11 Accurate clips with the clip at 0.20 m** (and section 2):

- frames above the neck 0 in every clip;
- knot × neck and blade × face 0;
- general limits within: depth at most 5.21 mm, seam gap at most 2.64 mm, stretch p95 at most 15.1%;
- **Squat: 1 confirmed crossing (2.4%).** The particle is a clip particle itself (kinematic, zero velocity), 1–2 mm behind a neighbouring bodice triangle where the bodice folds under the clip, at t = 2.37–2.40 s. The clip model places the row at its fitted offset with no stand-off from the frock.

So **the clip option is not a strict pass on Squat.** It is gated only on Accurate Jump (`test_school_uniform_tie_clip_jump`: tie limits plus no blade above the neck). The Squat result is recorded here.

**The standard uniform still shows the face-covering swing in Jump.** It is reported, not hidden.

## 4. Hand–skirt contacts

There was no new implementation in this phase, and hand contacts **stay off**. The variants measured earlier opened seams beyond 15 mm in three clips at about 3× the step time (SCHOOL_UNIFORM_HAND_SKIRT_CONTACT_FEASIBILITY.md). A robust response would need two things that were not built or validated here:

- a contact solved inside the iterations with compliance and hysteresis;
- a cheaper candidate search.

The physically infeasible frames (hand inside the thigh: 76 frames, Dance mandiya down to −85.7 mm) stay documented separately. Hand–skirt intersections remain in every clip; see the CTest `arm_cloth` lines in section 6.

## 5. Captures

**No new event-frame captures were made.** The desktop app's clip clock is offset from the harness and loops in Jump and Spin (SCHOOL_UNIFORM_FINAL_MOTION_VALIDATION.md, v4). Exact frame alignment would need either the app to replay the harness's simulated frames or the harness to render. Neither exists, so I made no unaligned captures and claim no visual confirmation of the events. The Jump swing is visible in `images/school_uniform_motion_review_v4/jump_a275_t1.20.png` and `jump_a467_t1.03.png`, captured before this phase's changes.

## 6. Verification

The full CTest results are recorded in `GARMENT_LIBRARY_VALIDATION.md`.

## Files

- `cpp/physics/LayerPenetrationClassifier.h`: `windingNumber`, `orientComponents`, `oriented`.
- `cpp/physics/tests/test_layer_penetration_classifier.cpp`: open-shell, hem-artifact and pleat cases.
- `cpp/fitting/tests/SchoolUniformHarness.h`: `TieMonitor::Cover`, `knotLength`, and trace fields (winding, velocities, contact state, crossed panel identities, confirmed flag).
- `cpp/fitting/SchoolUniformGarments.h`: `detectMargin = 1.0`, `tieClip`, `tieClipDepth`.
- `cpp/fitting/tests/test_school_uniform_motion_cloth.cpp`: waiver list empty; `tieclip` mode.
- `cpp/fitting/CMakeLists.txt`: `test_school_uniform_tie_clip_jump`.
- `cpp/fitting/tests/diagnostic_school_uniform_motion.cpp`: `--tie-cover`, `--tie-clip`, `--layer-thickness`, `--layer-margin`, `--layer-passes`.

## 2026-11-10 (later): follow-up (Milestone B)

**Starting state verified.** No source file changed after the 59/59 run (checked by modification time against its log), so that result still describes the source at the start of this follow-up.

**Interactive Pose point seam gap (18.4 mm): root cause found, not fixed.**

- **What opens.** From the per-frame CSV and particle dumps at frames 39–41:
  - it is the left underarm sleeve seam at the armpit, seam 5 (back armscye to the left sleeve cap), around (0.16, 1.09, 0.00) m;
  - it opens for **one frame only**: frame 40 (t = 0.667 s) at 18.4 mm, frame 41 back to 0.11 mm by the solver's own sewing-pair gap;
  - it happens at the end of the 0.5 s crossfade from the fitting pose, while body-collision corrections reach 23–34 mm per frame.
- **The tie is not involved locally.** The fastest-moving particles of that frame are 188–395 mm from the nearest tie particle. The tie/frock detect margin (1.0) only changes the trajectory upstream, enough to land in an armpit pinch: seam particles trapped between arm and torso.
- **No mode-specific margin is defensible.** Interactive's substep is twice as long, so catching a fast approach would need a larger detect margin there, not a smaller one. The 0.75 margin that avoids the gap brings Accurate Jump's genuine crossing back. **The trade-off stands and is documented:** Accurate is strict on 11/11; Interactive Pose point has a one-frame 18.4 mm sleeve seam gap.
- **Classification:** ambiguous geometry. It is a one-frame pinch between two body surfaces during the crossfade. A reliable physical correction is not justified at present.

**Interactive Jump tie crossing and the standard tie over the face: unchanged, documented** (sections 2 and 3). No change to the standard tie's mass, stiffness, length or attachment. The optional clip remains off and is tested on Jump only.

**Arm/hand–skirt intersections: unchanged.** Hand contacts stay off. The frame classification of SCHOOL_UNIFORM_HAND_SKIRT_CONTACT_FEASIBILITY.md stands:

- 460 of 712 intersection frames have room for the cloth: genuine missed contacts (class 1);
- 76 frames have the hand inside the thigh: avatar infeasibility (class 2);
- 176 are pinch frames with less than 6 mm of clearance: ambiguous (class 3).

That classification was measured before the follow-up changes and was not re-measured on the current source.
