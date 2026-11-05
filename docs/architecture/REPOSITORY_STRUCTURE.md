# Repository Structure

## Current structure

```text
apps/desktop/              native workstation application
cpp/<subsystem>/           C++ domain and backend headers/tests
cpp/shaders/               OpenGL compute shader sources
data/                      vendored avatar and fabric fixtures
python/<subsystem>/        API, LangGraph, CAD, ML, vision, and tools
tests/                     cross-cutting Python security/integration tests
docs/                      current architecture plus historical research
artifacts/                 small runtime/test artifacts
build/                     generated CMake output (ignored)
```

## Assessment

The top-level split is serviceable and should be preserved. A wholesale move
to a new `core/` tree would create include-path churn without improving the
current runtime boundary. The most valuable structural rules are:

- keep maintained source under `apps`, `cpp`, and `python`;
- keep generated output under `build`, `artifacts`, or ignored caches;
- keep vendored/licensed assets under `data` with provenance;
- keep historical phase reports, benchmark inputs, and numerical outputs
  immutable unless a new result supersedes them explicitly;
- keep production regression tests distinguishable from diagnostics and
  benchmarks.

## Safe next structural stage

The next refactor should introduce `cpp/physics/tests/unit`,
`cpp/physics/tests/integration`, and `cpp/physics/experiments` using CMake
source lists, without deleting or rewriting existing research files. The
current audit does not move them because their paths are referenced by
historical reports and some are intentionally diagnostic-only.
