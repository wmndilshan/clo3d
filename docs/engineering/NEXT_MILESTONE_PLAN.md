# Next Engineering Milestone Plan

## Objective

Improve desktop maintainability and simulation reliability without changing
verified XPBD behavior, GPU defaults, research status, or the existing C++
subsystem layout.

## Completed in this milestone

1. Re-verified the live architecture and canonical LangGraph path.
2. Added `SimulationSession` for desktop simulation-domain ownership.
3. Added `ViewportRenderer` for OpenGL scene ownership and render passes.
4. Kept `AppShell` responsible for ImGui composition and controls.
5. Removed duplicate shader-path compile definitions from the physics CMake
   target list.
6. Reproduced and documented CTest failures without weakening assertions.

## Deliberately deferred

- CPU contact constraints: design and analytical acceptance plan only.
- Complete panel sewing/assembly builder: design only.
- GPU fixed-point changes, sphere-collision ordering changes, GPU mesh
  collision, and memory-growth fixes: investigation only.
- Large PBR renderer rewrite and wholesale directory migration.

## Next sequence

1. Fix and independently reproduce the calibration-test runtime failures.
2. Add analytical contact constraints in an isolated module and tests.
3. Introduce explicit panel boundary/sewing data structures.
4. Split physics diagnostics from CTest regression targets in CMake without
   moving or deleting research evidence.
5. Add camera/resource capability diagnostics to the preview renderer.
6. Establish a locked Python environment and cached C++ dependency workflow.
