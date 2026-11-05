# Build and Test

## Python

```powershell
py -3.12 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -e ".[test]"
$env:PYTHONPATH = (Get-Location).Path
$env:CLO3D_LLM_MODE = "mock"
.\.venv\Scripts\python.exe -m pytest python/tests tests -q
```

`langgraph` is a required runtime dependency, not an optional test stub.

## C++

```powershell
cmake --preset mingw
cmake --build build --target clo3d_engine_cli clo3d_desktop -j 4
ctest --test-dir build --output-on-failure
```

The GPU tests may return CTest's configured skip code on machines without a
compute-capable OpenGL context. That is an environment limitation, not a
passing physics result. Run `test_gpu_context_probe` first when diagnosing
GPU availability.

## Verification policy

- A build proves compilation/linking only.
- Unit tests prove the asserted code paths only.
- Diagnostics and benchmarks are research measurements, not regression tests.
- CPU/GPU parity results must retain backend, iteration, precision, and driver
  metadata.
- Never replace a failed or skipped test with a hardcoded success.
