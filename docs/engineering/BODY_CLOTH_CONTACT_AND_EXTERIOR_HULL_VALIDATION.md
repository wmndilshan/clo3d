# Body–cloth contact coverage, triangle contact and exterior hull (phase 9, 2026-11-23)

**Scope.** A diagnostic and feasibility study. No production setting, offset, threshold, waiver, pattern, material, SMPL weight or CMake floating-point flag was changed. All experiments are motion-only switches in an isolated diagnostic executable, with the registered fit unchanged. Evidence is in `D:\clo3d-p9` (build, run logs, CSVs); the phase 8 evidence in `D:\clo3d-p8` was not touched.

**Summary.**
- **Reporting (A):** geometric clearance can now be reported beside the gated motion metrics. It is off by default, read-only (bit-identical trajectory and gates, tested) and deterministic.
- **Triangle contact for the BoxerBriefs groin (B): not recommended.** In every one of 11 clips it raises stretch (+0.006 to +0.019 p95), penetration depth and seam gap (Pose point 18.2 mm, over the 15 mm limit). It does not reduce intersections and costs 4.5–6× the step time. The existing `BodyClothTriangleContact` lets buried body vertices generate contacts and has no filter for the legs.
- **Hand contact (C): not recommended**, as in the earlier phases. Fewer intersections (−20% to −22%), but the seam gap exceeds 15 mm in 3 of 4 clips and the depth exceeds 15 mm in Dance mandiya, at 2× the step time.
- **Exterior hull (D): the only variant that helps**, and still not a rollout. The winding-number exterior hull that already exists cuts BoxerBriefs intersections 215 → 161 (sum over the clips' worst frames). Penetration falls to 0 in 7 of 11 clips (Spin 23 → 16 particles, now under 2%). Stretch falls in 9 of 11 clips but stays over 0.20 in all 11. Hidden intersections do not fall (83 → 100). The cost is 1.3–1.6× the step time.
- **SMPL self-overlap is quantified:**
  - arm into torso: 45–133 vertices in nearly every frame, 55–70 mm deep;
  - inner thigh: about 12–16 crotch vertices, up to 31 mm, in standing poses;
  - hand into thigh: Dance mandiya only, 751 vertices, 86 mm.
  - The production overlap mask culls 9–556 triangles per frame; the exterior surface excludes 600–4,407.
- **The thigh mesh is coarser than the cloth** (median edge 30.6 mm against the 25 mm cloth spacing). The groin crease is under-resolved on the body side.

## A. Repository audit

| Item | State |
|---|---|
| Branch / HEAD | `main`, `ecc0115` (unchanged) |
| Initial worktree | Recorded in `D:\clo3d-p9\logs\initial_status.txt` (36 entries: the user's modified files and the phase 7/8 untracked files). Nothing staged |
| User modifications preserved | Yes: `MotionClothHarness.h` (penetration trace kept; additive edits only), the two shaders, `DeformableBodyCollider.h`, `accessory_motion_known_limitations.inc`, `FabricCsvImporter.h` and its backup, the phase 7/8 documents |
| Build directory | `D:\clo3d-p9\build` (new; RelWithDebInfo `-O2 -g -DNDEBUG`, MinGW GCC 12.2, deps from `build-main-post-merge`). `D:\clo3d-p8` untouched |
| Session interruption | The first experiment queues stopped when the previous session ended. The partial logs were kept, renamed `*.partial_interrupted*`, and a trimmed set was relaunched (section I lists what was not run) |

Changed or added for this phase:
- `cpp/fitting/tests/MotionClearanceReport.h` (new)
- `cpp/fitting/tests/MotionClothHarness.h` (additive: an opt-in report)
- `cpp/fitting/tests/test_motion_clearance_report.cpp` (new, registered)
- `cpp/fitting/tests/diagnostic_collision_clearance.cpp` (phase 9 switches)
- `cpp/fitting/tests/diagnostic_body_self_overlap.cpp` (new diagnostic)
- `cpp/fitting/CMakeLists.txt`

## B. Existing contact architecture

**Body collision (production).** `DeformableBodyCollider::project` pushes cloth **particles** to `closest point + normal × 8 mm` after the constraint iterations of each substep (`GarmentSimulation` substep hook).
- The body is a skinned SMPL proxy (all 13,776 triangles), interpolated linearly per substep.
- The surface is either the label-based **overlap mask** (arm/torso only; every garment except the school uniform) or the opt-in **winding-number exterior hull** (`ClothSimSettings::bodyExteriorHull`; only the school uniform).
- The exterior hull uses all segments as regions, so it covers legs, hands and arms. The mask is recomputed per frame for the end-of-frame pose, not per substep.

**`BodyClothTriangleContact`** (`cpp/fitting/BodyClothTriangleContact.h`): implemented and production-reachable, but **only the school uniform configures it**. Its head/neck × tie group is on; its hands × trunk-cloth group is off.

| Aspect | Implementation |
|---|---|
| Generation | Body vertices of the selected SMPL segments against cloth faces (orthogonal projection inside the triangle, \|n_body · n_cloth\| ≥ 0.5); body edges against cloth edges (interior closest points) |
| Candidate search | Cloth triangle and edge hash (2 cm), rebuilt per detection and per pass |
| Normal / depth | Cloth face normal turned to the body vertex normal's side; C = thickness − d. Violations deeper than thickness + 8 mm are ignored (the far side of a limb) |
| Constraint | Kinematic body, PBD point constraint on the cloth triangle with barycentric weights (dx_k = b_k w_k / Σ b_j² w_j · C · n); each particle takes its largest correction in a pass |
| Unilateral / attraction | Unilateral: only C > 0 is corrected, so there is no attraction |
| Compliance / multipliers | None: infinitely stiff, no λ, nothing persists; contacts are re-detected every substep (no stale contacts) |
| Ordering | Predictive pairs found after prediction (body at end of substep, 5 mm margin), re-solved after **every** constraint iteration, then a full solve (up to 4 passes) after particle projection and seam passes. Moved particles are then re-projected against the body |
| Friction | None |
| Degenerate input | Cloth triangles with area below 1e-12 and parallel edges are skipped |
| Self-intersecting body | **Not handled.** The body-vertex set is chosen by segment, regardless of whether the vertex is buried in another part or culled from the collision surface. The only filter, `minBodyClearance`, uses `clearanceToNonArm`, which returns infinity unless the arm-side rule is on, so **it is inert for every garment except the school uniform** |

**Missing capabilities:** exclusion of buried or culled body vertices; contact friction; compliance (the earlier phases asked for a contact that yields to seams); a leg-specific feasibility filter; reuse of the candidate hash across passes.

## C. Motion clearance reporting (Objective A)

`MotionClearanceReport.h` adds a `ClearanceMonitor` to `test::run`, off by default. It is enabled by `RunOptions::clearanceReport` or the environment variable `CLO3D_CLEARANCE_REPORT`:
- 1 = discrete scan every frame;
- 2 = plus swept tests every substep (read-only observer after the simulation's substep hook);
- 3 = plus one `CLEARANCE_FRAME` line per frame.

`printResult` prints one `CLEARANCE` line after the `METRIC` line, with these fields:
- particle penetration count, eligible particles and percentage (copied from the gated result, not recomputed);
- intersecting cloth triangles and edges, with frame and time of the worst;
- hidden triangles and edges;
- swept vertex/face, face/vertex and edge/edge crossings and tunnelling vertices;
- minimum vertex clearance (exact) and minimum edge-midpoint and triangle clearance (**sampled**, not exact);
- indeterminate and degenerate counts (discrete and swept);
- samples without a closest point (unsupported queries);
- worst region (SMPL segment) and worst cloth and body triangle ids;
- a region breakdown (top 5 segments);
- cost.

Kinds of result are kept apart: exact intersection, hidden, proximity (within the offset), indeterminate (never counted as clear), discrete and swept.

| Check | Result |
|---|---|
| `test_motion_clearance_report` (new, registered): briefs, Jump, 4 substeps, report off vs level 2 vs level 2 | **Pass, 71 s.** Final positions bit-identical, all gated fields identical, the same `within()` outcome; the two reports identical; one scan per frame (231) and one swept test per substep (924) |
| Example output (briefs Jump, 4 substeps) | 10 intersecting triangles (worst frame 105, 1.75 s), 0 hidden, 108 swept crossings, 0 tunnelling, 0 indeterminate; worst region `R_Hip`; 40 ms per frame discrete, 7.2 ms per substep swept |
| Existing motion tests | Unchanged outputs (section J): the report is off unless requested |

## D. BoxerBriefs groin and exterior-hull experiments

Setup:
- registered BoxerBriefs and fit (fingerprint `40462b5dfd4e413a`, fit p95 0.0929);
- 8 mm offset, Accurate (8 substeps, 6 iterations), all 11 clips;
- discrete scan every frame and swept tests every substep.

**Measurement surface.** All runs are measured against one common reference: a separate exterior-hull collider in the same pose, never seen by the cloth (`measure=exterior`). Runtime surfaces differ between variants, so measuring each against its own surface would not be comparable.

The extended diagnostic still reproduces phase 8 exactly. With `measure=runtime` it gives 11 of 11 clips identical to phase 8's `full8` run, timing removed.

Variants:
- **base:** production;
- **ext:** exterior hull for the motion;
- **tri:** `BodyClothTriangleContact` with the SMPL pelvis and both thighs against all cloth (3 mm clearance, 4 passes);
- **ext+tri:** both.

Per clip (worst values; *tris* = intersecting cloth triangles at the worst frame; *gap* = seam gap):

| Clip | p95 base / ext / tri / ext+tri | Particles in body base / ext / tri | Depth (mm) base / ext / tri | Gap (mm) base / ext / tri / ext+tri | tris base / ext / tri |
|---|---|---|---|---|---|
| Walk | 0.219 / 0.213 / 0.223 / 0.215 | 2 / 0 / 1 | 0.73 / 0 / 2.02 | 2.8 / 2.8 / 6.0 / 5.0 | 6 / 0 / 6 |
| Jump | 0.246 / 0.234 / 0.254 / 0.245 | 1 / 0 / 1 | 0.45 / 0 / 2.70 | 4.7 / 3.0 / 6.6 / 2.9 | 8 / 0 / 6 |
| Squat | 0.245 / 0.239 / 0.265 / 0.253 | 8 / 6 / 9 | 4.50 / 3.93 / 4.74 | 4.0 / 2.8 / 7.4 / 6.2 | 31 / 28 / 36 |
| Spin | 0.241 / 0.234 / 0.254 / 0.250 | 23 / 16 / 18 | 7.94 / 6.08 / 6.22 | 10.0 / 3.3 / 9.7 / 11.6 | 61 / 48 / 56 |
| Dance step | 0.233 / 0.235 / 0.250 / 0.239 | 0 / 0 / 0 | 0 / 0 / 0 | 1.5 / 3.2 / 3.3 / 2.7 | 6 / 6 / 6 |
| Dance mandiya | 0.231 / 0.232 / 0.243 / 0.248 | 5 / 0 / 6 | 7.02 / 0 / 7.77 | 0.9 / 3.1 / 7.9 / 9.7 | 64 / 51 / 79 |
| Dance turn | 0.240 / 0.234 / 0.246 / 0.237 | 0 / 0 / 1 | 0 / 0 / 2.02 | 0.9 / 3.1 / 6.9 / 2.8 | 0 / 0 / 6 |
| Moonwalk | 0.228 / 0.227 / 0.245 / 0.236 | 7 / 8 / 8 | 7.22 / 6.68 / 7.21 | 3.3 / 3.4 / **13.6** / 5.9 | 25 / 25 / 30 |
| Pop hits | 0.223 / 0.211 / 0.234 / 0.220 | 0 / 0 / 1 | 0 / 0 / 3.39 | 2.1 / 3.4 / 6.1 / 3.4 | 0 / 0 / 6 |
| Pose point | 0.212 / 0.206 / 0.229 / 0.215 | 1 / 0 / 1 | 1.59 / 0 / 6.90 | 0.9 / 3.2 / **18.2** / 5.3 | 6 / 0 / 9 |
| Toe stand | 0.224 / 0.205 / 0.229 / 0.214 | 1 / 0 / 1 | 0.14 / 0 / 3.39 | 1.3 / 2.9 / 6.2 / 3.0 | 8 / 3 / 6 |

Totals over the 11 clips:

| | base | ext | tri | ext+tri |
|---|---|---|---|---|
| Stretch p95 range | 0.212–0.246 | 0.205–0.239 | 0.223–0.265 | 0.214–0.253 |
| Intersecting triangles (sum of worst frames) | 215 | 161 | 246 | 178 |
| Hidden intersecting triangles (sum) | 83 | 100 | 112 | 109 |
| Tunnelling vertex events | 82 | 49 | 95 | 50 |
| Step time, median ms per frame* | 180 | 258 | 930 | 823 |

\* Includes the swept observer, which runs inside the substep hook. Up to three experiments ran concurrently, so the ratios are indicative.

**Body-side correspondence and normal quality.**
- Hidden intersections are against **exterior** body surface. Of the body triangles in intersection records, 0–2 per clip are buried (base: Spin 2/1844, Dance mandiya 2/3285, Moonwalk 2/3121). The intersections are genuine cloth-through-exterior events, not artefacts of folded skin.
- The median deviation between a contacted body triangle's face normal and its vertex normals is 13–19°; folds (a face normal against all its vertex normals) number 2–8 per frame on the whole body.
- Regions (phase 8, confirmed here): the groin crease in Walk and Spin, the forearms and hands in Squat, Dance mandiya and Moonwalk.

**Why the triangle contact fails here.**
- It is active in every frame (about 65–260 thousand vertex-face evaluations per clip) with single-particle corrections up to 12–20 mm.
- The thigh and pelvis vertices it uses include buried crotch vertices (section F), and their contacts fight particle projection and the seams.
- The result is more stretch, larger seam gaps and more swept edge-edge crossings (up to 60×), with intersections unchanged or worse. It adds constraints without adding valid contact.

**Status:** BoxerBriefs groin triangle contact **NOT recommended**. The exterior hull gives a measurable improvement in particle penetration and intersections without seam damage, but does not resolve the stretch failure and does not reduce hidden intersections (**requires further study**; not a rollout).

## E. Hand and limb contact

**Hand geometry.**
- The SMPL hand is part of the collision proxy: 503 vertices per hand (segment `hand`), median edge 5.8 mm, bounding box 117 × 32 × 108 mm. Fingers are represented.
- Wrist segment: 275 vertices, 9.7 mm edges. Forearm: 19.2 mm. Thigh: 30.6 mm.
- Hands are not filtered from collision. The overlap mask treats them as arm parts; the exterior hull treats them as their own regions.
- Hands are far finer than the cloth (25 mm spacing). The failure mode is fingers passing **between** cloth particles, not coarse hand geometry.

**Case selection.** The school uniform (skirt) is the garment where hands meet cloth. The 4 clips were chosen from earlier evidence (`SCHOOL_UNIFORM_HAND_SKIRT_FINAL_ANALYSIS.md`):
- Walk: calm, frequent contact;
- Spin: fast;
- Dance mandiya: the hand sinks 86 mm into the thigh, an infeasible pose;
- Moonwalk: the most intersection frames.

Variants: production (exterior hull, hand group off) against the uniform's own hand group switched on (`minBodyClearance` 6 mm, 1 pass: the best variant of the earlier phases).

| Clip | tris base → hands | Hidden base → hands | Depth (mm) base → hands | Seam gap (mm) base → hands | Step (ms) base → hands |
|---|---|---|---|---|---|
| Walk | 36 → 28 | 36 → 28 | 7.86 → 3.58 | 1.62 → 4.35 | 949 → 1856 |
| Spin | 105 → 96 | 69 → 42 | 5.53 → 13.84 | 1.78 → **15.80** | 897 → 1811 |
| Dance mandiya | 99 → 78 | 99 → 78 | 2.34 → **16.02** | 2.42 → **17.47** | 869 → 1741 |
| Moonwalk | 53 → 42 | 47 → 37 | 7.69 → 12.26 | 1.80 → **17.91** | 966 → 1698 |

**Status: NOT recommended**, consistent with the 2026-11-09/10 decision, now measured at triangle level. The hand contact reduces intersections but breaks the seam-gap limit in 3 of 4 clips and the depth limit in Dance mandiya, at about 2× the step time. Unresolved: a contact that yields to the seams (compliant, in the iterations), and frames where the hand is inside the thigh, which have no valid cloth position.

**BoxerBriefs groin + limbs** (forearms and hands added to the groin group). Only 3 of 11 clips completed before a second session interruption:

| Clip | Stretch p95 | Depth (mm) | Seam gap (mm) | Step (ms) |
|---|---|---|---|---|
| Walk | 0.219 → 0.229 | 0.73 → 3.99 | 2.8 → 6.3 | 193 → 1090 |
| Jump | 0.246 → 0.254 | 0.45 → 2.70 | 4.7 → 6.6 | 161 → 1189 |
| Squat | 0.245 → 0.260 | 4.50 → 3.39 | 4.0 → **158.2** | 168 → 1192 |

The Squat seam opens by 158 mm, where the hands come down to the thighs. Not recommended. The remaining 8 clips are NOT_TESTED.

## F. Exterior body representation and SMPL self-overlap

Source: `diagnostic_body_self_overlap`. Body only, every frame of the 11 clips, as `test::run` plays them. 142 s for all clips.

| Clip | Overlap mask culled (max) | Exterior: buried triangles (max) | Arm into torso (vertices / frames / depth) | Hand into leg | Leg into leg | Folds (max) |
|---|---|---|---|---|---|---|
| Walk | 35 | 706 | 68 / 274 / 58 mm | — | 14 / 166 / 31 mm | 3 |
| Jump | 23 | 651 | 60 / 213 / 57 | — | 12 / 229 / 31 | 3 |
| Squat | 77 | 742 | 59 / 237 / 58 | — | 12 / 254 / 31 | 4 |
| Spin | 252 | 1315 | 96 / 213 / 71 | — | 16 / 229 / 31 | 4 |
| Dance step | 9 | 600 | 47 / 112 / 55 | — | 12 / 61 / 31 | 4 |
| Dance mandiya | 556 | 4407 | 133 / 212 / 66 | **751 / 61 / 86 mm** | 12 / 11 / 31 | 3 |
| Dance turn | 9 | 603 | 45 / 101 / 56 | — | 12 / 110 / 31 | 2 |
| Moonwalk | 57 | 766 | 70 / 274 / 59 | 6 / 9 / 14 | 12 / 214 / 31 | 8 |
| Pop hits | 37 | 684 | 58 / 274 / 56 | — | 12 / 208 / 31 | 2 |
| Pose point | 39 | 662 | 72 / 213 / 59 | — | 12 / 229 / 31 | 4 |
| Toe stand | 33 | 638 | 55 / 213 / 57 | — | 12 / 151 / 31 | 6 |

Notes:
- "Vertices / frames / depth": the maximum number of buried vertices of one part under another part's exterior surface, the frames in which it occurs, and the deepest burial below the nearest exterior surface.
- "Leg into leg" is the crotch: the same 12–16 vertices, at most 31 mm, whenever the legs are together. It is absent only near the bind pose at the start of the crossfade.
- Hand into torso: Dance mandiya 36 vertices / 62 mm, Moonwalk 4 / 13 mm.
- The exterior mask update costs 18–21 ms per frame (body only).

**Candidate representations.**

| Option | Silhouette and concavities | Animation robustness | Overlapping limbs | Normals | Cost | Assessment |
|---|---|---|---|---|---|---|
| Overlap mask (production) | Exact surface | Arm/torso only; label-based; 9–556 culled | Arms only; legs and hands not handled | Interpolated vertex normals | Cheapest | Under-reports leg, crotch and hand burial |
| **Winding-number exterior hull (exists, opt-in)** | Exact union boundary; **keeps concavities** (removes only buried skin, fills nothing) | Every frame, all regions | Arms, legs, hands | Signs from the winding number at creases | +18–21 ms per frame; per-frame, not per-substep | **Best measured** (section D); one-triangle gap along creases; per-frame mask over a moving substep body |
| Region-specific exterior surfaces | As above, restricted | As above | Selected regions | As above | Lower | The current exterior hull already supports region-restricted candidates (`setVertexRegions`) |
| Signed-distance field / voxel occupancy | Resolution-limited; blurs creases at practical resolutions (crease features are about 10–30 mm) | Rebuild per frame (skinned) | Yes | Gradient normals, smooth | High memory, rebuild cost per frame | Not justified while the exact winding approach works |
| Generalized winding number (fast) | Exact | Yes | Yes | — | Lower per query than ray casting | A possible speed-up of the existing method, not a new capability |
| Convex decompositions / anatomical proxies | **Fills concavities** (groin, armpit, between the thighs) | Stable | Yes | Smooth | Low | **Not recommended**: false collisions in exactly the regions under study |
| Global convex hull | Fills every concavity | — | — | — | — | **Rejected**: would push cloth out of the crotch and armpits |

**Leg exterior hull.**
- The proposed "exterior hull for the overlapping legs" already exists as part of the general exterior hull. Its regions are SMPL segments, so the left and right thighs are **separate regions** and their overlap is culled as a union boundary, not as one combined leg hull.
- **Inner-thigh contact:** cloth between the thighs sees the union boundary. Where the thighs overlap, the crotch skin inside the other thigh is removed, which closes the leg gap only where the skinned surfaces actually interpenetrate.
- **False collisions:** none expected from concavity filling (nothing is filled). The cost is a one-triangle gap along each crease (the culling is whole-triangle).
- **Continuity:** the mask follows the pose every frame. In the BoxerBriefs runs, seam gaps stayed at or below 3.44 mm with the hull on (section D), with no instability (99th-percentile speed within 0.6 m/s of base).

**Status:** leg exterior hull **requires further study** (it helps particle penetration; it does not resolve hidden intersections or stretch). A product decision would be needed for a rollout per garment, after the cross-garment checks of section H.

## G. Resolution and pattern effects

From phase 8, re-used:
- **Mesh refinement 35 → 25 → 18 mm:** mass and area are conserved; stretch is not converged; the 18 mm fit p95 of 12.15% fails the 10% fit gate.
- **Pattern allowance:** about a third to a half of the stretch reduction at small offsets is pattern slack.

New:
- The **body** mesh under the groin is coarser than the cloth (thigh 30.6 mm, pelvis 26.1 mm median edge, against 25 mm cloth spacing). Refining the cloth alone cannot resolve the crease geometry: below about 25 mm the body is the limiting discretisation.
- Contact behaviour at 18 mm cloth spacing (fingerprint `7240418fe07cc0d2`, 2014 particles, fit p95 0.1215: the same construction as phase 8), with and without the groin contact, on Walk, Squat and Spin:

| Clip | Stretch p95: 25 mm / 18 mm / 18 mm + groin | Intersecting triangles | Hidden | Seam gap (mm) | Step (ms) |
|---|---|---|---|---|---|
| Walk | 0.219 / 0.247 / 0.247 | 6 / 0 / 0 | 0 / 0 / 0 | 2.8 / 1.9 / 5.6 | 193 / 259 / 975 |
| Squat | 0.245 / 0.292 / 0.303 | 31 / 41 / 39 | 14 / 11 / 14 | 4.0 / 1.0 / 7.9 | 168 / 270 / 931 |
| Spin | 0.241 / 0.285 / 0.290 | 61 / 75 / 81 | 8 / 11 / 17 | 10.0 / 3.1 / 14.0 | 155 / 251 / 982 |

  Refinement raises stretch, as in phase 8 (not converged), and does not reduce intersections in the flexed clips (98 → 116, sum). Adding the groin contact at 18 mm changes nothing useful: intersections 116 → 120, hidden 22 → 31, seam gaps up, 3.7× the step time. Contact failure is not a cloth-resolution problem that refinement or the contact can fix.

Dominant factors in contact failure, from the evidence:
- **Avatar geometry:** self-overlap and the coarse crease.
- **Collision coverage:** particle-only contact.
- Pattern slack and solver convergence affect stretch more than contact.

## H. Cross-garment results

Garments sharing a collision path:
- jeans, shorts, boxer shorts, briefs, boxer briefs, blouse, tees and skirts all use the overlap mask with particle projection;
- the school uniform uses the exterior hull, the arm-side rule and triangle contacts (head/tie on);
- the saree outfit uses the overlap mask with layer collision and its own harness.

| Garment | Baseline (common reference) | Experiment | Result |
|---|---|---|---|
| BoxerBriefs | 215 intersecting triangles (sum), stretch FAIL 11/11 | exterior hull / groin contact | Section D |
| Blouse (11 clips) | Stretch 0.109–0.175 (all within), 34–126 intersecting triangles per clip (worst frame; sum 793), mainly shoulders | exterior hull (motion only) | Intersections 793 → 319 (sum), tunnelling 1398 → 245, particles in the body down in every clip (for example Walk 14 → 4). **But** stretch rises in 9 of 11 clips (Jump 0.164 → 0.200, at the limit; Squat 0.120 → 0.163), seam gaps open to 11–13 mm (Walk 11.4, Jump 13.4, Dance step 11.1: an armpit pinch), and hidden intersections rise 178 → 279. The school uniform needed two post-collision seam passes and the arm-side rule to use the same hull; the blouse has neither. **Not a drop-in change** |
| Blouse | as above | shoulders triangle contact (collars and upper arms against all cloth) | Hidden intersections 178 → 115, but seam gaps of **18–59 mm in all 11 clips** (limit 15). Stretch over 0.20 in Spin (0.233) and Dance mandiya (0.283); particles in the body up in 7 of 11 clips; 2.6–4.3× the step time. **Fails** |
| School uniform (4 clips) | Production is already exterior hull | hand contact | Section E |
| Saree | **NOT_TESTED**: separate harness (`SareeMotionHarness.h`) not supported by the diagnostic; about 35 min per clip set | — | — |

**No shared rollout is proposed.**

## I. Recommendations

| Item | Recommendation |
|---|---|
| 1. Reporting integration | **Recommended (done).** Opt-in `CLEARANCE` lines in every motion test; off by default; read-only proven by test |
| 2. BoxerBriefs triangle contact | **Not recommended** in its current form. Prerequisites for any further attempt: exclude buried or culled body vertices from contact; compliance so the contact yields to seams; a leg feasibility filter that works without the arm-side rule |
| 3. Hand contact | **Not recommended** (seam-gap and depth limits broken). Requires a compliant in-iteration contact and a policy for infeasible poses (hand inside the thigh) |
| 4. Leg exterior hull | **Requires further study**, and a product decision per garment. Best measured option for particle penetration; no effect on hidden intersections or stretch; +30–60% step cost |
| 5. Pattern and mesh resolution | **Requires further study.** The body crease mesh limits refinement benefits; any smaller offset remains resolution-dependent and needs a pattern rebuild (phase 8) |
| 6. Production rollout | **None.** No change is justified by the evidence |
| Physical evidence | **Requires physical evidence** for any decision on the BoxerBriefs limits (`PHYSICAL_VALIDATION_ROADMAP.md`) |

**Not run, after two session interruptions:**
- 8 of 11 clips of BoxerBriefs groin + limbs;
- the BoxerBriefs groin contact at 8 mm clearance;
- the uniform hand group at 0 mm clearance and 4 passes;
- the blouse exterior hull combined with the shoulders contact;
- the 35 mm and allowance 4 mm resolution and contact variants.

These are NOT_TESTED. The groin and hand conclusions do not depend on them: both failing variants are the configurations earlier phases found best.

## J. Regression results

This regression covers phase 9 and the product cycle of the same day (`PRODUCT_ARCHITECTURE_AND_ROADMAP.md`):
- **Phase 9 changes:** the harness report, two new tests, diagnostics;
- **Product-cycle changes:** the analysis module, engine CLI operations, Python agent tools and the desktop copilot job view.

No production solver, collider, garment, material, threshold or waiver source changed. The harness changed (opt-in, off by default), so **the full suite was run**.

**Build.** `cmake --build D:/clo3d-p9/build -j 6` (all targets, including the desktop): rc 0, 2,230 s.

**CTest.** `ctest --test-dir build -E test_backend_client_live_server --timeout 6000 -j 3`: rc 8, 8,523 s.

| | Count |
|---|---|
| Registered | 127 (phase 8: 125; new: `test_motion_clearance_report`, `test_garment_engineering_analysis`) |
| Run | 126 |
| Passed | **125** |
| Failed | 1: `test_boxer_briefs_motion_cloth` (known; `boxer_briefs_failures=11`, stretch, exit 0xc0000409) |
| Disabled / excluded | 1: `test_backend_client_live_server` (registered DISABLED; needs a running backend) |
| Skipped / timeouts | 0 / 0 |

New tests passed:
- `test_surface_clearance`;
- `test_motion_clearance_report`;
- `test_garment_engineering_analysis`.

`desktop_smoke`, `desktop_footwear_smoke` and `desktop_accessories_smoke` passed with the changed copilot.

**Comparison with phase 7 (the last full run before phase 8).**
- Method: every `METRIC` and `GATE` line of the 123 tests that have a phase 7 log (2,770 lines), compared field by field.
- Result: **0 differences in any non-timing field**.
- Fields that differ, all timing or scheduling: `*_ms`, `*_us`, `wall_s`, `ended_at_s`, `polls`, `last_progress`, and the async outfit build's observed phase count (4 against 5, a polling artefact; `identical_to_sync=1` in both runs).
- All 11 BoxerBriefs gate rows are unchanged.
- Exactly one `CLEARANCE` line was printed, by `test_motion_clearance_report`: the report stays off in every other test.

**Python.** `pytest python/tests tests` with `CLO3D_LLM_MODE=mock` and `CLO3D_ENGINE_BIN` set to the phase 9 engine: **478 passed**, 0 failed, 0 skipped, 538 s. This includes `python/tests/test_engine_analysis_tools.py` (16 tests, 4 of them against the real engine).

## K. Final status

| Item | Status |
|---|---|
| Clearance reporting integration | **VERIFIED** (read-only and determinism test passes) |
| BodyClothTriangleContact audit | **VERIFIED** (section B) |
| BoxerBriefs groin triangle contact | **FAIL** (worse stretch, depth and seam gap; no intersection reduction) |
| Hand/cloth contact | **FAIL** (seam gap > 15 mm in 3/4 clips) |
| SMPL self-overlap handling | **VERIFIED** (quantified; the exterior hull handles it geometrically) |
| Leg exterior hull | **EXPERIMENTAL** (improves penetration; not hidden intersections or stretch) |
| Cross-garment contact behaviour | **FAIL** for triangle contacts (blouse shoulders: seam gaps 18–59 mm); exterior hull is a trade-off on the blouse (fewer intersections, larger seam gaps and stretch); saree NOT_TESTED |
| Mesh/pattern resolution dependency | **NUMERICALLY_SENSITIVE** (phase 8; body crease mesh limits refinement) |
| 8 mm production offset | **VERIFIED** (unchanged) |
| BoxerBriefs static fit | **PASS** (p95 0.0929, fingerprint `40462b5dfd4e413a`) |
| BoxerBriefs motion | **FAIL** (11/11 stretch, unchanged) |
| Full repository regression | **PASS** apart from the known BoxerBriefs motion failure: 125/126 run, 1 disabled; all physics metric lines identical to phase 7; pytest 478/478 |
| Physical validation readiness | **BLOCKED** (no measurements exist) |
