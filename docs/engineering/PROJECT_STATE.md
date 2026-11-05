# Project State (2026-11-06)

The central technical state of CLO3D Atelier. Engineering rules are in [`AGENTS.md`](../../AGENTS.md); the documentation map is in [`docs/README.md`](../README.md).

## 1. Build and test status
| | Result | Evidence |
|---|---|---|
| Last confirmed full suite | **42/42 passed** (2026-11-05, saree milestone), `ctest --test-dir build -E test_backend_client_live_server --timeout 6000 -j 3`, rc = 0, 3390 s | `SAREE_FINAL_IMPLEMENTATION_REPORT.md` |
| Generalized-draping changes (2026-11-06) | 47 tests registered (5 new); configure rc = 0, build rc = 0; **full CTest run: see §6** | `REPOSITORY_CLEANUP_REPORT.md` §13 |
| Live-server test | `test_backend_client_live_server` is registered `DISABLED` (needs a running backend) | `cpp/network/CMakeLists.txt` |

## 2. Capabilities
**Garments** (`GarmentKind`, `cpp/fitting/AvatarGarments.h`):
- fitted tee;
- set-in-sleeve tee;
- women's blouse;
- jeans;
- denim shorts;
- revised half-circle skirt;
- A-line skirt (reference);
- legacy pinned shell;
- saree blouse (classic, elbow, sleeveless, princess-seam);
- saree outfit (blouse + petticoat + continuous saree, optional dupatta or shawl).

All are sewn from real pattern pieces except the legacy shell, the saree and the accessories (unstitched textiles).

**Avatar:**
- SMPL neutral body from ZD_ECN.
- 24 joints with authored LBS weights.
- SMPL pose correctives (`posedirs_207_f16.bin`).
- Overlap-aware body collider.

**Motions:**
- 11 ZD_ECN clips: walk, jump, squat, spin, dance step, Dance mandiya, dance turn, moonwalk, pop hits, pose point, toe stand.
- Built-in procedural clips (Idle and others).
- BVH import.

**Cloth (CPU XPBD):**
- Stretch, bending and sewing constraints.
- Particle self-collision.
- Overlap-aware body collision with friction.
- Body attachments: classic and framed (exact local-frame offset).
- Kinematic cloth-to-cloth attachments; two-way point–triangle constraint (opt-in).
- Triangle layer collision: edges, vertices, continuous crossing test.
- Triangle self-collision (vertex–triangle and edge–edge; opt-in, off for the saree).
- Per-triangle materials.

**GPU XPBD:** compute shaders, parity-tested against the CPU solver. Used for the legacy shell only.

**Saree and draping:**
- Continuous 5 × 0.95 m fabric with UVs in metres.
- Nivi, Kandyan-inspired (project-defined approximation) and Custom drapes.
- Accordion pleats in motion; knife and box pleat geometry.
- Petticoat underlayer; tuck on the petticoat (Nivi) or the body (framed, Kandyan).
- Pallu pin on the body.
- Layered outfit (format v2) and legacy outfit (format v1).
- Dupatta and shawl from data-driven definitions.
- Background outfit build with progress and cancellation.

**Rendering:**
- Skin shader.
- Cloth shader with weave and sheen.
- Saree pattern engine (5 families, borders, pallu, zari).
- Per-layer materials.
- Pattern inspection and layer inspection.
- Render-only garment details.

## 3. Latest validation (Accurate, every frame)
Source: `GENERALIZED_DRAPING_VALIDATION.md`.
- **Saree, 16 primary cases (8 motions × 2 drapes):** 5 within every limit, against 3 before.
- **Exceedances now:** tuck stretch 0 (was 10), blouse seam gap 0 (was 2), saree stretch p95 8, under-blouse 6.
- **Waivers:** 11, each listed per metric in `cpp/fitting/tests/test_saree_motion_cloth.cpp`.
- **Interactive quality (4 substeps):** within every limit in Idle only, for both drapes. Reported, not gated.
- **Dupatta:** within in Idle, Walk and Spin.
- **Shawl:** within in Idle and Walk; slides around the arms in Spin.
- **Other garments:** results in `ZDECN_MOTION_CLOTH_VALIDATION.md` and `MULTI_GARMENT_VALIDATION.md`; tests `test_*_motion_cloth`.

## 4. Known limitations (unresolved)
**Cloth physics**
- **Saree self-collision:** implemented but off by default. With 6 Gauss–Seidel iterations it raises stretch and under-blouse counts (`CONTINUOUS_CLOTH_SELF_COLLISION.md`).
- **Pleat stack:** about 14.3 cm thick after settling, thicker than legacy's 10.6 cm (`PLEAT_AND_PALLU_STABILITY.md`).
- **Speed spikes:** isolated 74–83 m/s particle peaks in Dance mandiya and Dance turn are unexplained. The fast-particle counts there are the pleat hem swinging.
- **Petticoat load:** the petticoat supports the tuck kinematically and does not carry the saree's weight (`PETTICOAT_AND_SAREE_TUCK.md`).
- **Under-blouse metric:** counts concentrate where the blouse bridges body concavities. The metric is unchanged (`SAREE_LAYER_COLLISION.md`).
- **Knife and box pleats:** motion behaviour not validated.
- **One validated body:** synthetic proportions test pattern regeneration only.

**Performance and desktop**
- **Step time:** the saree outfit settles on the main thread (incremental, 30 ms per frame). Accurate steps cost about 370–550 ms per frame for the saree outfits and about 270 ms for legacy.
- **GPU path:** no GPU deforming-body collision; the GPU solver is used for the legacy shell only.

**Python backend**
- `langgraph` is unpinned (`>=0.2.0`) and there is no lockfile.

## 5. Recommended next work
1. Contact-aware solve (more iterations or a dedicated contact pass, plus layer friction), so saree self-collision can be enabled. This would also address the pleat stack thickness.
2. Under-blouse: blouse fit into body concavities, or a triangle-side metric as a documented, separate metric.
3. Two-way petticoat load path that is stable at large offsets.
4. Isolate the single-particle speed spikes (tuck boundary vs body projection).
5. Validate knife and box pleats under motion; pin the shawl more robustly.
6. Move the settle off the main thread.

## 6. Running / unverified at the time of writing
When this file was written (2026-11-06), the full CTest run for the generalized-draping changes was still running in `build/`. Its final result is recorded in `REPOSITORY_CLEANUP_REPORT.md` §13 once complete. Until then the 2026-11-06 changes are verified only by:
- the focused runs listed in `GENERALIZED_DRAPING_VALIDATION.md`;
- `test_cloth_triangle_collision`, `test_saree_outfit`, `test_draped_textiles`, `test_body_measurements` and `test_layered_outfit` (petticoat, format and materials sections only), each run individually and passed.

`PHASE_FINAL_IMPLEMENTATION_REPORT.md` (the generalized-draping phase report) is not yet written; it depends on that run.
