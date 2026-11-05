# GPU Reliability Status

## Current architecture

`GPUXPBDClothSolver` owns OpenGL compute resources and SSBOs. Compute shaders
live under `cpp/shaders/cloth`. `ClothRenderer` consumes the GPU position and
normal buffers through the zero-copy path when the user explicitly selects the
GPU backend. CPU and GPU execution remain separate.

## Verified in this milestone

- GPU context probe passed.
- GPU XPBD solver test passed.
- CPU/GPU parity test passed.
- Spatial convergence and GPU parity test passed, after a long 141.13 second
  run.
- GPU long-run stability, zero-copy, and digital-twin tests passed.

These results are test-scene evidence only, not physical validation.

## Open investigations

| Issue | Current status | Required evidence |
|---|---|---|
| fixed-point precision | acceptance criterion remains unmet | GPU model/driver, scale sweep, error distribution, repeated runs |
| sphere collision ordering | verified defect remains open | minimal shader ordering reproducer and corrected-vs-baseline trace |
| memory synchronization | guarded by explicit barriers, requires stress validation | SSBO binding/barrier trace and repeated frame stress |
| process memory growth | unresolved | long-run private-byte/VRAM measurements with resource lifecycle markers |
| capability detection | context probe exists | record vendor, renderer, version, compute extensions, and selected backend |
| GPU mesh collision | **NO-GO** | do not implement until prerequisites are independently demonstrated |

## Rules

Do not change production fixed-point scale, iteration defaults, collision
ordering, or GPU mesh collision status in this milestone. Every experiment
must record shader revision, bindings, precision, iterations, timestep, GPU
identity, driver, and OpenGL version.
