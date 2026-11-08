// Measured exceedances of the declared limits in test_footwear_motion.cpp: "kind clip metric". One metric each; never a blanket waiver.
// A named exceedance is a known failure, not a strict pass. Values are from build-footwear/logs/m2/LastTest_motion_r2.log (2026-11-08).
//
// History: the first collection named 18 ground_excess entries here (6 flat products x Walk, Dance step, Dance turn; up to 7.26 mm) with an explanation
// that was wrong (sole thickness; "needs IK"). The cause was the sole's rear bottom corner at heel strike. A heel bevel and toe spring fixed it, all 18 pass the
// strict limit now and were removed. Two measurement fixes followed and are documented in FOOTWEAR_MOTION_RELIABILITY.md: the joint overlay was composed
// twice or three times during a clip crossfade (a bug, fixed in MotionController; regression test in test_footwear_heels), and strap attachment was
// anchored to the foot instead of the leg it is worn on.
//
// ground_excess, heeled products, Walk / Dance step / Dance turn (limit 5 mm). The heel tip or the heel's rear edge leads at heel strike. The flat
// soles got a 10 degree heel bevel and toe spring and now pass (worst 2.62 mm); a heel tip cannot be bevelled the same way, and the posture is the clip's flat-foot
// gait with the heel posture composed on it, so the heel strikes at the clip's angle plus the posture. Known failure: not fixed.
"ankle_strap_heel Dance step ground_excess",   // 5.61 mm
"ankle_strap_heel Walk ground_excess",   // 5.84 mm
"ankle_strap_heel@40 Walk ground_excess",   // 5.19 mm
"ankle_strap_heel@80 Dance step ground_excess",   // 6.17 mm
"ankle_strap_heel@80 Dance turn ground_excess",   // 5.05 mm
"ankle_strap_heel@80 Walk ground_excess",   // 6.23 mm
"block_heel Dance step ground_excess",   // 6.44 mm
"block_heel Dance turn ground_excess",   // 5.25 mm
"block_heel Walk ground_excess",   // 6.72 mm
"block_heel@40 Dance step ground_excess",   // 5.84 mm
"block_heel@40 Walk ground_excess",   // 6.09 mm
"block_heel@80 Dance step ground_excess",   // 6.98 mm
"block_heel@80 Dance turn ground_excess",   // 5.70 mm
"block_heel@80 Walk ground_excess",   // 7.09 mm
"platform Dance step ground_excess",   // 5.92 mm
"platform Walk ground_excess",   // 6.16 mm
"platform@80 Dance step ground_excess",   // 5.43 mm
"platform@80 Walk ground_excess",   // 5.64 mm
"stiletto Dance step ground_excess",   // 5.61 mm
"stiletto Walk ground_excess",   // 5.84 mm
"stiletto@40 Walk ground_excess",   // 5.19 mm
"stiletto@80 Dance step ground_excess",   // 6.17 mm
"stiletto@80 Dance turn ground_excess",   // 5.05 mm
"stiletto@80 Walk ground_excess",   // 6.23 mm
//
// shell_depth, low-cut pumps, Moonwalk / Toe stand (and Pose point at 80 mm) (limit 12 mm). The deepest vertex is the vamp's top over the ball
// (foot-local about x -6, z 184 mm). These clips bend the SMPL foot (toe-base) joint strongly; the heel posture has already counter-rotated the ball, and the rigid
// vamp front over it presses into the skinned forefoot. Known failure: not fixed (a flexing vamp or a toe joint in the avatar would be needed).
"block_heel Moonwalk shell_depth",   // 13.63 mm
"block_heel Toe stand shell_depth",   // 14.34 mm
"block_heel@80 Moonwalk shell_depth",   // 17.96 mm
"block_heel@80 Pose point shell_depth",   // 15.08 mm
"block_heel@80 Toe stand shell_depth",   // 18.16 mm
"platform Moonwalk shell_depth",   // 13.63 mm
"platform Toe stand shell_depth",   // 14.34 mm
"platform@80 Toe stand shell_depth",   // 12.55 mm
"stiletto Moonwalk shell_depth",   // 13.63 mm
"stiletto Toe stand shell_depth",   // 14.34 mm
"stiletto@80 Moonwalk shell_depth",   // 17.96 mm
"stiletto@80 Pose point shell_depth",   // 15.08 mm
"stiletto@80 Toe stand shell_depth",   // 18.16 mm
"wedge Moonwalk shell_depth",   // 13.63 mm
"wedge Toe stand shell_depth",   // 14.34 mm
"wedge@80 Moonwalk shell_depth",   // 17.96 mm
"wedge@80 Pose point shell_depth",   // 15.08 mm
"wedge@80 Toe stand shell_depth",   // 18.16 mm
//
// outside_depth, loafer, Moonwalk / Toe stand (limit 6 mm). The foot leaves the low loafer vamp at the instep when the ball bends hard. Known failure: not fixed.
"loafer Moonwalk outside_depth",   // 10.87 mm
"loafer Toe stand outside_depth",   // 9.73 mm
