# AGENTS.md: engineering guide for coding agents

This is the canonical guidance for any coding agent (Claude, Codex, Copilot, others) working in this repository. `CLAUDE.md` and `.github/copilot-instructions.md` only point here.

For the current technical state, read [`docs/engineering/PROJECT_STATE.md`](docs/engineering/PROJECT_STATE.md). For the documentation map, read [`docs/README.md`](docs/README.md).

## 1. What this project is
CLO3D Atelier is a CLO3D-inspired garment design and cloth simulation workstation:
- **Native C++20 / OpenGL / ImGui desktop app:** pattern construction, sewing and fitting, an SMPL-compatible animated avatar, CPU and GPU XPBD cloth, and garment rendering.
- **Python FastAPI + LangGraph control plane:** the AI copilot, CAD and production tools.

It is an engineering prototype, not a validated replacement for commercial CLO3D. Fabric presets are **estimated**, not calibrated.

## 2. Architecture (actual)
| Area | Where | Notes |
|---|---|---|
| Desktop app | `apps/desktop/src/main.cpp` (startup, CLI flags), `AppShell.cpp/.h` (ImGui workspaces, Character & Garment Studio tabs incl. Outfit), `SimulationSession.h` (avatar, collider, garment, fitting, background outfit build), `ViewportRenderer.h` (draw passes) | UI never advances solvers itself |
| Avatar / skeleton | `cpp/avatar/SmplAsset.h` (SMPL data from `data/avatars/smpl/`), `CharacterRig.h` (24 joints), `MotionController.h` (clips, crossfade, LBS + SMPL pose correctives), `BodyLandmarks.h` (measurements for sizing) | Pose correctives use `posedirs_207_f16.bin` |
| Motions | `data/motions/zdecn/*.smplmotion` (11 clips), `cpp/avatar/SmplMotionClip.h`, `tools/export_zdecn_motions.py`; built-in procedural clips; BVH import (`BvhImporter.h`) | |
| CPU cloth | `cpp/physics/XPBDClothSolver.h`, `XPBDConstraints.h` (stretch, bending, sewing, point-triangle attachment), `ClothTriangleCollision.h` (triangle layer / self-collision) | Optional hooks are empty by default |
| GPU cloth | `cpp/physics/GPUXPBDClothSolver.h`, `cpp/shaders/cloth/*.comp` | Legacy shell garment only; no GPU deforming-body collision |
| Body collision | `cpp/scene/DeformableBodyCollider.h`, `cpp/fitting/BodyColliderSetup.h` | Overlap-aware (arm-in-torso culling) |
| Garment simulation | `cpp/fitting/GarmentSimulation.h` | Sew, fit, step; attachments (body: classic / framed; cloth: kinematic); layers; per-triangle materials |
| Patterns | `cpp/pattern/*PatternGenerator.h` (tee, set-in tee, blouse, saree blouse, skirts, trousers, petticoat) | |
| Garment factories | `cpp/fitting/AvatarGarments.h` (`GarmentKind`), `BlouseGarments.h`, `TrouserGarments.h`, `SareeBlouseGarments.h`, `PetticoatGarments.h`, `FabricPresets.h` | |
| Draping | `cpp/garment/SareeFabric.h`, `cpp/fitting/DrapePrimitives.h`, `SareeDrape.h` (Nivi / Kandyan-inspired / Custom), `DrapedTextile.h` (dupatta, shawl), `SareeOutfit.h` (layered outfit, JSON v1/v2), `OutfitBuildJob.h` | |
| Rendering | `cpp/rendering/RenderPipeline.h`, `ClothRenderer.h`, `CharacterShaders.h` (skin and cloth, saree pattern engine), `SareeDesign.h` | Physics and render state are separate |
| Python backend | `python/api/main.py` (FastAPI); canonical agent path `python/graph/agent_graph.py` → `python/agent/langgraph_agent.py` | Tests in `python/tests`, `tests/`; do not add a parallel agent service |
| Tests | `cpp/*/tests/*.cpp` registered in each `cpp/*/CMakeLists.txt`; motion harnesses `cpp/fitting/tests/MotionClothHarness.h`, `SareeMotionHarness.h`; `desktop_smoke` in `apps/desktop/CMakeLists.txt` | |

## 3. Build and verify (Windows, MinGW-w64, verified)
```powershell
cmake -S . -B build            # or: cmake --preset mingw
cmake --build build -j 6
ctest --test-dir build -E test_backend_client_live_server --timeout 6000 -j 3
```
- **Full suite:** about an hour. The saree motion tests alone take 20–30 min each.
- **Live-server test:** `test_backend_client_live_server` is registered `DISABLED` (it needs a running backend).
- **Focused tests:** `ctest --test-dir build -R test_saree_outfit --output-on-failure` (any name from `ctest --test-dir build -N`).
- **Desktop smoke:** `build/apps/desktop/clo3d_desktop.exe --smoke-frames 3 --wait-fit --view3d` (CTest `desktop_smoke`).
- **Screenshots:** add `--garment saree|kandyan|dupatta|shawl|blouse|jeans|… --camera front|back --screenshot FILE.png`. All flags are listed at the top of `apps/desktop/src/main.cpp`.
- **Python:** `pip install -e .[test]`, then with `PYTHONPATH` set to the repository root and `CLO3D_LLM_MODE=mock`, run `pytest python/tests tests`.
- **Windows relinking:** do not rebuild while `clo3d_desktop.exe` or a test executable is running, because the link fails.

## 4. Mandatory rules
1. **Inspect before changing.** Read the live call path. Phase reports describe history, not proof that code is wired.
2. **Preserve verified behaviour.** New behaviour is opt-in with defaults that reproduce the old results (see the `layerSplit`, `materials`, `collision`, `framedBandAttachment` and contact-hook patterns).
3. **Do not change XPBD equations, solver defaults, tolerances, garment dimensions or collision thresholds** without a separately justified, measured change.
4. **Never weaken tests or limits.** Waivers in motion tests name one metric each, and only for a measured exceedance. Remove a waiver only when the strict limit passes.
5. **Never invent results.** Report the actual command, exit code and numbers. A running test is not a passing test.
6. **Cloth validation measures every frame** of every clip (see the harnesses).
7. **Report limitations honestly**, in code comments and in `docs/engineering/`.
8. **Keep CPU and GPU solver paths separate.** No GPU deforming-body collision without validation.
9. **Keep physics state and render state separate.** Decoration such as `SareeDesign` is render-only.
10. **Assets and licences:**
    - Keep `data/` licence notes.
    - SMPL data is under the SMPL Model License (non-commercial unless licensed); see `data/avatars/smpl/README.md`.
    - Add no unlicensed assets.
11. **Profile before optimising.** Add no heavyweight dependencies.
12. **Preserve history.** Do not delete engineering reports, screenshots or legacy implementations used for comparison. Legacy saree outfits (format v1) must keep reproducing their results.
13. **No large reorganisations of the source tree.** Keep diffs minimal.

## 5. Where to look first
- Current state, open problems and next steps: `docs/engineering/PROJECT_STATE.md`.
- Saree, draping and layered outfits: `docs/engineering/TEXTILE_DRAPING_ARCHITECTURE.md`, `GENERALIZED_DRAPING_VALIDATION.md`.
- Garment / motion validation: `docs/engineering/ZDECN_MOTION_CLOTH_VALIDATION.md`, `MULTI_GARMENT_VALIDATION.md`.
- Repository hygiene decisions: `docs/engineering/REPOSITORY_CLEANUP_REPORT.md`.
