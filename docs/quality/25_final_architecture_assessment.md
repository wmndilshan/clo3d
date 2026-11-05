# Final Architecture Assessment — CLO3D Platform

This synthesizes `audit/01`–`22` (repository inventory, CAD, physics, GPU, rendering,
security, concurrency, test quality, golden tasks, benchmark integrity, build
reproducibility, documentation reality) plus one additional pending AI/ML/vision pass. All
claims below trace to a specific file/line in a component audit file; nothing here
introduces new unverified claims.

## 1. Per-subsystem maturity classification

Scale: **A** = Production-ready, **B** = Strong engineering prototype, **C** = Research
prototype, **D** = Partial implementation, **E** = Mock/placeholder, **F** = Broken/unsafe.

| Subsystem | Grade | Basis |
|---|---|---|
| C++ build system / linked subset (`core`, `geometry`, `garment`, `pattern`, `scene`, `rendering`(non-PBR parts), `commands`, `tools`, `serialization`, `export`, `jobs`, `temporal`) | **B** | Compiles cleanly under MinGW/GCC C++20 (verified, `21_build_reproducibility_audit.md` §1b); no CMakePresets/toolchain pinning, FetchContent unpinned/mutable-branch (imgui `docking`) |
| C++ modules never linked into any build target (`cad/ExactGeometry.h`, `digital_twin/GPU*`, `differentiable/*`, `avatar/`, `physics/`, `lod/`, `network/`, `performance/`, `validation/`, `editor/`) | **E/F** | Never compiled by any CMake target (`01_repository_inventory.md` §2); several are declaration-only stubs (`cad/ExactGeometry.h` — CMakeLists admits "header-only stubs... roadmap") |
| Python CAD kernel (`python/cad/*`) | **B** | Real closed-form line/arc/Bezier intersection, real Euler-characteristic/manifold topology checks, real DXF/SVG roundtrip for Line/Arc/Bezier (`05_cad_audit.md`) |
| Boolean polygon ops (`python/cad/boolean.py`) | **F** | Union = convex hull (wrong for any concave panel); intersect fallback fabricates an arbitrary triangle; subtract silently no-ops on failure; self-documented in code as non-production (`05_cad_audit.md` F2) |
| Parametric pattern generators (T-shirt/shirt/pants/skirt/dress/hoodie) | **B/C** | Genuinely formula-driven, not hard-coded points; one confirmed parameter-drop bug (Python `neck_depth` unused) (`05_cad_audit.md`) |
| Cloth physics — reachable path (`PBDClothSolver` in `main.cpp`) | **F** | `main.cpp` never calls `.step()` at all; UI displays hardcoded strings ("XPBD Simulation: 1.25 ms") instead of simulation output (`06_physics_audit.md`) |
| XPBD constraint math (`XPBDConstraints.h`) | **C (as code) / dead (as system)** | Mathematically correct compliance/Lagrange-multiplier formulation, but instantiated nowhere in the codebase |
| GPU cloth solver (C++ and Python) | **E** | Zero `glDispatchCompute` calls anywhere in repo; Python wrapper hardcodes `is_gpu_available = False` and always delegates to CPU (`06_physics_audit.md` §4, `07_gpu_audit.md`) |
| PBR rendering | **D/E** | No `.glsl`/shader files found in repo at all (per physics/GPU audit); rendering claims not independently executable in this environment |
| Digital twin dependency graph (`python/digital_twin/dependency_graph.py`) | **B** | Genuine working DAG invalidation, real content-hash-based dirty propagation (`06_physics_audit.md` §5) — one of the strongest results in the whole audit |
| Temporal / 4D (Phase 26) | **E** | C++ layer (`WrinkleFieldEvaluator`, `TemporalReplayEngine`, `TemporalCollisionBuffer`) is entirely stateless per-call heuristics; no cross-frame state; `VideoIngestionPipeline` has no video-decode library, generates synthetic sine-wave data (`06_physics_audit.md` §6, `22_documentation_reality_audit.md`) |
| Differentiable inverse design (`cpp/differentiable`, `python/differentiable`) | **E** | `DifferentiableRasterizer::renderSoftSilhouette` ignores its triangle input and fills a constant 0.95 (`22_documentation_reality_audit.md` finding #2) — pending full confirmation in `09_ai_ml_reality_audit.md` |
| AI agent tool governance / RBAC (live API) | **F** | `/api/v1/agent/request` has zero authorization/governance enforcement; a correct governance layer exists (`python/ai/governance.py`, `python/ai/service.py`) but is never wired into `main.py` (`14_security_audit.md` F1–F4) |
| Optimistic locking / scene-revision conflict detection | **F** | Field exists in schema, never compared against server state (`14_security_audit.md` F2) |
| Tool permission categories (READ_ONLY/MUTATING/DESTRUCTIVE/LONG_RUNNING) | **E** | Declared, never consulted before execution (`14_security_audit.md` F3) |
| Prompt/OCR-injection sanitization | **F** | Case-sensitive `str.replace` blocklist of 3-4 phrases; trivially bypassed by case change, paraphrase, or unicode (`14_security_audit.md` F5) |
| C++↔Python bridge (`cpp/network/BackendClient.h`) | **E** | No HTTP client at all; returns a hardcoded JSON plan regardless of prompt (`14_security_audit.md` F7) — the desktop app never actually talks to the backend |
| Async job cancellation | **F** | `JobManager.execute_job` never checks job status during work; cancellation flag is set but ignored, job completes anyway and overwrites the cancelled status (`15_concurrency_audit.md`) |
| Test suite (unit tests, 305/308 passing) | **C (bimodal)** | Numeric/geometric modules (pattern geometry, XPBD math, avatar skinning, CAD kernel) have genuinely strong assertions; AI/agent/security/job test suites are largely tautological (`17_test_quality_audit.md`) |
| Golden task suites (6 JSON files, ~100 tasks) | **E/F** | Self-referential: "expected" values copy-pasted from the same implementation files being tested; several generator scripts hardcode `passed = True` for the safety-critical tasks (rollback, cancellation, lock protection) with zero comparison logic (`18_golden_task_audit.md`, `19_benchmark_integrity_audit.md`) |
| Performance benchmark claims (Phase 12 specifically) | **F** | Numbers computed via arbitrary multiplier (`t_ms * 0.45`) and hardcoded lookup tables, not measured execution (`19_benchmark_integrity_audit.md` F1, corroborated independently by `06_physics_audit.md`) |
| Build reproducibility | **D** | Builds successfully given a pre-warmed MinGW toolchain + dependency cache (verified), but not reproducible from repo instructions alone: no requirements.txt/pyproject.toml, no CMakePresets, unpinned/mutable git-branch dependency, no CI (`21_build_reproducibility_audit.md`) |
| Documentation vs. implementation | **F** (as a match) | Architecture doc itself is thin (19 lines) and not the source of the overclaiming; the ~30 root-level `phaseNN_*_report.md` files are the primary source of overclaiming and are directly contradicted by re-run evidence (e.g. claimed "295/295 PASS" vs. actual 305 passed/3 failed of 308 collected) (`21_build_reproducibility_audit.md`, `22_documentation_reality_audit.md`) |

| LLM integration (any provider) | **E** | Zero `anthropic`/`openai` imports anywhere in `python/`; `GeminiProvider`/`DeepSeekProvider` read an API key but never use it, unconditionally delegating to `MockLLMProvider` keyword matching (`09_ai_ml_reality_audit.md` items 2, 8) |
| Autonomous design agent (14-stage lifecycle, LangGraph) | **E** | `langgraph` never imported; `run_agent` is a fixed linear script, one boolean branch, always 3 candidates, hard-coded simulation metrics (`09_ai_ml_reality_audit.md` item 7) |
| ML model training (`python/ml/models`, `training/`) | **C (code) / E (system)** | Real `MultiTaskGarmentNet` + genuine `loss.backward()`/`optimizer.step()` training loop exists, but never trained on real data, never wired into serving, and checkpoint metadata is hardcoded fabricated metrics (`09_ai_ml_reality_audit.md` items 1, 3) |
| Model serving / inference (`python/ml/registry.py`) | **E** | `ModelRegistry` defaults to `FallbackModelProvider`; no production path ever serves the real PyTorch model (`09_ai_ml_reality_audit.md` item 1) |
| Vision — classification/landmarks/segmentation | **E (mostly) / C (partial)** | Classification matches image file *path* substrings, not pixels; landmarks are fixed bbox fractions; segmentation returns a constant central crop; OpenCV grabCut is genuine but falls back to mock silently on ImportError; camera estimation is a genuine, input-responsive heuristic (`10_vision_audit.md`) |
| Vision→pattern reconstruction pipeline | **D** | Stages are genuinely wired end-to-end via real function calls, but payloads are fabricated throughout (fake-PNG renderer, hardcoded diagnostic thresholds, `reconstruct_from_sample` echoes input type back as its own output) (`09_ai_ml_reality_audit.md` item 5) |
| Differentiable inverse design — gradient computation | **F** | `GradientMode.AUTODIFF` is a 5-point finite-difference stencil, not autograd; `GradientChecker` correctly validates gradients but is dead code outside a test file (`09_ai_ml_reality_audit.md` item 6) |

## 2. One Source of Truth — where it holds and where it breaks

The intended authority chain is: **Pattern (parametric CAD) → Topology → Mesh → Simulation →
Render**, with derived states never silently becoming authoritative.

- **Holds, partially**: `python/digital_twin/dependency_graph.py` implements a real DAG that
  correctly marks Simulation/Render dirty when Pattern changes (`06_physics_audit.md` §5).
  This is the one place in the system that actually embodies the stated principle.
- **Breaks — physics never reads the authoritative pattern/mesh state in the live app**: the
  desktop app's only reachable "solver" is never invoked at all; the UI's simulation readout
  is a hardcoded string, so there is no live derived state to protect in the first place
  (`06_physics_audit.md`).
- **Breaks — AI tools bypass the revision system entirely**: `expected_revision` is
  client-supplied and never validated server-side, so an AI-invoked tool (or two concurrent
  ones) can silently overwrite state without conflict detection (`14_security_audit.md` F2).
- **Breaks — governance/permission layer is orphaned**: even though a correct
  `AIGovernancePolicy` exists that *would* gate mutating actions, the live endpoint bypasses
  it completely, meaning any AI-issued tool call is unconstrained in practice
  (`14_security_audit.md` F1, F4).
- **Breaks — boolean CAD operations can silently corrupt panel geometry**: `_approx_intersect`
  fabricates an arbitrary triangle as a fallback rather than failing loudly, meaning invalid
  geometry can be produced and persisted as if it were a valid boolean result
  (`05_cad_audit.md` F2).

## 3. Overall picture

The system is best described as **two very different codebases sharing one repository**:

1. A **legitimate, evidence-backed geometry/data-structure layer** — the Python CAD kernel's
   intersection math, topology validation, DXF/SVG roundtrip, the digital-twin dependency
   graph, and roughly 40% of the numeric unit tests are real, correct, and non-trivial
   engineering.
2. A **simulated "AI-native CLO3D" product surface** — cloth physics, GPU acceleration,
   temporal/4D reconstruction, differentiable rendering, RBAC/governance enforcement, and the
   entire benchmark/golden-task validation apparatus are, to the extent audited so far,
   substantially hardcoded, disconnected from the live code paths, or self-referentially
   "validated" by scripts that cannot fail. The ~30 `phaseNN_*_report.md` files at the repo
   root document this second layer as if it were real; direct source inspection and
   re-execution (pytest, cmake --build) contradict a material fraction of those claims.

No finding in this pass suggests malicious intent — the pattern is consistent with
successive development phases that added surface area (classes, schemas, test scaffolding,
benchmark scripts) faster than they added actual wiring/execution, with self-generated
"validation reports" then accepted as ground truth for the next phase without independent
re-verification.
