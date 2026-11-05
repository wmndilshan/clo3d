# CLO3D Atelier

A CLO3D-inspired garment design and cloth-simulation workstation. It has two parts:
- a native C++20 / OpenGL / Dear ImGui desktop app for pattern construction, sewing and fitting, an animated SMPL-compatible avatar, CPU and GPU XPBD cloth, and garment rendering;
- a Python FastAPI + LangGraph control plane for the governed AI copilot, CAD and production tools.

This is a strong engineering prototype, **not** a validated replacement for commercial CLO3D. Fabric presets are **estimated** simulation settings, not calibrated measurements. Validation results and open problems are documented, not hidden: start at [`docs/engineering/PROJECT_STATE.md`](docs/engineering/PROJECT_STATE.md).

## Capabilities
- **Garments from real pattern pieces:**
  - set-in-sleeve and fitted tees;
  - women's blouse;
  - jeans and denim shorts;
  - half-circle and A-line skirts;
  - saree blouse (4 styles);
  - petticoat;
  - legacy pinned shell.
- **Unstitched textiles:** continuous saree (Nivi, Kandyan-inspired, Custom), dupatta, shawl.
- **Avatar:** SMPL neutral body (24 joints, authored LBS weights, SMPL pose correctives) with an overlap-aware body collider.
- **Motion:** 11 ZD_ECN clips (walk, jump, squat, spin, dance step, Dance mandiya, dance turn, moonwalk, pop hits, pose point, toe stand), built-in clips, BVH import.
- **Cloth:**
  - **CPU XPBD:** stretch, bending, sewing, attachments, particle and triangle collision, multi-layer outfits, per-panel materials.
  - **GPU XPBD:** compute shaders.
- **Rendering:** skin and cloth shaders, fabric presets, saree border and pallu pattern engine, render-only garment details, pattern and layer inspection.
- **Desktop workflow:** design, pattern, simulation, avatar, material, garment and outfit controls; diagnostics; background outfit build with progress and cancel.

## Repository layout
```text
apps/desktop/   Desktop app (main.cpp, AppShell, SimulationSession, ViewportRenderer)
cpp/            Engine: avatar, physics, scene, geometry, garment, pattern, fitting, rendering, shaders, network, ...
                (module tests in cpp/<module>/tests/, registered in cpp/<module>/CMakeLists.txt)
python/         FastAPI API, LangGraph agent, CAD / production / vision modules, python/tests
tests/          Python adversarial and security tests
tools/          export_zdecn_motions.py (regenerates data/motions/zdecn)
data/           Avatars (SMPL, Antonia CC0), ZD_ECN motions, fabric fixtures, schemas, with licence notes
docs/           Architecture, development guides, engineering reports and screenshots (index: docs/README.md)
```

## Prerequisites (Windows)
- MinGW-w64 GCC with C++20 support, CMake ≥ 3.22 and Git. The MinGW Makefiles generator is the verified toolchain (`CMakePresets.json`).
- An OpenGL 4.3 capable GPU for the GPU tests and desktop rendering (the GPU tests skip without one).
- Python 3.12 for the backend. Dependencies are in `pyproject.toml`.
- CMake fetches GLFW 3.4, GLM 1.0.1, Dear ImGui (pinned commit) and nlohmann/json 3.11.3 at configure time (network needed on first configure).

## Build, test, run
```powershell
cmake -S . -B build                      # or: cmake --preset mingw
cmake --build build -j 6
ctest --test-dir build -E test_backend_client_live_server --timeout 6000 -j 3
build\apps\desktop\clo3d_desktop.exe
```
- **Full suite:** about an hour; the saree motion validations alone take 20–30 min each.
- **Single test:** `ctest --test-dir build -R <name> --output-on-failure`; list the names with `ctest --test-dir build -N`.
- **Desktop smoke test:** `clo3d_desktop.exe --smoke-frames 3 --wait-fit --view3d`.
- **Garment and camera flags:** for example `--garment saree --camera front --screenshot out.png`. All flags are listed at the top of `apps/desktop/src/main.cpp`.

### Python backend
```powershell
py -3.12 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -e ".[test]"
$env:PYTHONPATH = (Get-Location).Path
$env:CLO3D_LLM_MODE = "mock"             # offline; openai | gemini | deepseek need an API key in the environment
.\.venv\Scripts\python.exe -m pytest python/tests tests -q
.\.venv\Scripts\python.exe -m uvicorn python.api.main:app --reload --port 8000
```
Keep credentials in environment variables. `.env` files are ignored by Git.

## Saree and draping
- Continuous 5 m × 0.95 m textile with real-geometry pleats.
- Waist tuck as attachments, pallu pin, petticoat underlayer.
- Triangle layer collision, per-panel materials, UV-anchored pattern designs.
- Saved as JSON (format v2; v1 files rebuild the original outfit).

The Kandyan / Osariya-inspired drape is a project-defined approximation, not a cultural reconstruction. See `docs/engineering/TEXTILE_DRAPING_ARCHITECTURE.md` and `GENERALIZED_DRAPING_VALIDATION.md`.

## Known limitations
Summarised in `docs/engineering/PROJECT_STATE.md` §4:
- Not every motion case meets every cloth limit: 5 of 16 saree Accurate cases pass all limits.
- Saree self-collision is off by default.
- One validated body.
- Estimated fabric presets.
- GPU deforming-body collision not implemented.
- The SMPL data is under the SMPL Model License (see `data/avatars/smpl/README.md`).

## Documentation and contributing
- **Documentation index:** [`docs/README.md`](docs/README.md).
- **Coding agents:** [`AGENTS.md`](AGENTS.md).
- **Contributors:** [`CONTRIBUTING.md`](CONTRIBUTING.md).
