# Accessories motion matrix

Harness: `cpp/accessories/tests/test_accessory_motion.cpp` (CTest `test_accessory_motion_<product>`).

- **Clips:** all 11 ZD_ECN clips, in place, 60 Hz, entered with a 0.5 s crossfade from the bind pose.
- **Sampling:** every frame is measured. Frames per clip = (duration + 0.5 s) × 60.
- **Body:** the SMPL avatar skinned with pose correctives on (`MotionController::deformMesh`).
- **Date:** run on 2026-11-12, worktree `D:\clo3d-accessories-worktree` (detached at `b3732fc` plus uncommitted accessory files).

## 1. Metrics and declared limits
These limits were fixed before the first motion measurement and were not changed afterwards.

| Metric | Definition | Limit |
|---|---|---|
| pen | Deepest accessory vertex inside its body region (necklace: particle surface, i.e. distance minus link radius) | spectacles 1 mm · ring 1 mm · watch 2 mm · cap 2 mm · necklace 2 mm |
| attach | Largest `SurfaceTracker` error: accessory point vs the skin it was fitted to, in the accessory frame. Under support matching this is the residual no rigid frame can remove. | spectacles 2 · ring 1 · watch 3 · cap 3 mm |
| lug | Watch strap end vs its lug on the rigid case | 2 mm |
| strain | Max relative link-length error (chain links and pendant bail) | 2 % |
| finite | Any non-finite position | hard failure, never named |
| update | `WornAccessory::update` per frame (accessory runtime only; measurement excluded) | reported |

An exceedance must be named in `accessory_motion_known_limitations.inc`. An unnamed exceedance fails the test.

## 2. Spectacles (default 50-18-140) — attachment mode comparison
This diagnosis selected the binding (Architecture §5). Each value is the worst over the 11 clips.

| Binding | Body | Max pen | Max attach |
|---|---|---|---|
| LBS of sellion weights | plain LBS (`ACCESSORY_MOTION_NO_CORRECTIVES=1`, diagnostic) | 0.00 mm | 2.30 mm |
| LBS of sellion weights | with correctives | 2.33 mm (nose pads) | 4.30 mm |
| Surface anchor at sellion | with correctives | 1.68 mm (temples) | 4.46 mm |
| **Support matching (final)** | with correctives | **0.38 mm** | **2.39 mm** |

## 3. Final results (pose correctives on)

### 3.1 Spectacles
Penetration (limit 1 mm) passes in all 11 clips. Attachment (limit 2 mm) is exceeded in 5 clips, all named; the worst point is at the ear rests.

| Clip | pen (mm) | attach (mm) | worst tracker | update (µs) |
|---|---|---|---|---|
| Walk | 0.00 | 1.92 | temple_rest_right | 86 |
| Jump | 0.00 | **2.36** | temple_rest_right | 87 |
| Squat | 0.00 | **2.23** | temple_rest_right | 86 |
| Spin | 0.00 | 1.53 | temple_rest_right | 89 |
| Dance step | 0.00 | **2.08** | temple_rest_right | 88 |
| Dance mandiya | 0.00 | 1.90 | temple_rest_right | 93 |
| Dance turn | 0.00 | 1.92 | temple_rest_right | 87 |
| Moonwalk | 0.00 | 1.94 | temple_rest_right | 85 |
| Pop hits | 0.00 | **2.39** | temple_rest_right | 87 |
| Pose point | 0.00 | **2.04** | temple_rest_left | 86 |
| Toe stand | 0.38 (nose pads) | 1.79 | temple_rest_left | 85 |

### 3.2 Wristwatch (38 mm round, leather-style strap)
Strap penetration was 3–5 mm in every clip while the strap was plain-LBS skinned. With the surface-following strap it is **0.00 mm in every clip**, on both wrists. Case attachment is ≤ 0.64 mm (limit 3). The lug gap (limit 2 mm) is exceeded in 8 runs, all named.

| Clip | L pen | L attach | L lug | R pen | R attach | R lug |
|---|---|---|---|---|---|---|
| Walk | 0.00 | 0.14 | 1.85 | 0.00 | 0.21 | 1.48 |
| Jump | 0.00 | 0.19 | 1.62 | 0.00 | 0.23 | 1.34 |
| Squat | 0.00 | 0.12 | 1.54 | 0.00 | 0.15 | 1.52 |
| Spin | 0.00 | 0.34 | 1.97 | 0.00 | 0.20 | **2.29** |
| Dance step | 0.00 | 0.55 | **2.64** | 0.00 | 0.64 | **3.16** |
| Dance mandiya | 0.00 | 0.47 | **2.31** | 0.00 | 0.36 | **2.38** |
| Dance turn | 0.00 | 0.45 | **2.49** | 0.00 | 0.53 | **2.78** |
| Moonwalk | 0.00 | 0.34 | 1.86 | 0.00 | 0.35 | 1.97 |
| Pop hits | 0.00 | 0.18 | 1.89 | 0.00 | 0.27 | **2.26** |
| Pose point | 0.00 | 0.24 | 1.46 | 0.00 | 0.34 | 1.44 |
| Toe stand | 0.00 | 0.36 | 1.54 | 0.00 | 0.35 | 1.61 |

Update cost: 203–226 µs/frame (the surface-following strap's per-vertex rotation blend dominates).

### 3.3 Ring
The finger is rigid relative to the hand in every clip; the hand joint rotates 0.0°. This therefore validates following the finger *mesh*, not finger articulation.

| Clip | Left, stone set: pen | Left: attach | Right, plain: pen | Right: attach |
|---|---|---|---|---|
| Walk | 0.28 | 0.98 | 0.00 | 0.79 |
| Jump | 0.18 | 0.89 | 0.00 | 0.68 |
| Squat | 0.12 | 0.83 | 0.00 | 0.68 |
| Spin | 0.15 | 0.86 | 0.00 | 0.69 |
| Dance step | 0.25 | 0.92 | 0.00 | 0.68 |
| Dance mandiya | 0.21 | 0.77 | 0.00 | 0.72 |
| Dance turn | 0.21 | 0.86 | 0.00 | 0.75 |
| Moonwalk | 0.18 | 0.92 | 0.00 | 0.68 |
| Pop hits | 0.57 | **1.25** | 0.00 | 0.88 |
| Pose point | 0.15 | 0.86 | 0.00 | 0.71 |
| Toe stand | 0.12 | 0.83 | 0.00 | 0.68 |

**The right ring passes every limit strictly.** Update cost is 35–42 µs/frame.

### 3.4 Cap (6° band tilt, 70 mm brim)
The brim root no longer penetrates once it was raised by the brim thickness (it was 0.6–1.3 mm). Sweatband penetration remains.

Diagnostic: with plain LBS (no correctives) the sweatband never enters the head. The depth comes from SMPL pose correctives deforming the scalp non-rigidly, which a rigid shell cannot follow; a real sweatband is soft.

| Clip | pen (mm) | part | attach (mm) |
|---|---|---|---|
| Walk | 1.81 | sweatband | 2.14 |
| Jump | 1.93 | sweatband | 2.97 |
| Squat | **2.84** | sweatband | 2.81 |
| Spin | **2.96** | sweatband | **3.34** |
| Dance step | **7.24** | sweatband | 2.53 |
| Dance mandiya | **6.23** | sweatband | 2.85 |
| Dance turn | **7.67** | sweatband | 2.72 |
| Moonwalk | 1.84 | sweatband | 1.96 |
| Pop hits | **4.12** | sweatband | 2.53 |
| Pose point | **3.54** | sweatband | **3.92** |
| Toe stand | **2.29** | sweatband | 1.86 |

Update cost: 89–99 µs/frame.

### 3.5 Necklace (18 in chain with pendant; 16 sub-steps × 80 iterations)
The chain is simulated and never pinned. "drop" is the lowest chain point below the posed Neck joint; a negative value means the chain was flung above it.

| Clip | pen (mm) | strain (%) | drop range (mm) | update (ms) |
|---|---|---|---|---|
| Walk | 0.00 | 0.85 | −12.0 … 62.0 | 7.3 |
| Jump | **7.02** | **6.16** | −47.1 … 68.6 | 7.5 |
| Squat | 0.30 | 0.94 | −11.4 … 88.9 | 7.4 |
| Spin | 0.00 | 0.45 | −11.4 … 59.0 | 7.2 |
| Dance step | **3.00** | **5.30** | −27.5 … 62.9 | 7.2 |
| Dance mandiya | 1.29 | 1.41 | −23.8 … 66.9 | 7.6 |
| Dance turn | 1.13 | **2.31** | −25.6 … 65.5 | 7.4 |
| Moonwalk | 0.00 | 0.30 | −13.7 … 60.9 | 7.0 |
| Pop hits | 0.28 | 0.79 | −18.9 … 61.7 | 7.2 |
| Pose point | 0.00 | 0.56 | −11.4 … 59.0 | 7.0 |
| Toe stand | 0.00 | 0.33 | −18.6 … 59.0 | 6.7 |

Solver history, all measured:

| Configuration | Worst strain | Jump penetration | Cost |
|---|---|---|---|
| Contact including upper arms, collision every iteration | 31–521 % | — | 14–20 ms/frame |
| Arms excluded, constraints last, 8 sub-steps × 12 iterations | up to 73 % | 17 mm | — |
| Final: 16 sub-steps × 80 iterations | as above | 7 mm | — |

At 8/16/24 sub-steps, Jump penetration was 17.0 / 6.5 / 2.9 mm.

Nearly all of the cost is the body collider's refit at each sub-step, not the constraints. Restricting the refit to the chain's neighbourhood is the obvious optimisation; it was not done.

## 4. Combined outfit (spectacles, left watch, right ring, necklace, cap)

| | |
|---|---|
| Build | spectacles 571 ms · watch 19 ms · ring 2 ms · necklace 763 ms (includes settling) · cap 330 ms |
| Totals | 17,904 vertices, 35,496 triangles; 76 links; 11 tracker points |
| Per-frame accessory update | 7.40–7.85 ms (necklace ≈ 7.2 ms of it; the other four together ≈ 0.4 ms) |
| Cross-accessory clearance (fitted state) | **spectacles vs cap −9.34 mm**: the temples pass through the cap's sweatband and crown above the ears. Not gated, because accessories are not layered against each other (Validation §7). |
| Per-product results | Identical to the single-product runs: accessories do not interact. |

---

## 5. Second session results (2026-11-12, final sources, pose correctives on)
Limits are unchanged. The bangle's limits (penetration 1 mm, attachment 3 mm) were declared before its first motion run. Each value is the worst over all 11 clips.

| Product | Worst penetration | Worst attachment | Worst lug gap | Worst strain | Update cost | Named exceedances | Change since §3 |
|---|---|---|---|---|---|---|---|
| Spectacles (`templeHug`) | 0.38 mm (Toe stand) | 2.39 mm (Pop hits) | — | — | ≤ 0.22 ms | 5 | none (hug acts behind the ear; trackers unchanged) |
| Watch L | 0.00 | 0.55 | 2.64 mm (Dance step) | — | ≤ 0.23 ms | 3 | **identical to 0.01 mm** |
| Watch R | 0.00 | 0.64 | 3.16 mm (Dance step) | — | ≤ 0.23 ms | 5 | **identical to 0.01 mm** |
| Ring L stone set | 0.57 | 1.25 (Pop hits) | — | — | ≤ 0.05 ms | 1 | none |
| Ring R plain | 0.00 | 0.88 | — | — | ≤ 0.05 ms | 0 | none (strict) |
| Necklace (0.22 m contact sphere) | 7.02 (Jump) | — | — | 6.16 % (Jump) | ≤ 8.0 ms | 5 | none; closest approach to the sphere edge ≥ 41 mm (Jump), 91–105 mm otherwise |
| Cap (rebuilt sweatband, 6° tilt) | 7.51 (Dance turn) | 3.92 (Pose point) | — | — | ≤ 0.11 ms | 13 | Walk 1.81→2.01, Jump 1.93→2.72, Moonwalk 1.84→2.44 now exceed |
| **Bangle L** (new) | 0.15 (Dance step) | 1.82 (Dance step) | — | — | ≤ 0.06 ms | 0 | strict |
| **Bangle R** (new) | 0.00 | 1.25 (Dance turn) | — | — | ≤ 0.06 ms | 0 | strict |

## 6. Second session experiments, including negative results
1. **Watch strap geometry vs lug gap.** Three strap constructions all gave identical lug gaps, to 0.01 mm, in all 22 runs:
   - the original strap;
   - a 3 mm tangent lead-out plus smoothing;
   - the tensioned (convex hull) strap.

   The gap is not a strap-shape effect. It is relative motion between the support-matched rigid case and the skin under the strap ends, about 26 mm from the case centre. Joining the strap ends to the case would hide it; that was deliberately not done.
2. **Cap: more supports.** Adding 8 supports about 25 mm up the scalp to the 8 band supports (4 clips) changed penetration by −0.15…+0.16 mm and attachment by −0.21…+0.18 mm. A rigid shell cannot follow the corrective-deformed scalp on this avatar; that is now treated as established, not as a fit bug.
3. **Cap sweatband rebuild.** It is now correct by visual review, but deeper in motion, because it lies on the scalp all round (§5).
4. **Necklace contact neighbourhood.** Total update cost was 6.8–7.5 ms before and 6.8–8.0 ms after; no clear change. The isolated profile (Architecture §12.4) shows body operations are only about 3 ms of the frame.
5. **Bangle on the same wrist as the watch.** Requiring clearance only at fit left contacts in every clip (up to 1.70 mm). A 3 mm fitted margin moved the bangle 8 mm toward the hand and cleared 9 of 11 clips.

## 7. Layering under motion
See Validation §10.2. The default combined outfit has **0 accessory-to-accessory contact frames** in all 11 clips, with a minimum distance of 0.34 mm (spectacles to cap, Dance mandiya).
