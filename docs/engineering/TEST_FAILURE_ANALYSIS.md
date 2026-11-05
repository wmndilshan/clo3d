# CTest Failure Analysis

This report records the full-suite run after the architecture audit. No test
was deleted, weakened, or rewritten to manufacture a pass.

## Reproduction command

```powershell
cmake --preset mingw
cmake --build build -j 4
ctest --test-dir build --output-on-failure
```

## Results observed

| Test | Result | Classification |
|---|---|---|
| `test_triangle_mesh_distance` | failed at `test_triangle_mesh_distance.cpp:217` | stale or changed mesh-weld expectation; exact measured report must be captured before changing expectation |
| `test_gpu_context_probe` | passed | environment supports the tested context |
| `test_gpu_xpbd_solver` | passed | GPU solver regression path passed |
| `test_gpu_cpu_parity` | passed | parity scenario passed under current driver |
| `test_spatial_convergence` | passed | regression passed |
| `test_spatial_convergence_gpu` | passed after 141.13s | GPU convergence path passed |
| `test_gpu_long_run_stability` | passed | long-run test passed |
| `test_gpu_zero_copy` | passed | zero-copy path passed |
| `test_gpu_digital_twin_e2e` | passed | integration scenario passed |
| `test_garment_simulation_validation` | `0xc0000139` | native runtime/entry-point failure; not a physics assertion result |
| `test_physical_calibration_benchmark` | `0xc0000139` | native runtime/entry-point failure |
| `test_fabric_calibration_benchmarks` | `0xc0000139` | native runtime/entry-point failure |
| `test_fabric_measurement_ingestion` | assertion at line 118 | specimen provenance/physical-validation gate mismatch |
| `test_fabric_calibration_readiness` | access violation after one PASS | runtime defect in readiness path |
| `test_orthotropic_xpbd_and_calibration` | interrupted during long run | incomplete result; no pass claimed |

The focused subset `test_triangulation`, `test_obj_importer`,
`test_xpbd_cloth`, and `test_gpu_cpu_parity` passed 4/4 after the desktop
changes. The full Python suite passed 462 tests.

## Required follow-up

1. Capture the actual `ObjImportResult.report` values for the human-body weld
   test and compare them with the fixture's documented topology. Do not change
   the assertion until the importer behavior is classified.
2. Inspect the dependency loader for the three `0xc0000139` executables and
   compare their DLL imports with passing physics binaries.
3. Reproduce the ingestion assertion with the exact JSON fixture and decide
   whether the record is intentionally insufficient for a physical-validation
   claim.
4. Run calibration readiness under a debugger/sanitizer equivalent and retain
   the first failing stack.
5. Run orthotropic calibration independently with a recorded duration and
   machine configuration.
