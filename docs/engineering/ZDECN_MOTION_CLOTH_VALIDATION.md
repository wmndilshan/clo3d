# ZD_ECN Motions on the SMPL Body: Cloth Physics Validation

## Motion source
`tools/export_zdecn_motions.py` runs ZD_ECN's own code unchanged (clone at commit `e93f7b55`):
`zd_ecn_motion.generator.motion_generator.DeterministicMotionGenerator` (phase synthesis, minimum-jerk blending,
closed-loop foot-locking IK, joint limits) and `prompt_motion_app/tools/motion_to_smpl.py::convert` (generator
frame -> SMPL: reflections, arm base rotations, SMPL leg IK, ground contact). It writes one clip per action to
`data/motions/zdecn/*.smplmotion` plus `index.txt`, at 30 fps, each padded with 0.6 s idle before and 0.8 s after
so the clip loops without a pose jump.

Clips: walk, jump (+land), squat, spin (360 deg), dance step, dance Mandiya, dance turn (360 deg), moonwalk,
pop hits, pose point, toe stand (3.4-4.4 s each).

`cpp/avatar/SmplMotionClip.h` loads them: child joints use the SMPL local rotations directly; the root gets
ZD_ECN's display rotation D = Rx(-90 deg) (Z-up -> Y-up): `R0 = D * L0`, `rootOffset = D * pelvis - J0`.
Horizontal root travel is removed (in-place), so the character stays under the camera; turning, bouncing and
jumping are kept. Checked for all 11 clips: lowest vertex exactly on the floor at frame 0, toes point +Z, jump
lifts the pelvis 0.3 m with feet airborne.

ZD_ECN's `android_smpl_app/.../animation/animation_poses_aa_f32.bin` was **not** used: per `scripts/export_app_assets.py`
it is 600 randomly sampled, stratified poses (including "extreme"), not a motion sequence.

The desktop app loads all clips at start-up as "ZD-ECN <action>" in the Animation tab (and `--clip "ZD-ECN Jump"`).

## Collision fix found by this validation
With the projection search limited to thickness + 4 cm, fast motions let particles tunnel deeper than the
search radius, after which they were never pushed out: tee jump 94 mm deep, skirt Mandiya 49 mm. The default
search margin is now 10 cm (`DeformableBodyCollider::queryMargin_`); both cases drop to ~8 mm. Cost: about
+13 ms per frame for the tee.

## Cloth quality option
4 substeps (Interactive, default) vs 8 substeps (Accurate, desktop "Cloth quality" combo / `--accurate`).
Measured on the worst clips with the 10 cm margin:

| Garment / clip | 4 substeps: seam gap, stretch p95, step | 8 substeps: seam gap, stretch p95, step |
|---|---|---|
| Tee walk | 24.7 mm, 10.3%, 62 ms | 1.2 mm, 7.7%, 109 ms |
| Tee dance step | 15.8 mm, 12.5%, 63 ms | 1.8 mm, 9.0%, 112 ms |
| Skirt Mandiya | 4.3 mm, 27.2%, 39 ms | 6.2 mm, 18.7%, 85 ms |
| Skirt spin | 2.3 mm, 29.3%, 37 ms | 2.7 mm, 12.5%, 74 ms |

## Results at Accurate quality (`test_zdecn_motion_cloth`)
Fit once in the T-pose (4 substeps, as in the app), then each clip is played from the fitted state with a 0.5 s
crossfade from the rest pose. Limits: <= 2% particles inside, depth <= 15 mm, seam gap <= 15 mm, stretch p95 <= 20%.

| Clip | Tee: inside (depth), seam gap, p95 | Skirt: inside (depth), seam gap, p95 |
|---|---|---|
| Walk | 12/1782 (7.8 mm), 2.8 mm, 7.7% | 0, 1.4 mm, 10.4% |
| Jump | 15 (7.6 mm), **20.3 mm**, 9.6% | 0, 2.2 mm, 14.5% |
| Squat | 15 (7.5 mm), 1.5 mm, 7.2% | 0, 2.3 mm, 9.4% |
| Spin | 14 (7.5 mm), 1.4 mm, 9.8% | 3/1170 (1.3 mm), 2.4 mm, 14.5% |
| Dance step | 13 (8.0 mm), 13.6 mm, 11.0% | 0, 12.5 mm, 17.7% |
| Dance Mandiya | 16 (7.4 mm), 2.4 mm, 12.7% | 17 (7.6 mm), 6.0 mm, 20.0% |
| Dance turn | 12 (7.9 mm), 2.8 mm, 7.7% | 1 (1.9 mm), 4.5 mm, 17.0% |
| Moonwalk | 14 (7.5 mm), 1.4 mm, 7.2% | 0, 3.4 mm, 9.3% |
| Pop hits | 14 (7.5 mm), 1.7 mm, 8.9% | 0, 2.1 mm, 9.1% |
| Pose point | 14 (7.7 mm), 1.4 mm, 7.2% | 0, 0.8 mm, 9.1% |
| Toe stand | 14 (7.9 mm), 1.4 mm, 7.2% | 0, 1.4 mm, 9.6% |

All 22 runs stay finite. 21/22 are within limits; **tee + jump is a known limitation** (seam pulled 20 mm open on
landing) and is reported but not gated. Step cost at Accurate: 112-145 ms (tee), 69-84 ms (skirt), i.e. roughly
7-12 fps in the desktop app (screenshots: `images/smpl_tee_zdecn_mandiya_accurate.png`,
`images/smpl_skirt_zdecn_jump_accurate.png`).

## Remaining issues (observed, not fixed)
- The tee keeps 12-16 particles ~7.5 mm inside the body in every clip. ZD_ECN's stances hang the arms straight
  down, the LBS-skinned upper arm overlaps the torso, and cloth caught in that overlap cannot be resolved by
  collision projection. SMPL pose-corrective blendshapes (not vendored) or body self-collision handling would be
  needed.
- Grown-on (kimono) sleeves cut for the T-pose bunch up at the shoulders when the arms hang down (visible in the
  Mandiya screenshot: the tee rides up and crumples). Set-in sleeves fitted in an A-pose would drape better.
- Isolated edges still reach 190-380% stretch (p95 stays <= 20%).
- Particle speeds reach 12-34 m/s in fast clips (pop hits, toe stand), indicating local snapping.
