// Measured exceedances of the declared limits in test_footwear_motion.cpp: "kind clip metric". One metric each; never a blanket waiver.
// A named exceedance is a known failure, not a strict pass. Values: integration workspace D:/clo3d-footwear-integ3, logs/LastTest_footwear_r1.log
// (main b71701f + footwear a55659c + the 2026-11-10 changes).
//
// History: the first collection named 18 ground_excess entries (wrong explanation, fixed by a heel bevel). 2026-11-08: 44 entries (heel ground,
// pump vamp, loafer outside). 2026-11-10: the loafer entries were a measurement artifact (a vertex 11 mm above the collar) and pass; the coverage
// correction exposed the pump outside_depth group below.
//
// ground_excess, heeled products, Walk / Dance step / Dance turn (limit 5 mm). In every case the heel tip leads (tip_pen equals the excess; the
// outsole stays at 0.2-0.7 mm) and the wedge, which has no separate tip, stays within. At heel strike the clip's flat-foot gait dorsiflexes the foot
// about the ankle; the tip sits 40-80 mm below and behind it, so it drops further than a bare heel. A gait retarget would be needed (clips are not
// edited). Known failure: not fixed. Analysis: FOOTWEAR_HEEL_FAILURE_ANALYSIS.md.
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
// shell_depth, low-cut pumps, Moonwalk / Toe stand (and Pose point at 80 mm) (limit 12 mm). The deepest vertex is the vamp's top over the ball.
// These clips bend the SMPL toe-base joint hard; the avatar has no toe joints. A vamp following the skin's own weights ahead of the ball was tried
// (2026-11-10) and measured no change; reverted. Known failure: not fixed.
"block_heel Moonwalk shell_depth",   // 13.61 mm
"block_heel Toe stand shell_depth",   // 14.32 mm
"block_heel@80 Moonwalk shell_depth",   // 17.91 mm
"block_heel@80 Pose point shell_depth",   // 15.05 mm
"block_heel@80 Toe stand shell_depth",   // 18.11 mm
"platform Moonwalk shell_depth",   // 13.61 mm
"platform Toe stand shell_depth",   // 14.32 mm
"platform@80 Toe stand shell_depth",   // 12.55 mm
"stiletto Moonwalk shell_depth",   // 13.61 mm
"stiletto Toe stand shell_depth",   // 14.32 mm
"stiletto@80 Moonwalk shell_depth",   // 17.91 mm
"stiletto@80 Pose point shell_depth",   // 15.05 mm
"stiletto@80 Toe stand shell_depth",   // 18.11 mm
"wedge Moonwalk shell_depth",   // 13.61 mm
"wedge Toe stand shell_depth",   // 14.32 mm
"wedge@80 Moonwalk shell_depth",   // 17.91 mm
"wedge@80 Pose point shell_depth",   // 15.05 mm
"wedge@80 Toe stand shell_depth",   // 18.11 mm
//
// outside_depth, low-cut pumps, Moonwalk / Toe stand / Pose point (platform at 40 mm also Spin) (limit 6 mm). NEWLY EXPOSED 2026-11-10: the
// coverage check used to skip everything behind the vamp line for low-cut shoes, so these heel counters and quarters were never measured. Deepest
// vertex on the side of the forefoot (foot-local about 28, 30, 135 mm; platform 40 mm: 6, 19, 87, the arch). Identical across stiletto, block and
// wedge and across clips: a fixed condition of the low-cut opening under strong toe-base flexion, or a limit of the collar-line coverage heuristic
// inside the opening. Cause not isolated. Known failure: not fixed.
"block_heel Moonwalk outside_depth",   // 29.12 mm
"block_heel Pose point outside_depth",   // 27.72 mm
"block_heel Toe stand outside_depth",   // 27.75 mm
"block_heel@40 Moonwalk outside_depth",   // 27.61 mm
"block_heel@40 Pose point outside_depth",   // 27.86 mm
"block_heel@40 Toe stand outside_depth",   // 27.59 mm
"block_heel@80 Moonwalk outside_depth",   // 10.14 mm
"block_heel@80 Pose point outside_depth",   // 9.03 mm
"block_heel@80 Toe stand outside_depth",   // 9.65 mm
"platform Moonwalk outside_depth",   // 29.12 mm
"platform Pose point outside_depth",   // 27.72 mm
"platform Toe stand outside_depth",   // 27.75 mm
"platform@40 Moonwalk outside_depth",   // 40.40 mm
"platform@40 Pose point outside_depth",   // 40.62 mm
"platform@40 Spin outside_depth",   // 27.12 mm
"platform@40 Toe stand outside_depth",   // 40.03 mm
"platform@80 Moonwalk outside_depth",   // 29.77 mm
"platform@80 Pose point outside_depth",   // 27.71 mm
"platform@80 Toe stand outside_depth",   // 27.56 mm
"stiletto Moonwalk outside_depth",   // 29.12 mm
"stiletto Pose point outside_depth",   // 27.72 mm
"stiletto Toe stand outside_depth",   // 27.75 mm
"stiletto@40 Moonwalk outside_depth",   // 27.61 mm
"stiletto@40 Pose point outside_depth",   // 27.86 mm
"stiletto@40 Toe stand outside_depth",   // 27.59 mm
"stiletto@80 Moonwalk outside_depth",   // 10.14 mm
"stiletto@80 Pose point outside_depth",   // 9.03 mm
"stiletto@80 Toe stand outside_depth",   // 9.65 mm
"wedge Moonwalk outside_depth",   // 29.12 mm
"wedge Pose point outside_depth",   // 27.72 mm
"wedge Toe stand outside_depth",   // 27.75 mm
"wedge@40 Moonwalk outside_depth",   // 27.61 mm
"wedge@40 Pose point outside_depth",   // 27.86 mm
"wedge@40 Toe stand outside_depth",   // 27.59 mm
"wedge@80 Moonwalk outside_depth",   // 10.14 mm
"wedge@80 Pose point outside_depth",   // 9.03 mm
"wedge@80 Toe stand outside_depth",   // 9.65 mm
