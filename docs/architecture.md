# CLO3D Platform Architecture

## System Overview
CLO3D is built on a decoupled architecture separating the **C++ Desktop Editor** (which retains canonical 3D state, geometry, pattern topology, and rendering resources) and the **Python AI Orchestrator Backend** (handling intent understanding, planning, tool schemas, and background simulation jobs).

## Communication Protocol
- C++ Client communicates with Python Backend over HTTP REST (`/api/v1/tools/execute`, `/api/v1/agent/request`) and WebSockets (`/ws/session`).
- The LLM never directly mutates C++ memory or raw OpenGL objects. All operations flow through strongly-typed, schema-validated tools.

## Subsystem Layers
1. **Core / Types**: Strong `Id<Tag>` types, Logger, and aggregate `AppState`.
2. **Geometry**: Math primitives, `Polygon2D`, `Triangulation`, `GarmentMesh`.
3. **Garment Domain**: `Garment`, `Panel`, `Seam`, `FabricMaterial`.
4. **Pattern System**: 2D pattern editing, control points.
5. **Scene Graph**: Camera, Human Body reference avatar.
6. **Rendering Layer**: OpenGL 3.3+ / 4.1 Core VAO/VBO management via GLAD and Dear ImGui Docking UI.
7. **Command System**: Undo/Redo pattern via `ICommand` & `CommandHistory`.
8. **Tool Registry**: Safety execution boundary.
9. **Serialization / Export**: Native `.garment` project format and `.obj` mesh exporter.
10. **Physics — Cloth Solver**: `cpp/physics/XPBDClothSolver.h` (CPU, Gauss-Seidel) and
    `cpp/physics/GPUXPBDClothSolver.h` (GPU, parallel Jacobi via OpenGL 4.3 compute
    shaders in `cpp/shaders/cloth/`) both implement compliance-based XPBD
    (Macklin/Müller/Chentanez). This is a stricter OpenGL requirement (4.3 core +
    `GL_ARB_compute_shader`) than the 3.3+/4.1 stated for the general rendering
    layer above. `main.cpp` steps both solvers every frame; only the generic
    isotropic material path is currently wired to the live app - the orthotropic
    (warp/weft/shear, nonlinear tensile curve) material model is real and tested
    but is presently a library/benchmark-only capability, not reachable from the
    desktop app's garment/material pipeline. See `cpp/physics/FabricCalibration*.h`
    for the (not physically validated - see those files' own status gates)
    fabric calibration/benchmark infrastructure.
