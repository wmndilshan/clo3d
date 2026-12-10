# GPU backend: architecture decision record (2026-11-23)

**Status:** proposed. Needs approval. No code was removed, disabled or rewritten.

**Context documents:**
- [`GPU_CPU_SOLVER_VERIFICATION.md`](GPU_CPU_SOLVER_VERIFICATION.md) section 3: the inventory, the feature matrix and the controlled comparison;
- [`ACCEPTANCE_METRIC_INTEGRITY_AND_VALIDATION_READINESS.md`](ACCEPTANCE_METRIC_INTEGRITY_AND_VALIDATION_READINESS.md) section H.

## 1. Current state (verified 2026-11-22/23)

| Aspect | Finding | Source |
|---|---|---|
| Implementation | `GPUXPBDClothSolver` (`cpp/physics/GPUXPBDClothSolver.h`, 1,264 lines) and 7 compute shaders (`cpp/shaders/cloth/*.comp`, 856 lines). Relaxed Jacobi, fixed-point int32 atomic accumulation (1e7 quanta per m) | Source |
| Features | Linear, nonlinear and orthotropic distance constraints; finite-difference bending; a single-sphere collider | Feature matrix, section 3.3 |
| Missing | Self-collision, friction, seams (sewing), attachments and tethers, skinned mesh-body collision (`DeformableBodyCollider`), triangle contacts | Feature matrix |
| Production call site | One: `apps/desktop/src/SimulationSession.h:69`, only for `GarmentKind::LegacyShell`. It runs only when `useGPUBackend_` (default **false**) is switched on in the UI and `init` succeeded. No body collision is set there | Source |
| Other users | 13 registered tests (GPU unit, parity, shader failure, zero-copy, long-run, spatial convergence, digital-twin end-to-end, orthotropic, wave 5), plus 3 benchmarks and 3 diagnostics. No garment motion test and no acceptance gate uses the GPU | `CMakeLists.txt`, suite log |
| Kernel correctness | Distance kernel within its derived bound (error/bound 0.93). Bending agrees within 1.5e-4 relative for θ ≥ 0.01 rad | `test_gpu_cpu_feature_parity` |
| System parity | Not established. At 6 iterations, stretch p95 is 7.1% on the GPU against 0.65% on the CPU (ribbon), and 11.2% against 0.08% (patch). In contact the difference does not shrink with iterations | Same |
| Determinism | Bitwise repeatable on each backend | Same |
| Hardware | Verified on Intel HD Graphics 530 (OpenGL 4.3, GLSL 4.30) only. Needs OpenGL 4.3 compute, which is not available on macOS | Environment |
| Performance | See section 3. The benchmark compares unequal workloads, so it is not a like-for-like garment comparison | `benchmark_gpu_cpu_perf` |

## 2. Options

| Criterion | A. Keep as experimental legacy-shell backend | B. Deprecate the GPU simulation path | C. Complete GPU garment solver with feature parity |
|---|---|---|---|
| Users and call sites | Unchanged: one opt-in UI toggle on a demo garment | The UI toggle and the legacy-shell branch would go; the tests would be retired or archived | All garments, eventually the motion gates |
| Product benefit | None measurable for sewn garments, which cannot use it | Removes a misleading "GPU XPBD" option from the UI | Potential speed-up for large garments, once the features exist |
| Feature coverage | Partial; no garment features | — | Requires self-collision, friction, sewing, attachments, a skinned-mesh BVH or SDF on the GPU, and triangle contacts |
| Numerical parity | Not required, and must be labelled as such | — | Bit parity is impossible (Jacobi against Gauss-Seidel, atomics, GLSL precision). It needs a new acceptance basis: the same physical acceptance gates, with their own baselines, and a cross-backend tolerance study |
| Maintenance cost | Low to moderate: 13 tests, about 25 min of suite time, shader compatibility per driver | Lowest | High: a second solver to keep equivalent in features and validated in behaviour |
| Testing burden | As now. Tests must keep skipping (exit 125), never passing, without a GPU | Reduced | Every garment gate doubled, plus GPU-specific contact and seam tests |
| Hardware support | OpenGL 4.3 compute only | — | Portability decision needed (OpenGL 4.3, Vulkan or CUDA). Not available on macOS with OpenGL |
| Future relevance | Low | — | Depends on product goals: real-time preview of large garments |
| Effort | None | Small, but a removal requires approval | Large: several engineer-months for features alone, before validation |
| Risks | Users read "GPU XPBD" as equivalent to the CPU solver | Losing kernel work (fixed-point accumulation, validated kernels) that a future solver could reuse | Two diverging physics engines; acceptance results that depend on the backend |

## 3. Performance evidence

`benchmark_gpu_cpu_perf` (build-main-post-merge, Intel HD 530, run 2026-11-23 on an otherwise idle machine) is listed in [`ACCEPTANCE_METRIC_INTEGRITY_AND_VALIDATION_READINESS.md`](ACCEPTANCE_METRIC_INTEGRITY_AND_VALIDATION_READINESS.md) section H.2. The benchmark runs both solvers on a plain grid with no body, no self-collision and no seams. The CPU solver in a garment does considerably more work per step: collision, self-collision, sewing and friction. A per-step ratio from this benchmark is therefore **not** a garment speed-up estimate.

## 4. Recommendation

**Option A now, with labelling; decide between B and C as a product question.**

1. Keep the GPU solver as an **experimental backend for the legacy shell only**.
2. Label it as experimental and non-equivalent in the UI, and keep it off by default. A UI text change needs approval and was not made.
3. Keep the kernel-level verification (`test_gpu_cpu_feature_parity`) as the regression guard for the kernels.
4. Do not extend acceptance claims to the GPU.
5. Do not start option C unless a product requirement exists (for example interactive preview above 10k particles) **and** a GPU-specific acceptance basis is agreed first.

Option C reuses the validated kernels, but the missing features are the hard part: contact, friction, sewing and self-collision ordering.

Choose option B if no such requirement appears within a defined horizon. B keeps the kernel tests and shaders in history (version control) and removes the UI path.

## 5. Unresolved questions

- Is there a product requirement for GPU simulation, and at what particle count and frame rate?
- Which GPU API, if any (OpenGL 4.3 compute excludes macOS)?
- What acceptance basis would a GPU garment solver need: the same thresholds with their own baselines, or a cross-backend tolerance?
- Should the UI toggle be removed or relabelled now?
