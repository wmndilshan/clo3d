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
"cap Squat penetration",                // 2.84 mm
"cap Spin penetration",                 // 2.96 mm
"cap Spin attachment",                  // 3.34 mm
"cap Dance step penetration",           // 7.24 mm
"cap Dance mandiya penetration",        // 6.23 mm
"cap Dance turn penetration",           // 7.67 mm
"cap Pop hits penetration",             // 4.12 mm
"cap Pose point penetration",           // 3.54 mm
"cap Pose point attachment",            // 3.92 mm
"cap Toe stand penetration",            // 2.29 mm

// Necklace (limit 2 mm penetration, 2 % strain). Chain flung up the neck (jump) or caught under the chin leaving the T-pose.
"necklace Jump penetration",            // 7.02 mm
"necklace Jump strain",                 // 6.16 %
"necklace Dance step penetration",      // 3.00 mm
"necklace Dance step strain",           // 5.30 %
"necklace Dance turn strain",           // 2.31 %
