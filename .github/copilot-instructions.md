# Copilot instructions

Follow **[AGENTS.md](../AGENTS.md)**, the canonical engineering guidance for this repository; the current state is in
[docs/engineering/PROJECT_STATE.md](../docs/engineering/PROJECT_STATE.md).

Short version for completions and chat:
- C++20, header-mostly modules under `cpp/`, 4-space indentation, `clo3d` namespace; CMake targets per `cpp/*/CMakeLists.txt`.
- Do not change XPBD equations, solver defaults, collision thresholds, garment dimensions or test limits.
- New behaviour must be opt-in with defaults that reproduce existing results; add a focused test and register it in CMake.
- Never present estimated fabric presets as calibrated, and never claim test results that were not run.
