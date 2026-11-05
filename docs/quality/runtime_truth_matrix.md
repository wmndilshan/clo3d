# Runtime Truth Matrix — Phase 27

For every claim in this table: IMPLEMENTED means implementation exists,
compiles/imports, is reachable from a live entry point (desktop app main
loop or the FastAPI app), is actually executed, and has a test proving
its behavior (Phase 27 Rule 1). Updated as each wave lands; entries not
yet touched by Phase 27 retain their pre-recovery audit classification.

| Subsystem | Claim | Status | Evidence |
|---|---|---|---|
| CAD boolean ops | Union/intersect/subtract handle concave polygons correctly | **IMPLEMENTED** | `python/cad/boolean.py` (Greiner-Hormann), `tests/adversarial/test_boolean_geometry.py` (14 tests, golden hand-computed areas) |
| CAD boolean ops | Holes are supported | **NOT SUPPORTED (explicit)** | `UnsupportedGeometryError` raised, not silently corrupted — `test_05_subtract_hole_producing_case_is_explicitly_rejected` |
| Triangulation | Concave garment panels triangulate correctly | **IMPLEMENTED** | `cpp/geometry/Triangulation.h` (ear clipping), `cpp/geometry/tests/test_triangulation.cpp` (4 tests incl. reflex-vertex case), run via `ctest` |
| Sewing order | True topological sort (not dependency-count heuristic) | **IMPLEMENTED** | `python/pattern/sewing_graph.py` (Kahn's algorithm), `tests/adversarial/test_sewing_topological_sort.py` (diamond-graph + cycle-rejection tests) |
| Cloth physics — XPBD math | Compliance, Lagrange multiplier, distance/bending/sewing constraints | **IMPLEMENTED** | `cpp/physics/XPBDConstraints.h` (bending constraint added this wave), `cpp/physics/tests/test_xpbd_cloth.cpp` (7 tests) |
| Cloth physics — reachability | Solver is actually stepped by the running desktop app | **IMPLEMENTED** | `apps/desktop/src/main.cpp`: `clothSolver.step(frameDt)` called every frame when simulating; real diagnostics displayed (particle/constraint counts, measured step time via `std::chrono`, measured constraint error) |
| Cloth physics — self-collision | Particle-particle minimum-separation collision | **IMPLEMENTED** | `XPBDClothSolver::resolveSelfCollisions` (real spatial-hash broad phase), `test_self_collision_prevents_particle_interpenetration`, `test_self_collision_ignores_structurally_adjacent_particles` |
| Cloth physics — CCD | Continuous (time-of-impact) collision detection | **NOT IMPLEMENTED** | Only discrete per-substep separation exists; no swept-primitive/time-of-impact math yet |
| Cloth physics — body/avatar collision | Cloth vs. avatar mesh collision | **NOT IMPLEMENTED** | `BodySurfaceQuery` exists but is not yet connected to `XPBDClothSolver`; the cloth mesh in `main.cpp` currently falls freely with no body underneath |
| GPU compute | Any compute shader dispatch | **NOT IMPLEMENTED** | Not touched this wave (P3); `audit/07_gpu_audit.md` still accurate |
| Governance / RBAC | Live API enforces workspace/permission checks before tool execution | **IMPLEMENTED** | `python/api/main.py` + `python/graph/agent_graph.py`, `tests/security/test_agent_api_governance.py` (7 tests against live `TestClient`) |
| Optimistic locking | Server rejects stale `expected_revision` | **IMPLEMENTED** | `python/api/session_store.py`, `test_04_stale_revision_rejected_with_conflict`, `test_06_concurrent_stale_writers_only_one_succeeds` |
| Tool permission categories | READ_ONLY/MUTATING/DESTRUCTIVE enforced before execution | **IMPLEMENTED** | `python/schemas/tool_permissions.py`, `python/graph/agent_graph.py`; DESTRUCTIVE additionally requires `approved=True` |
| Job cancellation | Cancelled jobs stop and never become COMPLETED | **IMPLEMENTED** | `python/jobs/job_manager.py` (real state machine), `test_05_cancelled_job_stops_and_never_becomes_completed` |
| LLM integration | Real LLM API call | **NOT IMPLEMENTED (honest failure mode)** | `python/providers/llm_provider.py`: `get_llm_provider()` raises `LLMUnavailableError` unless `CLO3D_LLM_MODE=mock` is explicit; `GeminiProvider`/`DeepSeekProvider` raise rather than silently mock |
| Agent orchestration | Real LangGraph / conditional graph execution | **NOT IMPLEMENTED** | Not touched this wave (P3); still a linear script per `audit/09_ai_ml_reality_audit.md` |
| Desktop↔backend HTTP | Real network I/O | **NOT IMPLEMENTED (honest failure mode)** | `cpp/network/BackendClient.h`: `sendPromptAsync` now returns `{ok:false, errorMessage:...}` instead of a fabricated plan; real HTTP client still open work (P2 Step 9) |
| Differentiable rendering | Real autodiff-backed rasterizer | **NOT IMPLEMENTED** | Not touched this wave (P3); still finite-difference mislabeled as AUTODIFF per `audit/09_ai_ml_reality_audit.md` |
| Vision pipeline | Real pixel-based classification/landmarks/segmentation | **NOT IMPLEMENTED** | Not touched this wave (P3); still path-string/bbox-fraction mocks per `audit/10_vision_audit.md` |
| Temporal/video pipeline | Real video decode + cross-frame state | **NOT IMPLEMENTED** | Not touched this wave (P3) |
| Build reproducibility | Reproducible from repo instructions alone | **PARTIAL** | `CMakePresets.json` + `pyproject.toml` added; ImGui pinned to commit; still relies on a pre-warmed dependency cache / manually-installed MinGW toolchain — see `audit/21_build_reproducibility_audit.md` |
| C++ test infrastructure | Any C++ tests exist and run | **IMPLEMENTED (new this wave)** | `cpp/geometry/tests/`, `cpp/physics/tests/`, wired via `CTest`/`BUILD_TESTING`; previously 0 C++ test files existed anywhere in the repo |
| Python test suite | All tests pass, none tautological-by-construction for touched subsystems | **IMPROVED** | 320 passed / 0 failed after Wave 1 (was 305/3 at audit time); Wave 2 added 21 new real tests (boolean geometry, topological sort, live-API security) — see latest full run in `foundation_recovery_final.md` |
| Golden-task integrity | No hardcoded `passed=True` | **NOT YET ADDRESSED** | P2 Step 18, not touched this wave; `audit/18_golden_task_audit.md` and `19_benchmark_integrity_audit.md` findings still stand |
| Benchmark integrity | No fabricated arithmetic (Phase 12 multiplier) | **NOT YET ADDRESSED** | P2 Step 17, not touched this wave |
