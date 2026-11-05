# Final Regression Report: Multi-Garment Expansion (2026-11-05)

Environment: Windows 10, MinGW-w64 g++ 12.2, CMake, build directory `build/`; CPU XPBD, Intel iGPU for the desktop.

## Full suite
| Step | Command | Exit code |
|---|---|---|
| Configure | `cmake -S . -B build` | 0 |
| Build (all targets) | `cmake --build build -j 6` | 0 |
| Full CTest | `ctest --test-dir build -E test_backend_client_live_server --timeout 4000 -j 3` | **0: 38/38 passed, 2270 s** |

`test_backend_client_live_server` is excluded as in the project's test preset, because it needs a running backend
server. The suite was run once, after the last source change; no source changed afterwards (documentation and
screenshots only).

| Metric | Previous milestone | This run |
|---|---|---|
| Tests in suite | 33 | 38 (+5 new) |
| Passed | 31 | 38 |

New tests:
- `test_trouser_garments`
- `test_blouse_garment`
- `test_jeans_motion_cloth`
- `test_shorts_motion_cloth`
- `test_blouse_motion_cloth`

Longest tests:

| Test | Time |
|---|---|
| test_revised_skirt_motion_cloth | 1011 s |
| test_setin_tee_motion_cloth | 996 s |
| test_orthotropic_xpbd_and_calibration | 775 s |
| test_zdecn_motion_cloth | 707 s |
| test_jeans_motion_cloth | 646 s |
| test_blouse_motion_cloth | 518 s |
| test_shorts_motion_cloth | 398 s |

## H4: stale fixtures repaired (both pass)
- **`test_triangle_mesh_distance`.** `test_humanbody_weld` expected a single 16×16 UV sphere (242 vertices), but `scene/HumanBody.h` builds a 6-ellipsoid mannequin. The test now generates its own 16×16 UV ellipsoid fixture with the same proportions. Every original assertion is unchanged: 242 vertices, 480 triangles, closed, distances.
- **`test_fabric_measurement_ingestion`.** The canonical inline record lacked the provenance fields that `canClaimPhysicalValidation()` requires (accreditation, calibration certificate, protocol version, verified audit). The fields were added to the fixture record, which is labelled as a test fixture. The validation rule is unchanged, and all 10 cases pass, including the rejection cases.

## H1: set-in tee, Interactive overstretch (investigated, defaults unchanged)
Stretch p95 at 4 substeps (baseline reproduced exactly from the previous milestone):

| Variant | Jump | Dance mandiya | Dance turn | Step cost (relative) |
|---|---|---|---|---|
| Baseline (4 substeps, 6 iterations, friction 0.3) | 31.6% | 22.1% | 20.1% | 1.0 |
| Friction 0.1 | 29.6% | 20.9% | 15.6% | 1.0 |
| 10 iterations | 26.4% | **19.8%** | **15.1%** | ~1.2–1.3 |
| 5 substeps | 24.5% | 20.8% | **15.1%** | ~1.25 |
| 6 substeps | **18.4%** | **20.0%** | **14.0%** | ~1.5 |

Measured with 6 processes in parallel, so cost ratios are approximate.

- **Tradeoff:** only 6 substeps brings all three clips within the limit. That is about 50% more cost, and Accurate (8 substeps) already passes all 11.
- **Why Jump is so sensitive:** its stretch comes from the fast arm raise, which needs more sub-stepping, not more iterations.
- **Decision:** solver defaults and the Interactive definition (4 substeps) are unchanged, as the brief requires. The three clips remain recorded Interactive known limitations (stretch only).
- **If Interactive must pass:** the cheapest route for Mandiya and Dance turn is 10 iterations; Jump needs at least 6 substeps.

## H2: arm–torso overlap
- **Unchanged:** the overlap-aware collider (outer hull, buried-triangle culling) is still used by the desktop and by every motion test and matrix run. The SMPL mesh, weights and pose correctives are unchanged.
- **New garments:** the blouse fits in the A-pose like the set-in tee, for the same reason (ARM_TORSO_OVERLAP_ANALYSIS.md). The trousers revealed the analogous thigh–thigh contact in the bind pose. It is handled the same way, by a fitting pose (hips abducted 0.25 rad), not by changing the body.

## H3: revised-skirt waistband (evaluated, not adopted)
Variant: a 3.5 cm waistband panel sewn to both waist edges, ends joined at the right side, band top bound; 2084
particles (+97). Accurate, 11 clips:

| Measure | Shipped skirt | With waistband |
|---|---|---|
| Within limits | 11/11 | 11/11 |
| Worst stretch p95 | 13.8% | 13.2% |
| Worst seam gap | 2.13 mm | 5.33 mm |
| Fit seam gap | 0.0 mm | 0.99 mm |
| Max depth | 7.92 mm | 7.92 mm |

The waistband does not regress the 11/11 result, but seam gaps grow 2.5× for no stretch benefit. The successful
revised skirt is therefore kept unchanged. The variant is documented here; it is not in the product.

## Regressions
- **None observed.** Every test that passed before passes now. The matrix reproduces the previous milestone values exactly for the set-in tee (both qualities), the revised skirt and the A-line reference (MULTI_GARMENT_VALIDATION.md).
- **Shared-code changes:** additive or opt-in only.
  - `FitSettings::bindBandAtStart`: default off.
  - `kTrouserFitClip`: appended after the existing clips.
  - `FabricRenderMaterial::weaveType`: default 0, no weave.
  - Harness metrics: added only.
  - Tee generator building blocks: made public, no code changes.
- **Solver:** no XPBD equation, solver default, iteration count, substep count or collision setting changed. Per-garment settings live in the garment factories (jeans/shorts: denim preset, one seam pass; blouse: woven preset, one seam pass).

## Desktop (verified by real runs and screenshots in this document set)
- **Garment tab:** all garments selectable (set-in tee, grown-on tee, blouse, jeans, denim shorts, revised skirt, A-line skirt, legacy shell). Fitting runs in each garment's fitting pose; re-fit, simulate and quality controls work for every garment.
- **Material:** preset selector (re-fits), colour, roughness, and the render-only details toggle.
- **Live diagnostics:** garment type, fabric preset and density, status, quality, step time, stretch, seam gap and penetration.
- **CLI:** `--garment skirt|aline` kept; `--garment jeans|shorts|blouse` added. `--frame Y DIST` added for close-up screenshots.
- **Smoke runs:** `--smoke-frames N --wait-fit --view3d --garment <g> --screenshot` exit 0 for jeans, shorts and blouse; fitted with 0 particles inside the body.

## Documents
- MULTI_GARMENT_ARCHITECTURE_AUDIT.md
- JEANS_PATTERN_AND_FITTING.md
- DENIM_SHORTS_PATTERN_AND_FITTING.md
- BLOUSE_PATTERN_AND_FITTING.md
- FABRIC_MATERIAL_PRESETS.md
- GARMENT_RENDERING_IMPLEMENTATION.md
- MULTI_GARMENT_VALIDATION.md
- this report

Screenshots: `images/jeans_*.png`, `images/shorts_fitted_front.png`, `images/blouse_*.png`.

## Known limitations (all measured; none hidden by relaxed limits)
- **Jeans, Accurate:** stretch p95 over 20% in Squat (20.6%), Spin (20.8%) and the three dance clips (31.6–33.5%, deep wide plié).
- **Shorts, Accurate:** Dance mandiya stretch 26.0%; Spin penetrating fraction 2.5% (depth within limit).
- **Interactive results:** jeans 2/11, shorts 6/11, blouse 7/11, set-in tee 8/11 (reported).
- **Blouse front:** no placket overlap; the front gapes up to 27 mm between buttons.
- **Patterns:** simplified blocks from one body's measurements. Not graded and not professionally validated.
- **Fabric presets:** estimates, not calibrated.
- **Render-only details:** not simulated. The fly, pockets and placket overlap are visual only.
