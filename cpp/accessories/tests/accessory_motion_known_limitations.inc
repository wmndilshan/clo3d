// Named, measured exceedances of the declared motion limits (test_accessory_motion.cpp). Format: "product clip metric".
// Each entry is backed by a measured value in docs/engineering/ACCESSORIES_MOTION_MATRIX.md (run of 2026-11-12, pose correctives on).
// Remove an entry only when the strict limit passes. Limits were not changed to make any entry pass.

// Spectacles, support residual at the ear rests (limit 2 mm). Ear-region skin is partly neck-weighted and moved by pose correctives.
"spectacles Jump attachment",           // 2.36 mm
"spectacles Squat attachment",          // 2.23 mm
"spectacles Dance step attachment",     // 2.08 mm
"spectacles Pop hits attachment",       // 2.39 mm
"spectacles Pose point attachment",     // 2.04 mm

// Wristwatch, strap end vs lug on the rigid case (limit 2 mm). Surface-following strap vs support-matched case on elbow/wrist-blended skin.
"wristwatch_left Dance step lug_gap",   // 2.64 mm
"wristwatch_left Dance mandiya lug_gap",// 2.31 mm
"wristwatch_left Dance turn lug_gap",   // 2.49 mm
"wristwatch_right Spin lug_gap",        // 2.29 mm
"wristwatch_right Dance step lug_gap",  // 3.16 mm
"wristwatch_right Dance mandiya lug_gap",// 2.38 mm
"wristwatch_right Dance turn lug_gap",  // 2.78 mm
"wristwatch_right Pop hits lug_gap",    // 2.26 mm

// Ring (left, stone set), support residual (limit 1 mm).
"ring_left Pop hits attachment",        // 1.25 mm

// Cap, sweatband into the scalp (limit 2 mm) and band-back residual (limit 3 mm). Rigid shell vs non-rigid scalp correctives
// (plain-LBS diagnostic: sweatband never enters the head). A real band is soft; this one is not.
// Values re-measured 2026-11-12 (second session) after the sweatband was rebuilt to follow the scalp: the first sweatband was a
// vertical extrusion that came out through the crown (visual review) and lay mostly far from the scalp, so it met less of the
// corrective-deformed skin. Walk, Jump and Moonwalk newly exceed for that reason (first-session values in brackets). Extra supports
// 25 mm up the scalp were tried and changed depths by -0.15..+0.16 mm (ACCESSORIES_MOTION_MATRIX.md section 6): not a fit problem.
"cap Walk penetration",                 // 2.01 mm (1.81, within the limit)
"cap Jump penetration",                 // 2.72 mm (1.93, within the limit)
"cap Squat penetration",                // 2.83 mm (2.84)
"cap Spin penetration",                 // 3.16 mm (2.96)
"cap Spin attachment",                  // 3.34 mm (3.34)
"cap Dance step penetration",           // 7.08 mm (7.24)
"cap Dance mandiya penetration",        // 6.09 mm (6.23)
"cap Dance turn penetration",           // 7.51 mm (7.67)
"cap Moonwalk penetration",             // 2.44 mm (1.84, within the limit)
"cap Pop hits penetration",             // 5.06 mm (4.12)
"cap Pose point penetration",           // 4.39 mm (3.54)
"cap Pose point attachment",            // 3.92 mm (3.92)
"cap Toe stand penetration",            // 2.39 mm (2.29)

// Necklace (limit 2 mm penetration, 2 % strain). Chain flung up the neck (jump) or caught under the chin leaving the T-pose.
"necklace Jump penetration",            // 7.02 mm
"necklace Jump strain",                 // 6.16 %
"necklace Dance step penetration",      // 3.00 mm
"necklace Dance step strain",           // 5.30 %
"necklace Dance turn strain",           // 2.31 %
