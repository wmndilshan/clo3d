# Implementation Report

## Changed files

### Desktop application

- `apps/desktop/src/SimulationSession.h`
  - Imports and owns avatar/body mesh, startup garment, body query, CPU XPBD,
    GPU XPBD, backend selection, simulation state, and measured step time.
  - Provides `advance()` and `resetCpuPose()` without changing solver code.
- `apps/desktop/src/ViewportRenderer.h`
  - Owns `RenderPipeline` and the OpenGL scene overlay pass.
  - Renders the avatar and cloth from a `SimulationSession` snapshot.
- `apps/desktop/src/AppShell.h/.cpp`
  - Retains UI/panel responsibilities.
  - Receives `SimulationSession` for controls and exposes overlay bounds.
- `apps/desktop/src/main.cpp`
  - Performs bootstrap/window lifecycle, constructs session/renderer, and
    delegates frame advancement/rendering.
- `cpp/physics/CMakeLists.txt`
  - Removes redundant `CLO3D_SHADER_DIR` definitions already supplied at the
    root level.

## Before and after

Before:

```text
main.cpp -> imports assets, owns solvers, advances simulation,
            owns RenderPipeline, invokes AppShell, invokes scene render
AppShell -> UI panels + scene render + solver controls
```

After:

```text
main.cpp -> lifecycle and frame orchestration
SimulationSession -> scene/garment/solver state and frame advancement
ViewportRenderer -> OpenGL resources and scene render passes
AppShell -> ImGui panels and user controls
```

The CPU and GPU solver classes remain separate execution backends. No
mathematical formulation, material default, iteration count, precision scale,
or acceptance threshold was changed.

## Verification

- Configure: `cmake --preset mingw` passed.
- Desktop build: `cmake --build build --target clo3d_desktop -j 4` passed.
- Desktop smoke launch: passed; process remained alive for four seconds.
- Focused CTest subset: 4/4 passed.
- Python suite from the preceding audit: 462 passed.
- Full CTest remains non-clean; see `TEST_FAILURE_ANALYSIS.md`.
