# Collision offset, triangle-level clearance and mesh resolution (2026-11-23)

**Question.** What collision offset gives reliable cloth-to-body clearance across mesh resolutions, solver substeps and motions, without excessive deformation or undetected triangle / edge penetration?

**Short answer.**
- **8 mm stays unchanged.** Of the values tested it gives the best surface clearance. It does **not** guarantee triangle-level clearance.
- **4 mm and 2 mm reduce BoxerBriefs stretch only by giving up surface clearance.** At 2 mm, every frame of every clip has cloth triangles crossing the body while all their vertices are outside, which the production particle metric cannot see.
- **The current collision representation cannot support a universal offset that guarantees surface clearance.** Body contact is particle-only. Thigh/pelvis self-intersection is not culled, and there is no hand or forearm contact for these garments. The edge-sag term depends on mesh resolution.
- **The BoxerBriefs stretch metric is not converged in mesh resolution.** It is higher on a refined mesh, even with 4× the iterations.

No production offset, threshold, waiver, material, construction or build flag was changed.

Related documents:
- [`PHYSICAL_VALIDATION_ROADMAP.md`](PHYSICAL_VALIDATION_ROADMAP.md): this is its stage 3a;
- [`ACCEPTANCE_METRIC_INTEGRITY_AND_VALIDATION_READINESS.md`](ACCEPTANCE_METRIC_INTEGRITY_AND_VALIDATION_READINESS.md): section F.6 has the phase 7 offset sensitivity;
- [`GPU_CPU_SOLVER_VERIFICATION.md`](GPU_CPU_SOLVER_VERIFICATION.md).

## A. Repository and baseline audit

| Item | State |
|---|---|
| Branch / HEAD | `main`, `ecc0115` (verified, unchanged) |
| Initial worktree | 23 modified tracked files (user's shader, collider, accessory, harness trace, documentation and image edits) and 3 untracked phase 7 documents and image directories. All preserved. |
| Files added by this phase | `cpp/fitting/SurfaceClearance.h`, `cpp/fitting/tests/test_surface_clearance.cpp`, `cpp/fitting/tests/diagnostic_collision_clearance.cpp`, this report |
| Files changed by this phase | `cpp/fitting/CMakeLists.txt` (registers `test_surface_clearance` and the diagnostic executable), `docs/README.md` (index), `docs/engineering/PROJECT_STATE.md` (one row), `docs/engineering/PHYSICAL_VALIDATION_ROADMAP.md` (stage 3a status) |
| Production physics source | Unchanged. No solver, collider, garment, material, threshold, waiver or CMake flag edit. |
| Build | Isolated: `D:\clo3d-p8\build` from the repository source, MinGW GCC, RelWithDebInfo `-O2 -g -DNDEBUG` (the production configuration). Existing build directories and the phase 6 and phase 7 evidence untouched. |
| Evidence | `D:\clo3d-p8\runs\<group>\<name>\` (`fit.csv`, `summary.csv`, `frames.csv`, `regions.csv`, `records.csv`) and `<name>.log`. 52 diagnostic runs, all rc 0. |
| Not done | No git staging, commit, push, stash, reset or clean. External worktrees not touched. |

The first four reproduction runs wrote to one shared directory in parallel and one `summary.csv` row was overwritten (Windows appends are not atomic). Their per-process logs are intact and were used instead. Every later run has its own directory.

## B. Collision architecture

```
SMPL template (6,890 vertices, 13,776 triangles; all marked collision triangles)
  -> pose correctives (posedirs) -> linear blend skinning           MotionController::deformMesh, world space
  -> animated body surface (render mesh, per frame)
  -> DeformableBodyCollider: proxy = collision triangles, BVH refit per frame
       update(): previous pose kept; overlap mask recomputed for the end-of-frame pose
       setInterpolation((s+1)/n): query surface = lerp(previous, current) per substep
       overlap culling: only torso (pelvis, spine, collar) vs arm parts; thighs are part 0 and never culled
  -> closest(p): exact closest point over non-culled triangles; sign from the interpolated vertex normal
  -> project(): every free particle with signed distance < thickness is moved to point + normal x thickness,
       then position-based friction against the body's substep motion
  -> cloth triangles: never tested against the body (particle-only contact)
  -> metrics: particle signed distance < 0 against the same query surface (MotionClothHarness.h)
```

| Surface | What it is | Used for |
|---|---|---|
| SMPL reference mesh | Template, bind pose | Skinning input |
| Skinned avatar mesh | Posed world-space render mesh, per frame | Rendering, collider update |
| Runtime collision surface | Collider proxy at the substep pose, minus culled triangles (arm/torso burial) | Projection, friction, penetration metric |
| Closest-point representation | Exact closest point plus interpolated normal sign. No global inside test except the exterior hull's winding number, which is off for these garments | `closest()`, `project()`, `measure()` |
| Cloth particles | Solver positions | Projection, metric |
| Cloth triangles | Sewn-garment flat-mesh triangles (same indexing as particles) | Rendering, constraints. Not in body contact. |
| Garment rest geometry | Flat pattern lengths (constraint rest lengths) | Stretch metric |

**Every path that uses `ClothSimSettings::thickness`:**

| Path | Code | Use |
|---|---|---|
| Body projection, every substep | `GarmentSimulation.h:633` → `DeformableBodyCollider::project` | Target distance; search radius = thickness + 0.10 m |
| Seam re-projection pass | `GarmentSimulation.h:654` | Same |
| Triangle-contact re-projection | `GarmentSimulation.h:678` (off for these garments) | Same |
| Kinematic followers | `GarmentSimulation.h:690` (off) | Same |
| Floor | `GarmentSimulation.h:709` | Floor offset |
| Fitting band pull | `GarmentSimulation.h:627` | Band target at the offset |
| Band binding | `GarmentSimulation.h:844` | Clamp(signed distance, thickness, bandMaxOffset). For BoxerBriefs and briefs, `bandMaxOffset` = `sim.thickness` at build time |
| Initial penetration march | `GarmentSimulation.h:1038` | Clearance 2 × thickness |
| Friction | Inside `project()` | Only for particles being projected (within thickness) |
| Penetration metric | `MotionClothHarness.h` | **Not used.** The metric is signed distance < 0 |
| Pattern construction | `TrouserGarments.h:44-46`, `BriefsGarments.h:55`, `BlouseGarments.h:19` | `collisionOffset` = 0.008 adds **2π × 8 mm = 5.0 cm** to every girth. The pattern is built around the offset. |

The last row is the main architectural finding. The offset is coupled into garment construction, so changing it alone also changes the garment's effective ease (see D).

**Why the fitted minimum clearance is 7.65 mm, not 8 mm.** `project()` places a particle at `point + normal × thickness` along the **interpolated** normal of the closest point. At a concave region another face can then be nearer than the thickness. In the fitted state the deficit is at most 0.35 mm.

**Metric boundary.** The gated penetration metric classifies particles only. It cannot see:
- a cloth edge or triangle interior crossing the body between particles;
- a body feature (hand, crease) through a cloth triangle;
- a crossing between frames.

The metric was preserved unchanged. The new measures are supplementary.

## C. Reproduction of the phase 7 offset study

| Check | Result |
|---|---|
| Fit, production | Fingerprint `40462b5dfd4e413a`, 1,143 particles, 1,772 triangles, 216 sewing pairs, fitted p95 0.0929. Identical to `test_boxer_briefs_garment`. |
| 8 mm motion, diagnostics off | 11/11 clips equal to `test_boxer_briefs_motion_cloth` (phase 7 full run: stretch p95, penetrating count, depth, seam gap, fitted-state p95, within flag) |
| 8 mm motion, every diagnostic on (per-frame scan, per-substep swept tests) | 11/11 clips identical to diagnostics off (`stretch_p95@t`, p99, penetration, depth, gap, within): the observer is read-only |
| 4 mm / 2 mm motion-only | 22/22 rows equal phase 7 (`p7\diagT`) to the printed precision, including Dance step 0.2001 at 4 mm, Spin 14/1090 at 4 mm and 20/1090 at 2 mm |
| Repeat determinism | 4-clip matrix cells repeated in 11-clip runs (2/2, 4/4, 6/6, 8/6): 4/4 bit-identical over 14 metrics per clip |
| Default safety | The diagnostic is a separate executable. No production setting reads its keys. |
| Briefs, shorts, boxer shorts, blouse at 8 mm | 44/44 rows equal their registered tests |

Limitation stated in phase 7 and resolved here: the 4 mm and 2 mm results kept the 8 mm fitted shape. Section D varies the fit offset independently.

## D. Independent fit and motion offset study

**Design.**
- Full 4 × 4 matrix (fit offset 2, 4, 6, 8 mm × motion offset 2, 4, 6, 8 mm) on four representative clips, all with clearance and swept diagnostics:
  - Walk (mild);
  - Jump (highest production stretch);
  - Squat (deep flexion);
  - Spin (the penetration-critical clip).
- All 11 clips for:
  - the diagonal (2/2, 4/4, 6/6, 8/8);
  - 8/6, 8/4 and 8/2;
  - two **construction-coupled controls** with the pattern allowance equal to the offset (4/4 at allowance 4 mm, 2/2 at allowance 2 mm). These change the pattern (new fingerprints) and are diagnostic only.
- The waistband is bound at the cloth offset in every case: `bandMaxOffset` follows the fit offset, which keeps the construction's "band on body" rule.

**Fit (T4).** Every fit completed its 420-step budget, was finite, and had 0 penetrating particles and a seam gap under 0.2 mm. The production fit also reports `converged = 0` (budget reached), as before.

| Fit | Fit stretch p95 | Clearance min / p05 / p50 / p95 (mm) | Hidden intersecting triangles at fit |
|---|---|---|---|
| 8 mm (production) | 0.0929 | 7.65 / – / 9.70 / – | 0 |
| 6 mm | 0.0685 | 5.70 / 5.96 / 8.60 / 27.12 | 0 |
| 4 mm | 0.0522 | 3.78 / 3.98 / 8.23 / 27.61 | 0 |
| 2 mm | 0.0428 | 1.80 / 1.99 / 8.62 / 27.75 | 5 |
| 4 mm, allowance 4 mm (control) | 0.0631 | 3.79 / 3.97 / 5.65 / 23.76 | 0 |
| 2 mm, allowance 2 mm (control) | 0.0509 | 1.81 / 1.98 / 3.55 / 22.14 | 46 |

With the production pattern (8 mm allowance), the fitted garment sits at a median 8.2–9.7 mm whatever the fit offset: the pattern's allowance, not the offset, sets where it hangs. A lower fit offset only relaxes the tight regions, so fitted stretch falls. With the allowance matched, the garment sits closer (median 3.6 mm at 2 mm). At 2 mm, 46 triangles already intersect the body in the rest state with every vertex outside.

**Motion, 4 × 4 matrix (four clips):**

| Fit / motion (mm) | p95 Walk / Jump / Squat / Spin | Within (of 4) | Max depth (mm) | Hidden tris, worst frame W / J / Sq / Sp | Tunnelling vertices (sum) |
|---|---|---|---|---|---|
| 2 / 2 | 0.134 / 0.166 / 0.161 / 0.152 | 4 | 1.99 | 106 / 140 / 158 / 197 | 495 |
| 2 / 4 | 0.157 / 0.182 / 0.193 / 0.183 | 3 | 3.87 | 7 / 8 / 20 / 76 | 499 |
| 2 / 6 | 0.187 / 0.216 / 0.219 / 0.218 | 1 | 5.98 | 14 / 0 / 15 / 51 | 85 |
| 2 / 8 | 0.211 / 0.255 / 0.247 / 0.255 | 0 | 7.63 | 11 / 0 / 12 / 16 | 23 |
| 4 / 2 | 0.146 / 0.158 / 0.157 / 0.151 | 4 | 1.81 | 111 / 146 / 155 / 205 | 1548 |
| 4 / 4 | 0.153 / 0.178 / 0.185 / 0.183 | 3 | 3.99 | 12 / 7 / 21 / 63 | 290 |
| 4 / 6 | 0.181 / 0.215 / 0.223 / 0.212 | 1 | 5.90 | 11 / 6 / 11 / 35 | 71 |
| 4 / 8 | 0.216 / 0.247 / 0.259 / 0.246 | 0 | 7.92 | 11 / 0 / 11 / 15 | 20 |
| 6 / 2 | 0.135 / 0.157 / 0.164 / 0.149 | 4 | 1.98 | 106 / 141 / 168 / 204 | 538 |
| 6 / 4 | 0.156 / 0.186 / 0.182 / 0.179 | 3 | 3.91 | 7 / 7 / 17 / 72 | 389 |
| 6 / 6 | 0.186 / 0.212 / 0.230 / 0.215 | 1 | 5.91 | 2 / 7 / 7 / 43 | 63 |
| 6 / 8 | 0.216 / 0.252 / 0.244 / 0.257 | 0 | 7.92 | 9 / 0 / 16 / 15 | 30 |
| 8 / 2 | 0.138 / 0.166 / 0.162 / 0.163 | 4 | 1.94 | 129 / 142 / 161 / 201 | 1174 |
| 8 / 4 | 0.157 / 0.183 / 0.193 / 0.190 | 4 | 3.47 | 8 / 11 / 23 / 62 | 276 |
| 8 / 6 | 0.188 / 0.210 / 0.216 / 0.214 | 1 | 5.85 | 11 / 2 / 10 / 31 | 57 |
| 8 / 8 (production) | 0.219 / 0.246 / 0.245 / 0.241 | 0 | 7.94 | 6 / 0 / 14 / 10 | 25 |

**All 11 clips.** Data tables are below. Each "hidden" count is the worst frame's number of cloth triangles that certainly intersect the body while all three vertices have signed distance ≥ 0.

**Stretch p95 (worst frame) per clip:**

| Fit / motion offset (mm) | Walk | Jump | Squat | Spin | Dance step | Dance mandiya | Dance turn | Moonwalk | Pop hits | Pose point | Toe stand | Within all limits |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 8 / 8 (production) | 0.2186 | 0.2463 | 0.2453 | 0.2410 | 0.2331 | 0.2311 | 0.2399 | 0.2277 | 0.2234 | 0.2115 | 0.2235 | 0/11 |
| 8 / 6 | 0.1880 | 0.2104 | 0.2157 | 0.2142 | 0.2160 | 0.2109 | 0.2093 | 0.2045 | 0.1917 | 0.1877 | 0.1874 | 4/11 |
| 8 / 4 | 0.1573 | 0.1831 | 0.1932 | 0.1898 | 0.2001 | 0.1858 | 0.1858 | 0.1697 | 0.1640 | 0.1562 | 0.1574 | 10/11 |
| 8 / 2 | 0.1376 | 0.1659 | 0.1622 | 0.1632 | 0.1782 | 0.1864 | 0.1734 | 0.1496 | 0.1414 | 0.1302 | 0.1378 | 11/11 |
| 6 / 6 | 0.1856 | 0.2121 | 0.2299 | 0.2153 | 0.2175 | 0.2096 | 0.2118 | 0.2006 | 0.1894 | 0.1871 | 0.1887 | 4/11 |
| 4 / 4 | 0.1530 | 0.1778 | 0.1846 | 0.1829 | 0.2039 | 0.2039 | 0.1930 | 0.1605 | 0.1563 | 0.1511 | 0.1561 | 8/11 |
| 2 / 2 | 0.1340 | 0.1661 | 0.1611 | 0.1521 | 0.1726 | 0.1810 | 0.1743 | 0.1460 | 0.1402 | 0.1298 | 0.1286 | 11/11 |
| 4 / 4, allowance 4 (control) | 0.1787 | 0.2047 | 0.2156 | 0.2014 | 0.2214 | 0.2230 | 0.2258 | 0.1887 | 0.1795 | 0.1732 | 0.1744 | 5/11 |
| 2 / 2, allowance 2 (control) | 0.1597 | 0.1909 | 0.1883 | 0.1770 | 0.2039 | 0.1961 | 0.1981 | 0.1750 | 0.1668 | 0.1555 | 0.1551 | 9/11 |

**Particle penetration (worst count of 1,090) / hidden intersecting triangles (worst frame) per clip:**

| Fit / motion offset (mm) | Walk | Jump | Squat | Spin | Dance step | Dance mandiya | Dance turn | Moonwalk | Pop hits | Pose point | Toe stand |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 8 / 8 (production) | 2 / 6 | 1 / 0 | 8 / 14 | 23 / 10 | 0 / 6 | 5 / 61 | 0 / 0 | 7 / 15 | 0 / 0 | 1 / 0 | 1 / 2 |
| 8 / 6 | 1 / 11 | 3 / 2 | 3 / 10 | 11 / 31 | 1 / 16 | 5 / 67 | 1 / 3 | 7 / 16 | 3 / 7 | 3 / 10 | 3 / 11 |
| 8 / 4 | 2 / 8 | 2 / 11 | 2 / 23 | 14 / 62 | 3 / 66 | 3 / 86 | 3 / 20 | 6 / 28 | 4 / 15 | 6 / 18 | 3 / 22 |
| 8 / 2 | 2 / 129 | 2 / 142 | 2 / 161 | 20 / 201 | 2 / 163 | 2 / 170 | 2 / 132 | 5 / 157 | 4 / 134 | 7 / 159 | 2 / 136 |
| 6 / 6 | 2 / 2 | 2 / 7 | 3 / 7 | 14 / 43 | 1 / 15 | 5 / 62 | 1 / 2 | 8 / 12 | 1 / 7 | 4 / 12 | 1 / 7 |
| 4 / 4 | 2 / 12 | 3 / 7 | 3 / 21 | 23 / 63 | 2 / 50 | 3 / 101 | 3 / 18 | 4 / 19 | 3 / 13 | 4 / 21 | 3 / 16 |
| 2 / 2 | 4 / 106 | 3 / 140 | 4 / 158 | 16 / 197 | 3 / 173 | 3 / 188 | 3 / 129 | 5 / 144 | 2 / 119 | 4 / 135 | 2 / 124 |
| 4 / 4, allowance 4 (control) | 6 / 11 | 3 / 9 | 4 / 11 | 24 / 63 | 3 / 73 | 2 / 115 | 2 / 17 | 6 / 33 | 3 / 14 | 3 / 31 | 3 / 23 |
| 2 / 2, allowance 2 (control) | 6 / 144 | 3 / 170 | 6 / 189 | 21 / 214 | 4 / 227 | 2 / 195 | 2 / 179 | 8 / 191 | 7 / 164 | 6 / 160 | 4 / 159 |

The control rows have 1,060 (4 mm) and 1,042 (2 mm) free particles.

**Aggregates over 11 clips:**

| Fit / motion (mm) | Depth max | Seam gap max | Hidden tris, median of clip worsts | Hidden edge crossings, max | Swept vertex/face crossings | Tunnelling vertices | Swept edge/edge | Body vertex through cloth |
|---|---|---|---|---|---|---|---|---|
| 8 / 8 (production) | 7.94 | 10.00 | 6 | 66 | 1,130 | 135 | 18,393 | 6,365 |
| 8 / 6 | 5.85 | 3.67 | 11 | 70 | 1,342 | 227 | 23,670 | 6,898 |
| 8 / 4 | 3.68 | 2.71 | 22 | 84 | 3,934 | 706 | 47,171 | 11,932 |
| 8 / 2 | 1.98 | 1.28 | 157 | 190 | 11,154 | 1,850 | 207,371 | 43,016 |
| 6 / 6 | 5.91 | 12.02 | 7 | 67 | 1,401 | 267 | 32,850 | 9,957 |
| 4 / 4 | 3.99 | 2.25 | 19 | 98 | 6,641 | 703 | 72,375 | 14,844 |
| 2 / 2 | 1.99 | 0.90 | 140 | 188 | 13,937 | 1,235 | 226,637 | 47,513 |
| 4 / 4, allowance 4 | 3.92 | 1.56 | 23 | 114 | 7,854 | 659 | 95,630 | 19,615 |
| 2 / 2, allowance 2 | 1.99 | 4.05 | 179 | 204 | 20,944 | 2,132 | 292,251 | 55,505 |

**Interpretation.**
1. **Rest shape vs motion.** Rows with the same motion offset agree closely whatever the fit offset: within 0.01–0.02 in p95 and in the same clearance band. The fit offset changes the fitted p95 (0.043–0.093), but motion stretch is set by contact at the **motion** offset. Fitted-state tension is not the driver.
2. **Collision offset effect on stretch.** Production stretch is displacement-controlled (phase 7). A smaller motion offset lets the cloth lie on a smaller girth with an 8 mm-allowance pattern, so its hoop strain drops by about 2π(8 − t)/C.
3. **Ease confound.** With the pattern allowance matched to the offset, part of that gain disappears.
   - 4 mm: p95 rises from 0.151–0.204 to 0.173–0.226; clips within fall from 8/11 to 5/11.
   - 2 mm: p95 rises from 0.129–0.181 to 0.155–0.204; clips within fall from 11/11 to 9/11.

   About a third to a half of the stretch reduction from a smaller offset is extra slack from an unchanged pattern, not better contact.
4. **Solver contact response.** Maximum particle depth tracks the motion offset (1.8–2.0 mm at 2 mm up to 7.6–7.9 mm at 8 mm). This is the crease mechanism of section B: a particle projected to t along one face's normal can end up to about t inside the opposite face of a concave crease. A larger offset therefore gives deeper crease penetration. Smaller particle depth at small offsets is not better surface clearance.
5. **Surface clearance.** Hidden intersections, tunnelling and swept crossings rise steeply as the motion offset falls below 6 mm. At 2 mm every frame of every clip has them.
6. **Motion history.** Swept crossings concentrate in the clips with the largest relative body/cloth motion per substep:
   - Spin, Dance mandiya and Pose point;
   - cloth displacement up to 61 mm and body displacement up to 29 mm in one substep.

**No offset was chosen because it passes the 20% gate.** The values that pass the gate are the ones with the worst surface clearance.

## E. Triangle, edge and continuous clearance

**Implementation** (`cpp/fitting/SurfaceClearance.h`, read-only):

| Level | Method | Certainty |
|---|---|---|
| Point samples | Vertices, edge midpoints, centroids, 3 interior points per triangle (barycentric 4/6, 1/6, 1/6). Closest-point signed distance (as the metric), unsigned distance, body triangle. Failed queries counted separately. | Sampled, not proof |
| Winding cross-check | `DeformableBodyCollider::insideBody` (winding number of the full, unculled proxy; three rays on degeneracy) for samples within 20 mm of the surface | Independent inside test |
| Exact discrete | Each cloth edge vs each active (non-culled) body triangle; each active body edge vs each cloth triangle. `orient3d` with Shewchuk's static error bound: a sign is used only when certain; otherwise the result is INDETERMINATE (coplanar, through an edge or vertex, degenerate, too close). Non-coplanar triangles intersect iff an edge of one crosses the other, so the two edge sets decide triangle intersection. | Certified or explicitly indeterminate |
| Swept (continuous) | Each substep interval: cloth vertex vs body triangle, body vertex vs cloth triangle, cloth edge vs body edge. Coplanarity cubic, roots in [0, 1] by monotone-piece bisection, proximity check (1 µm) at each root. Interval-end roots, near-edge roots and coplanar-throughout cases are INDETERMINATE. | Floating point with tolerances; body motion exact (lerp of the same two poses); cloth path assumed straight |
| Classification | Discrete intersection; hidden (intersecting with all cloth vertices outside); swept crossing; tunnelling (vertex crossing with signed distance ≥ 0 at both substep ends); proximity (within offset); indeterminate | |

**Synthetic verification** (`test_surface_clearance`, 4.2 s, no body asset):
- predicates;
- near-plane points (true side or 0, never the wrong side);
- segment and triangle cases, including through-edge, through-vertex, coplanar and degenerate;
- cubic roots;
- **false-positive check:** a 512-triangle sheet at 8 mm over an icosphere gives 0 crossings and 0 indeterminate results, with minimum vertex clearance 8.000 mm;
- a sheet cut through the sphere: both inside tests agree;
- **a hidden interior intersection:** a 2 mm cap through a cloth triangle. Every one of its 10 samples is outside (closest 20.9 mm), and it is found by 74 piercing body edges;
- a hidden edge through the sphere;
- swept vertex/face, moving face, face/vertex, edge/edge;
- tunnelling through a 2 mm slab within one interval;
- a tangential slide at 8 mm: no events.

**Indeterminate cases on the real runs.**
- Exact discrete: 0 indeterminate edges or triangles in every run.
- Swept: production 8/8 has 0 vertex/face and 0 edge/edge indeterminates. The 2/2 run has 62 vertex/face and 210 edge/edge, against 13,937 and 226,637 crossings.
- Degenerate (coplanar-throughout): 0 everywhere.

**Winding cross-check, production 8/8** (sum of clip worsts):

| Sample | Inside by closest-point sign | Inside by winding number |
|---|---|---|
| Vertices | 48 | 59 |
| Interior samples | — | 60 more inside by winding only |

Inside by sign but outside by winding: 0 for vertices, 1 for interior samples. Inside by winding but outside by sign: 21 vertices.

The disagreement is one-sided: the gated sign **under-reports** relative to the winding number. One cause is architectural: thighs are never culled, so where the thigh and pelvis surfaces interpenetrate at the groin, the nearest surface can be a buried thigh face with the point in front of it. The winding number counts the union, but SMPL is not a validated closed volume where it self-intersects. So this is reported as a disagreement, not a corrected count.

**Where the hidden intersections are** (body segment of the intersected body triangle, at each clip's worst frame):

| Configuration | Dominant segments | Mechanism |
|---|---|---|
| BoxerBriefs 8/8, Walk and Spin | L_Hip, Pelvis, R_Hip; front panels, gusset | Groin and hip crease |
| BoxerBriefs 8/8, Squat, Dance mandiya, Moonwalk | Elbows, wrists; back panels, waistband | Arms and hands through the garment (these garments have no hand or forearm contact) |
| BoxerBriefs 8/8, all frames | Wrists 36%, elbows 29%, hands 19% | Same |
| BoxerBriefs 4/4 | L_Hip 42%, R_Hip 27%, Pelvis 11% | Crease dominates |
| BoxerBriefs 2/2 | L_Hip 44%, R_Hip 40%, Pelvis 13% | Crease, every frame |
| Blouse 8 mm | Shoulders 85% | Arm/torso junction (overlap culling region) |
| Briefs, shorts, boxer shorts 8 mm | Wrists, elbows, hips | Limbs and crease |

**Runtime cost** (production BoxerBriefs, per clip, diagnostics on):

| Item | Value |
|---|---|
| Cloth | 1,143 vertices, 2,907 edges, 1,772 triangles. Body proxy: 13,776 triangles (all), restricted to the cloth box |
| Discrete scan | Mean 90–111 ms per frame, max 131–239 ms. Up to 85,324 grid candidate pairs and 17,810 exact segment/triangle tests per frame. About 11,100 point samples per frame. |
| Swept tests | Mean 11.5–12.8 ms per substep, max 23–98 ms. 11.6–16.4 million candidate pairs (all solved) per clip |
| Step | 60 ms per frame without diagnostics, 214–242 ms with both |
| Memory | Per-frame vectors only, O(cloth + body triangles in the box). No persistent allocation in the solver. |
| Production cost | None: diagnostic executable only; the substep observer exists only in that executable |

**What is and is not established.**
- The exact discrete test is certified at each sampled instant (frame end).
- The swept test covers every substep interval, under the straight-path assumption for the cloth.
- Neither proves continuous safety along the solver's real (non-linear, projected) trajectory within a substep, because the solver has no state there.

## F. Mesh resolution

**Method.** `BoxerBriefsGarments::build(L, style, spacing)` resamples the **unchanged pattern**: same panels, seams, outline and construction parameters. Masses come from triangle area × density, edge stiffness from tributary area. No pattern dimension is altered.

| Spacing | Particles | Triangles | Edges | Sewing pairs | Mass (kg) | Flat area (m²) | Edge min / p50 / max (mm) | Aspect p50 / p95 / max |
|---|---|---|---|---|---|---|---|---|
| 35 mm | 670 | 957 | 1,619 | 166 | 0.0762 | 0.4922 | 15.0 / 35.0 / 72.8 | 1.25 / 2.33 / 4.01 |
| 25 mm (production) | 1,143 | 1,772 | 2,907 | 216 | 0.0762 | 0.4921 | 15.0 / 25.0 / 42.5 | 1.15 / 2.14 / 3.33 |
| 18 mm | 2,014 | 3,324 | 5,330 | 291 | 0.0761 | 0.4921 | 10.0 / 18.0 / 33.6 | 1.15 / 2.33 / 3.77 |

Mass and pattern area are conserved to 0.1% and 0.02%. Fingerprints:
- 35 mm: `f031e62cf03c7779`;
- 25 mm: `40462b5dfd4e413a`;
- 18 mm: `7240418fe07cc0d2`.

**Results** (8 mm offset; four clips except where noted):

| Spacing, iterations | p95 Walk / Jump / Squat / Spin | Penetrating | Max depth (mm) | Hidden tris | Tunnelling | Fitted p95 |
|---|---|---|---|---|---|---|
| 35 mm, 6 | 0.219 / 0.263 / 0.261 / 0.253 | 4 / 4 / 8 / 12 (of 632) | 7.89 | 4 / 6 / 17 / 33 | 71 | 0.0928 |
| 25 mm, 6 | 0.219 / 0.246 / 0.245 / 0.241 | 2 / 1 / 8 / 23 (of 1,090) | 7.94 | 6 / 0 / 14 / 10 | 25 | 0.0929 |
| 18 mm, 6 | 0.247 / 0.285 / 0.292 / 0.285 | 0 / 0 / 11 / 22 (of 1,941) | 6.97 | 0 / 0 / 11 / 11 | 8 | **0.1215** |
| 35 mm, 24 | 0.188 / 0.214 / 0.214 / 0.211 | 6 / 9 / 11 / 18 | 7.86 | 10 / 3 / 14 / 47 | 600 | — |
| 25 mm, 24 | 0.189 / 0.203 / 0.217 / 0.229 | 8 / 7 / 11 / 42 | 7.98 | 21 / 4 / 12 / 57 | 1,755 | — |
| 18 mm, 12 | 0.232 / 0.272 / 0.292 / 0.291 | 3 / 3 / 12 / 28 | 7.89 | 7 / 0 / 9 / 35 | 168 | — |
| 18 mm, 24 | 0.226 / 0.262 / 0.266 / 0.291 | 6 / 7 / 15 / 67 | 7.98 | 21 / 0 / 13 / 60 | 1,700 | — |

All 11 clips at 8 mm, 6 iterations:

| Spacing | Stretch p95 | Hidden tris per clip (worst frame) | Max depth |
|---|---|---|---|
| 35 mm | 0.222–0.263 | 0–53 | 3.7–7.9 mm in every clip |
| 25 mm | 0.211–0.246 | 0–61 | — |
| 18 mm | 0.252–0.292 | 0–63 | — |

At 4 mm (four clips):

| Spacing | Stretch p95 | Hidden tris |
|---|---|---|
| 35 mm | 0.183–0.227 | 38 / 55 / 51 / 74 |
| 25 mm | 0.153–0.185 | 12 / 7 / 21 / 63 |
| 18 mm | 0.165–0.211 | 10 / 3 / 9 / 80 |

**Convergence.**
- **Stretch is not resolution-converged.** It is non-monotone across 35, 25 and 18 mm. The 18 mm mesh is higher in every clip, and stays higher at 4× the iterations (0.226–0.291 at 18 mm with 24 iterations, against 0.211–0.246 at 25 mm with 6). Its fitted p95 is 12.15%, **above the 10% fit gate** that the production mesh passes at 9.29%. The 20% gate and the fit approval apply to the 25 mm discretisation, not to a converged garment.
- **Particle penetration is not a resolution-invariant quantity.** The coarse mesh has fewer particles but deeper ones.
- **Surface clearance has two components:**
  - **Edge sag (resolution-dependent).** A straight edge of length L held at offset t over a surface of radius R sags by about L²/(8R): 1.2 mm on the thigh and 2–3 mm at tighter curvature with L = 25 mm, and four times that with L = 50 mm. Hidden intersections in Walk, Toe stand and Pose point disappear at 18 mm and grow at 35 mm, consistent with this. This is an interpretation consistent with the data, not a fitted model.
  - **Crease and limb intersections (resolution-independent).** Dance mandiya (53 / 61 / 63), Moonwalk (15 / 15 / 16) and Squat (17 / 14 / 11) barely change. They come from body geometry (groin crease, arms and hands) and from particle-only contact.

  **Not converged:** at 4 mm, Spin has 74 / 63 / 80 hidden triangles across 35 / 25 / 18 mm.

## G. Substeps and constraint iterations

**Design.** Production offset (8/8), production mesh, four clips, substeps {4, 8, 16} × iterations {6, 12, 24} (9 configurations, including production 8 × 6).

| Substeps × iterations | p95 W / J / Sq / Sp | Penetrating W / J / Sq / Sp | Max depth | Max gap | Hidden tris W / J / Sq / Sp | Tunnelling | Swept vf / ee | Step ms |
|---|---|---|---|---|---|---|---|---|
| 4 × 6 | 0.227 / 0.266 / 0.264 / 0.271 | 1 / 0 / 7 / 21 | 7.95 | 3.93 | 2 / 0 / 11 / 22 | 33 | 350 / 4,237 | 116 |
| 4 × 12 | 0.201 / 0.236 / 0.231 / 0.244 | 1 / 2 / 9 / 35 | 7.88 | 6.66 | 6 / 2 / 13 / 46 | 366 | 2,934 / 38,907 | 131 |
| 4 × 24 | 0.192 / 0.232 / 0.218 / 0.233 | 6 / 8 / 15 / 48 | 7.93 | 6.98 | 24 / 3 / 23 / 62 | 1,149 | 6,557 / 73,417 | 161 |
| **8 × 6 (production)** | 0.219 / 0.246 / 0.245 / 0.241 | 2 / 1 / 8 / 23 | 7.94 | 10.00 | 6 / 0 / 14 / 10 | 25 | 566 / 3,516 | 192 |
| 8 × 12 | 0.195 / 0.226 / 0.231 / 0.245 | 1 / 4 / 8 / 27 | 7.93 | 8.47 | 10 / 3 / 7 / 51 | 299 | 2,284 / 32,002 | 265 |
| 8 × 24 | 0.189 / 0.203 / 0.217 / 0.229 | 8 / 7 / 11 / 42 | 7.98 | 8.95 | 21 / 4 / 12 / 57 | 1,755 | 11,836 / 122,399 | 325 |
| 16 × 6 | 0.208 / 0.238 / 0.252 / 0.243 | 0 / 0 / 7 / 10 | 6.35 | 3.77 | 5 / 0 / 11 / 16 | 14 | 300 / 3,130 | 465 |
| 16 × 12 | 0.196 / 0.225 / 0.227 / 0.241 | 1 / 2 / 9 / 18 | 7.97 | 2.32 | 6 / 2 / 10 / 48 | 178 | 3,433 / 49,756 | 525 |
| 16 × 24 | 0.180 / 0.202 / 0.223 / 0.224 | 4 / 2 / 8 / 25 | 7.95 | 5.74 | 17 / 0 / 10 / 46 | 1,075 | 8,019 / 67,656 | 641 |

Step times include the diagnostics (about 150 ms per frame of the production 192 ms).

**Trade-offs.**
- **More iterations lower stretch** (8 substeps, 6→24: by 0.01–0.04) **and worsen every contact measure:**
  - Spin penetration 23 → 42/1090 (reproducing the earlier diagnostic);
  - hidden triangles up to 57;
  - tunnelling ×70;
  - swept edge crossings ×35.

  The better-converged cloth is pulled taut over the body, and particle projection after the solve cannot hold the surface out.
- **More substeps improve both sides modestly.** 16 × 6 gives:
  - the lowest tunnelling (14) and particle penetration (Spin 10);
  - depth 6.35 mm;
  - gap 3.8 mm;
  - stretch still 0.208–0.252 (fails);
  - 2.4× the cost.
- The residual RMS (0.14–0.17, measured in the 4- and 16-substep runs) does not fall with iterations, because projection after the iterations re-violates the constraints. "Converged stretch" in this solver is a contact-limited quantity.

No configuration is superior on every metric. Production 8 × 6 is a middle point. 16 × 6 is the only configuration better than production on penetration, tunnelling and seam gap, at a cost the interactive budget does not cover.

## H. Cross-garment impact

**Shared semantics.**
- Briefs, shorts, boxer shorts and the blouse use the same `GarmentSimulation` projection with `thickness` = 8 mm. Their patterns include the same 2π × `collisionOffset` allowance.
- Briefs also bind its band at the offset.
- The saree outfit uses the blouse's thickness for the tuck bound (`SareeOutfit.h:124`), with its own layer contacts.
- Footwear and socks use their own clearances (1.5–2.8 mm), not this setting.

| Garment, offset (fit = motion) | p95 W / J / Sq / Sp | Within (4) | Penetrating W / J / Sq / Sp | Max depth | Hidden tris W / J / Sq / Sp | Tunnelling | Fitted p95; clearance min / p50 |
|---|---|---|---|---|---|---|---|
| BoxerBriefs 8 | 0.219 / 0.246 / 0.245 / 0.241 | 0 | 2 / 1 / 8 / 23 | 7.94 | 6 / 0 / 14 / 10 | 25 | 0.093; 7.65 / 9.70 |
| BoxerBriefs 4 | 0.153 / 0.178 / 0.185 / 0.183 | 3 | 2 / 3 / 3 / 23 | 3.99 | 12 / 7 / 21 / 63 | 290 | 0.052; 3.78 / 8.23 |
| BoxerBriefs 2 | 0.134 / 0.166 / 0.161 / 0.152 | 4 | 4 / 3 / 4 / 16 | 1.99 | 106 / 140 / 158 / 197 | 495 | 0.043; 1.80 / 8.62 |
| Briefs 8 | 0.159 / 0.196 / 0.180 / 0.185 | 3 | 0 / 0 / 3 / 14 | 4.16 | 2 / 0 / 6 / 5 | 7 | 0.117; 7.80 / 9.30 |
| Briefs 4 | 0.113 / 0.166 / 0.133 / 0.136 | 4 | 0 / 3 / 0 / 2 | 3.20 | 4 / 2 / 4 / 16 | 29 | 0.089; 3.87 / 5.89 |
| Briefs 2 | 0.074 / 0.150 / 0.096 / 0.108 | 4 | 0 / 2 / 5 / 11 | 1.99 | 17 / 22 / 20 / 52 | 354 | 0.054; 1.93 / 4.79 |
| Boxer shorts 8 | 0.155 / 0.193 / 0.174 / 0.173 | 4 | 0 / 0 / 7 / 17 | 5.15 | 1 / 0 / 8 / 18 | 12 | 0.098; 7.21 / 14.25 |
| Boxer shorts 4 | 0.117 / 0.162 / 0.134 / 0.133 | 4 | 4 / 8 / 2 / 8 | 3.70 | 4 / 4 / 7 / 21 | 92 | 0.064; 3.90 / 14.00 |
| Boxer shorts 2 | 0.109 / 0.148 / 0.115 / 0.119 | 4 | 4 / 8 / 4 / 11 | 1.93 | 58 / 71 / 54 / 119 | 595 | 0.052; 1.94 / 13.32 |
| Shorts 8 | 0.154 / 0.184 / 0.193 / 0.183 | 3 | 8 / 8 / 18 / 28 | 7.65 | 1 / 0 / 12 / 19 | 22 | 0.086; 5.17 / 13.39 |
| Shorts 4 | 0.120 / 0.144 / 0.147 / 0.151 | 4 | 8 / 10 / 10 / 18 | 3.98 | 8 / 4 / 11 / 77 | 422 | 0.055; 2.57 / 12.55 |
| Shorts 2 | 0.106 / 0.145 / 0.140 / 0.132 | 4 | 8 / 10 / 6 / 13 | 1.84 | 90 / 108 / 124 / 169 | 1,515 | 0.044; 1.92 / 12.25 |
| Blouse 8 | 0.123 / 0.164 / 0.120 / 0.151 | 4 | 14 / 9 / 18 / 19 | 7.72 | 50 / 107 / 72 / 110 | 1,173 | 0.078; 7.72 / 10.22 |
| Blouse 4 | 0.075 / 0.166 / 0.070 / 0.094 | 4 | 8 / 4 / 9 / 20 | 3.98 | 81 / 109 / 84 / 135 | 2,121 | 0.057; 3.89 / 7.83 |
| Blouse 2 | 0.063 / 0.200 / 0.052 / 0.080 | 4 | 4 / 2 / 6 / 11 | 1.98 | 188 / 185 / 194 / 251 | 2,832 | 0.050; 1.94 / 7.55 |

"Within" uses the general limits without the registered waivers. The 8 mm out-of-limit clips over all 11 are exactly the registered waivers, so no new exceedance appears:

| Garment | Out-of-limit clips at 8 mm | Registered waiver |
|---|---|---|
| Shorts | Spin (penetration 28/1121) and Dance mandiya (stretch 0.260) | Both waived |
| Briefs | Spin (14/638) | Waived |
| Boxer shorts | Dance mandiya (stretch 0.2275) | Waived |
| Blouse | None | — |

All 11 clips at 8 mm: hidden triangles per clip (worst frame).

| Garment | Hidden triangles |
|---|---|
| Briefs | 0–9, Dance mandiya 60 |
| Boxer shorts | 0–18, Dance mandiya 45 |
| Shorts | 0–19, Dance mandiya 63 |
| Blouse | 34–147, every clip |

**Global risks.**
1. A smaller global offset would raise hidden intersections and tunnelling in **every** garment tested, and loosen every pattern by its 5 cm allowance unless the patterns are rebuilt.
2. The blouse already has shoulder and armpit triangle intersections in every clip at 8 mm, invisible to its particle metric. A global decrease would make this worse.
3. Dance mandiya has a crease and limb intersection cluster in every lower-body garment at 8 mm: a shared body-geometry problem, not a BoxerBriefs one.

## I. Recommendation

**8 mm should remain unchanged. No production change is proposed.**

Evidence:
1. **Particle level.** Penetration counts are similar across offsets (BoxerBriefs Spin worst 14–23/1090 over the diagonal and 8 mm-fit configurations). Depth scales with the offset through the crease mechanism, so smaller depth is not better clearance.
2. **Triangle and edge level.** 8 mm has the fewest hidden intersections of all offsets tested. 6 mm is comparable (median 7 vs 6), 4 mm is about 3× worse, 2 mm about 25× worse and every frame.
3. **Continuous.** Tunnelling and swept crossings are lowest at 8 mm (135 tunnelling vertices over 11 clips) and rise to 703–1,850 at 4–2 mm.
4. **Mesh resolution.** The sag component needs offset > L²/(8R) plus motion error, so any value below about 4 mm is not safe at the production spacing. The crease and limb component is not fixed by any offset.
5. **Substeps and iterations.** Tighter solving worsens contact. The stretch gate cannot be met by solver settings without degrading clearance.
6. **Convergence.** BoxerBriefs stretch is resolution-dependent. A decision to change a shared parameter to pass a non-converged metric would be unsupported.
7. **Fitting stability.** Every fit offset fits, but at 2 mm the rest state already intersects (5 triangles; 46 with a matched pattern).
8. **Garment strain.** Lower offsets reduce stretch partly through pattern slack (the allowance control). The physically meaningful clearance is unknown without measured fabric thickness and garment trials.
9. **Cross-garment.** Every garment's surface clearance degrades at smaller offsets.
10. **Cost.** Offset has no effect on cost. Triangle-level detection costs about 100 ms per frame as a diagnostic and is not affordable in the production step as written.

**What the evidence also shows, so the decision is not misread:**
- 8 mm does **not** guarantee triangle-level clearance. At production settings:
  - BoxerBriefs: 0–61 hidden intersecting triangles per clip;
  - blouse: 34–147;
  - every lower-body garment: about 45–63 in Dance mandiya.
- **The current collision representation cannot support a defensible universal offset that guarantees surface clearance.** Reasons:
  - contact is particle-only (no edge or face contact against the body);
  - thigh/pelvis self-intersection is not culled;
  - hands and forearms pass through lower-body garments;
  - the edge-sag term depends on mesh resolution.

**Proposed future work (each needs approval; none applied):**
1. Report the hidden-intersection and tunnelling counts beside the gated metrics (reporting only, like the near-limit classes), so a future offset or solver change is judged on surface clearance.
2. Evaluate the existing opt-in triangle-level body contact (`BodyClothTriangleContact`, `bodyTriangleGroups`) for the groin and hip regions, and hand/forearm contact for lower-body garments. Measure them with this diagnostic.
3. Evaluate leg/pelvis overlap handling (the exterior hull, `bodyExteriorHull`, or leg parts in `configureOverlapParts`) for the groin crease.
4. If a smaller offset is ever considered, make it resolution-dependent (offset ≥ c·L²/R plus a motion term) and rebuild patterns with a matching allowance. Treat that as a construction change with its own validation.
5. Re-examine the BoxerBriefs stretch gate's resolution dependence before any garment-level conclusion. A 20% p95 at 25 mm spacing is not the same garment state as at 18 mm.

**Unresolved physical dependencies** (`PHYSICAL_VALIDATION_ROADMAP.md`):
- measured fabric thickness (ISO 5084) to bound the physical part of the offset;
- avatar surface deformation validation (the groin folding);
- garment trials (stage 5) to compare clearance and stretch with a real garment.

## J. Regression results

**Scope.** No production physics, garment, material, threshold, waiver or shader source changed in this phase. The changes are:
- two new files: `SurfaceClearance.h` (header-only, read-only) and `diagnostic_collision_clearance.cpp` (a diagnostic executable, not registered as a test);
- one new fast unit test, `test_surface_clearance`;
- their registration in `cpp/fitting/CMakeLists.txt` (125 tests are now registered).

The targeted set below was therefore run. **The full suite was not rerun.** The last full run is phase 7, section I.1.

**Build.** Isolated directory `D:\clo3d-p8\build`, RelWithDebInfo (`-O2 -g -DNDEBUG`), MinGW GCC. Existing build directories were not touched.
- Command: `build.sh` with the 18 executables the tests below use. Result: rc 0, 1186 s.

**Tests.**
- Command: `ctest --test-dir build -R "<22 tests>" --timeout 6000 -j 3`
- Result: rc 8; 21 of 22 passed; 3337 s.

| Test | Result | Time (s) |
|---|---|---|
| test_xpbd_cloth | Passed | 79.4 |
| test_cloth_triangle_collision | Passed | 6.0 |
| test_layer_penetration_classifier | Passed | 7.4 |
| test_contact_aware_xpbd | Passed | 15.5 |
| test_deformable_body_collider | Passed | 7.5 |
| test_triangle_mesh_distance | Passed | 8.4 |
| test_gpu_xpbd_solver | Passed | 94.6 |
| test_gpu_cpu_parity (CPU reference equivalence) | Passed | 62.7 |
| test_gpu_cpu_feature_parity | Passed | 78.4 |
| test_motion_metrics | Passed | 2.7 |
| test_surface_clearance (new) | Passed | 4.7 |
| test_boxer_briefs_garment (static fit) | Passed | 27.9 |
| test_briefs_garment | Passed | 10.0 |
| test_trouser_garments | Passed | 35.5 |
| test_boxer_briefs_motion_cloth | **Failed** (known: `boxer_briefs_failures=11`, `CLO3D_CHECK failures == 0`, exit 0xc0000409) | 331.7 |
| test_shorts_motion_cloth | Passed | 355.1 |
| test_boxer_shorts_motion_cloth | Passed | 310.4 |
| test_briefs_motion_cloth | Passed | 211.9 |
| test_saree_nivi_motion_cloth | Passed | 2151.0 |
| test_saree_kandyan_motion_cloth | Passed | 2837.4 |
| test_arm_cloth_intersection | Passed | 4.5 |
| test_body_collision_contacts | Passed | 4.1 |

**Comparison with phase 7.** Every `METRIC` and `GATE` line of these runs was compared with the phase 7 full-run logs, after removing timing fields only (`step_ms`, `time_s`, `fit_ms`).
- 21 tests compared, 912 lines.
- 912 of 912 are identical, including all 11 BoxerBriefs gate rows (the same FAIL classes; Spin is `FAIL_NEAR_LIMIT` on penetration).
- `test_surface_clearance` is new and has no phase 7 reference.

The BoxerBriefs motion failure is the registered stretch failure, unchanged from phase 7.

## K. Final independent status

| Item | Status | Basis |
|---|---|---|
| Collision architecture verification | **VERIFIED** | Section B: source call graph, every use of the offset, surfaces identified, pattern coupling found |
| Fit-offset study | **VERIFIED** (completed; 8 fit configurations incl. 2 controls, all fitted) | Section D, T4 |
| Motion-offset study | **VERIFIED** (16-cell matrix + 9 full 11-clip configurations) | Section D |
| Particle clearance | **FAIL** at every offset for BoxerBriefs Spin (> 2%); offset-dependent crease depth | Section D |
| Edge clearance | **FAIL** (hidden edge crossings at every offset; minimum at 6–8 mm) | Sections D, E |
| Triangle clearance | **FAIL** (hidden triangle intersections at every offset, every garment; minimum at 6–8 mm) | Sections D, E, H |
| Continuous crossing detection | **VERIFIED** (implemented, synthetic tests pass). Crossings and tunnelling **present** at every offset (straight-path assumption stated) | Section E |
| Mesh resolution convergence | **FAIL** (stretch and clearance not converged over 35 / 25 / 18 mm; fit gate exceeded at 18 mm) | Section F |
| Substep sensitivity | **NUMERICALLY_SENSITIVE** (4→16 substeps: p95 changes by up to 0.03, tunnelling 33→14) | Section G |
| Iteration sensitivity | **NUMERICALLY_SENSITIVE** (6→24: stretch down 0.01–0.04, contact violations up ×35–70) | Section G |
| Cross-garment collision behaviour | **VERIFIED** (4 garments × 3 offsets; same degradation; blouse shoulder intersections at 8 mm) | Section H |
| BoxerBriefs static fit | **PASS** (p95 9.29%, unchanged; resolution-dependent: 12.15% at 18 mm) | T4 |
| BoxerBriefs motion | **FAIL** (11/11 stretch, unchanged) | Section C |
| Physical garment validation | **PENDING** (no measurements) | Roadmap |
| Production offset decision | **VERIFIED: keep 8 mm** (no change made; a different universal value is not supportable with particle-only contact) | Section I |
