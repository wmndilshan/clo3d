# Current Architecture Audit

Date: 2026-11-01

## Executive assessment

The project is an **engineering-grade research prototype**. It has a real
C++20/MinGW build, a usable native desktop shell, an explicit CPU/GPU solver
split, a governed FastAPI/LangGraph control plane, licensed runtime assets,
and meaningful geometry/physics tests. It is not production-ready because
physical fabric validation, long-term persistence, advanced CAD booleans,
vision reconstruction, GPU portability, and complete end-to-end engine wiring
remain incomplete.

## Verified runtime inventory

| Area | Current implementation | Evidence |
|---|---|---|
| Desktop entrypoint | `apps/desktop/src/main.cpp` and `AppShell.cpp` | CMake target `clo3d_desktop` |
| CPU cloth | `cpp/physics/XPBDClothSolver.h` | `test_xpbd_cloth`, desktop step path |
| GPU cloth | `cpp/physics/GPUXPBDClothSolver.h` + `cpp/shaders/cloth` | GPU tests and runtime availability gate |
| Geometry | `cpp/geometry` | triangulation, OBJ import, mesh-distance tests |
| Garments/patterns | `cpp/garment`, `cpp/pattern` | generators and garment simulation tests |
| Avatar | `data/avatars/antonia-low.obj` | licensed asset, importer path in `main.cpp` |
| Rendering | `cpp/rendering`, `AppShell::renderSceneOverlay` | OpenGL buffer/shader path |
| Agent API | `python/api/main.py` | FastAPI routes and security tests |
| Agent orchestration | `python/graph/agent_graph.py` → `python/agent/langgraph_agent.py` | LangGraph tests |
| Python tests | `python/tests`, `tests` | pytest configuration in `pyproject.toml` |
| C++ tests | subsystem `tests/` directories | CTest registration in CMake |

## Findings

### HIGH — application integration files are oversized

`apps/desktop/src/main.cpp` and `apps/desktop/src/AppShell.cpp` combine
lifecycle, UI composition, simulation control, rendering integration, and
backend status presentation. This increases compile time and makes isolated
testing difficult. Split in a later stage into application bootstrap,
viewport controller, simulation session, and workspace panels. Do not change
solver defaults during that split.

### HIGH — research diagnostics share a CMake block with regression tests

`cpp/physics/CMakeLists.txt` builds many diagnostic and benchmark executables
beside tests. The comments distinguish them, but the directory structure does
not. Move only through a staged CMake source-list change after checking every
report/script reference; do not delete evidence.

### MEDIUM — header-only target model increases coupling

Most C++ subsystem libraries are `INTERFACE` targets and expose headers
directly. This is appropriate for small value types but makes large solver,
rendering, and calibration headers expensive to compile and weakens API
ownership. Introduce compiled translation units incrementally around rendering
and calibration, preserving public headers and numerical behavior.

### MEDIUM — dependency reproducibility is partial

The project pins C++ dependency versions/tags and pins ImGui to a commit URL,
but still requires network access during a fresh configure and does not lock a
complete toolchain/container. Python versions are declared in the workflow but
not locked by a generated lock file. Treat `CMakePresets.json`, CI, and
`pyproject.toml` as the reproducibility contract and add artifact caching in a
future change.

### MEDIUM — current rendering is a preview renderer, not a production PBR path

`cpp/rendering/RenderPipeline.h` contains inline shader source and a compact
clip-space transform. It is useful for live preview and smoke testing but does
not yet provide a camera abstraction, material texture pipeline, or robust
lighting/shadow system. It must not be described as production PBR.

### LOW — historical documentation can be mistaken for current status

`docs/quality` contains phase-era assessments that describe superseded code
paths. They are valuable history, so they remain. This document and the
architecture directory are the current implementation-oriented source of
truth.

## Protected research limitations

The following are intentionally not upgraded by this audit: GPU fixed-point
precision concerns, GPU sphere-collision ordering findings, GPU mesh collision
status, MV-Fashion validation status, conditional CPU contact approval, the
compiler discrepancy investigation, and the non-global uniqueness status of
the skirt reference. These remain research claims requiring their original
evidence.

## Implemented in this audit

- Added current architecture, module, dependency, data-flow, repository,
  development, contribution, and decision documents.
- Corrected the root README to remove the deleted `python/ai` path.
- Documented the canonical LangGraph path and the intentional preservation of
  historical research artifacts.
- No XPBD formulation, solver default, numerical threshold, fixed-point scale,
  or scientific result was changed.

## Verification snapshot

- `cmake --preset mingw`: passed.
- `cmake --build build -j 4`: passed for all configured targets.
- Full Python suite: **462 passed**, 59 deprecation warnings, 4m01s.
- Full CTest started 22 tests. The verified results included GPU context,
  GPU solver, CPU/GPU parity, shader-failure, spatial-convergence, long-run,
  zero-copy, and digital-twin tests passing. The run also exposed existing
  failures in the triangle-mesh-distance expectation, four calibration-related
  tests, and was stopped during the long orthotropic calibration test. This is
  not reported as a clean CTest pass.
- The focused desktop/native smoke test launched `clo3d_desktop.exe` and the
  targeted geometry/XPBD/GPU subset passed before this audit.

The calibration failures are intentionally not “fixed” by changing assertions
or scientific thresholds. They require a separate numerical/runtime
investigation.

## Recommended milestones

1. Split desktop integration behind a `SimulationSession` and `ViewportRenderer`
   without changing solver behavior.
2. Separate physics unit tests, integration tests, diagnostics, and benchmarks
   in CMake while retaining compatibility paths for historical reports.
3. Add a real camera/material abstraction and GPU capability diagnostics.
4. Replace heuristic/placeholder CAD and vision operations only with explicit
   implementations and independent fixtures.
5. Add persistent project/session storage and a reproducible dependency cache.
