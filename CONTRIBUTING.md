# Contributing

The detailed policy is in [`docs/development/CONTRIBUTING.md`](docs/development/CONTRIBUTING.md) and [`docs/development/BUILD_AND_TEST.md`](docs/development/BUILD_AND_TEST.md). Engineering rules for humans and agents alike are in [`AGENTS.md`](AGENTS.md). This page is the checklist.

## Environment
- Windows, MinGW-w64 GCC (C++20), CMake ≥ 3.22, MinGW Makefiles (`cmake --preset mingw` or `cmake -S . -B build`).
- Python 3.12 for the backend (`pip install -e .[test]`).
- Line endings are LF (`.gitattributes`); formatting defaults are in `.editorconfig`. Apply them to the lines you change, and do not reformat whole files.

## Code organisation
- **Engine modules** live in `cpp/<module>/`, mostly as headers in the `clo3d` namespace. Each module has a CMake interface target `clo3d_<module>` and tests in `cpp/<module>/tests/`, registered in that module's `CMakeLists.txt` with a timeout.
- **Dependency direction:** the UI (`apps/desktop`) and the API (`python/api`) depend on domain code. Solver, garment and pattern code must not depend on ImGui or FastAPI.
- **Physics vs render state:** physics parameters live in `ClothSimSettings` and the fabric presets; render parameters in `FabricRenderMaterial`; decoration in `SareeDesign`. Do not mix them.
- **New behaviour is opt-in:** defaults must reproduce the existing results, and the existing garments must stay bit-identical where they were before.

## Tests and benchmarks
- Add a focused regression test for every behaviour change, and register it in CMake.
- Cloth validation measures every frame. Never raise a limit or add a waiver to make a test pass. A waiver names one metric of one clip and only records a measured exceedance.
- Report measured numbers with the command that produced them. Benchmarks must state the machine conditions (for example, parallel runs).

## Documentation
- Record engineering decisions, measurements and limitations under `docs/engineering/`, and link them from `docs/README.md`.
- Keep historical reports. Mark superseded ones instead of deleting them.
- Keep screenshots as real captures from the running application (`docs/engineering/images/`).

## Assets
Add assets only with a documented licence in `data/`. The SMPL data is under the SMPL Model License (`data/avatars/smpl/README.md`); the Antonia mesh is CC0.

## Readiness checklist
- [ ] Configure and build succeed (`cmake --build build -j 6`).
- [ ] Relevant focused tests pass; the full suite has been run, or its absence is stated.
- [ ] Python tests pass if Python changed.
- [ ] Desktop smoke test passes if the desktop app changed (`clo3d_desktop.exe --smoke-frames 3 --wait-fit --view3d`).
- [ ] No solver equations, defaults, thresholds or test limits changed without a measured justification.
- [ ] Documentation updated: `PROJECT_STATE.md` if the state changed.
- [ ] No build outputs, logs, secrets or local settings staged (`git status --short`).
