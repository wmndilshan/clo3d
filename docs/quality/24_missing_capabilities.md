# Missing Capabilities — CLO3D Platform

Capabilities the repository *claims* (via `phaseNN_*_report.md`, docstrings, class/module
names) but which do not exist as working, wired, executable code, per the component audits.
This is not a request list — it is a gap list grounded in `audit/05`–`22`.

1. **A working exact CAD geometry kernel in C++.** `cpp/cad/ExactGeometry.h` is
   declaration-only; the CMakeLists.txt itself calls it a roadmap stub (05_cad_audit F1).
2. **Correct boolean polygon operations (union/intersect/subtract).** Current implementation
   is convex-hull/point-membership approximation that is wrong for any concave panel
   (05_cad_audit F2).
3. **Any GPU compute execution path.** Zero shader source files, zero `glDispatchCompute`
   calls anywhere in the repository (07_gpu_audit).
4. **A cloth solver actually wired into the running desktop application.** `main.cpp` never
   calls `.step()` on any solver; the UI shows hardcoded simulation text (06_physics_audit).
5. **Self-collision and continuous collision detection (CCD) in C++.** Neither exists; only a
   discrete per-particle penetration clamp against a body surface (06_physics_audit §3).
6. **Real cross-frame temporal coupling for the "4D digital twin."** All Phase 26 C++ classes
   are stateless single-call heuristics; no previous-frame state is stored (06_physics_audit
   §6).
7. **A video decoding capability.** No cv2/ffmpeg/moviepy or equivalent anywhere in the repo;
   "video ingestion" generates synthetic sine-wave data instead of decoding real video
   (22_documentation_reality_audit).
8. **A differentiable rasterizer that actually renders and backpropagates.**
   `DifferentiableRasterizer::renderSoftSilhouette` ignores triangle input entirely
   (22_documentation_reality_audit finding 2).
9. **Server-side optimistic-locking / revision-conflict rejection.** `expected_revision` is
   never compared against authoritative state (14_security_audit F2).
10. **Enforcement of tool permission categories before execution.** READ_ONLY/MUTATING/
    DESTRUCTIVE/LONG_RUNNING categories are declared, never consulted (14_security_audit F3).
11. **A governance/RBAC layer wired into the live API.** A correct implementation exists
    (`python/ai/governance.py`) but is never imported by `python/api/main.py`
    (14_security_audit F4).
12. **Robust prompt/OCR-injection defenses.** Current "sanitization" is a 3-4 phrase
    case-sensitive blocklist (14_security_audit F5).
13. **Real HTTP communication between the C++ desktop client and the Python backend.**
    `BackendClient.h` returns a hardcoded plan with no network I/O (14_security_audit F7).
14. **Functional async job cancellation.** Cancellation flag is set but never checked inside
    the running work loop (15_concurrency_audit).
15. **Any trained ML model / model weight artifacts on disk.** No `.pt`/`.onnx`/
    `.safetensors`/`.ckpt` files exist anywhere in the repository (01_repository_inventory §5)
    — pending full confirmation of downstream fallback behavior in `09_ai_ml_reality_audit.md`.
16. **Real-world ground-truth datasets.** `RealAnnotatedDataSource._create_default_samples()`
    references image paths that do not exist on disk; no independent annotated dataset is
    present (01_repository_inventory §5).
17. **Mesh rendering for reconstruction comparison.** `OffscreenRenderer.render_hypothesis`
    does not rasterize a mesh; it derives a bounding box from scalars and writes a literal
    string as a fake PNG (22_documentation_reality_audit finding 4).
18. **A build system that compiles the entire claimed C++ surface.** `cad/`, `digital_twin/`,
    `differentiable/`, `avatar/`, `physics/`, `lod/`, `network/`, `performance/`,
    `validation/`, `editor/` are never added to any CMake target — never compiled
    (01_repository_inventory §2).
19. **Reproducible builds from repo instructions alone.** No dependency manifest
    (requirements.txt/pyproject.toml/lockfile), no CMakePresets/toolchain file, ImGui pinned
    to a mutable branch (21_build_reproducibility_audit).
20. **CI of any kind.** No `.github/workflows`, no pre-commit config, no lint config
    (01_repository_inventory §4).
21. **Golden-task / benchmark generators that can actually fail.** Multiple generator scripts
    hardcode `passed = True` for the most safety-critical properties, and one hardcodes
    `"status": "PASS"` unconditionally for all 30 tasks with no comparison logic anywhere in
    the script (18_golden_task_audit, 19_benchmark_integrity_audit).
22. **A true topological sort for sewing order generation.** Current implementation sorts by
    dependency count, which can misorder diamond-shaped dependency graphs (05_cad_audit).
23. **DXF export of curved geometry.** No SPLINE entity support, despite pattern generators
    producing Bezier-based armholes/necklines pervasively (05_cad_audit).
24. **Content-based dataset integrity verification.** `compute_sha256` hashes the file path
    string, not file contents (22_documentation_reality_audit).
25. **Any LLM API integration.** `grep` for anthropic/openai/Anthropic/OpenAI across the whole
    Python tree returns zero matches; every "AI provider" is deterministic keyword matching,
    even when a real provider API key is present in environment config (09_ai_ml_reality_audit).
26. **LangGraph-based (or any graph-based) agent orchestration.** `langgraph` is never
    imported; the "autonomous 14-stage agent" is a fixed linear script with one boolean branch
    (09_ai_ml_reality_audit item 7).
27. **Real automatic differentiation.** `GradientMode.AUTODIFF` is a finite-difference stencil;
    no autograd/computational graph exists in the differentiable module
    (09_ai_ml_reality_audit item 6).
28. **Pixel-based garment classification, landmark extraction, and segmentation.** Classification
    matches the image *file path*, not pixel content; landmarks are fixed bounding-box fractions;
    segmentation returns a constant central crop. Only camera estimation and (when importable)
    OpenCV grabCut segmentation are genuinely input-responsive (10_vision_audit).
29. **A served, trained model in production.** `ModelRegistry` defaults to a fallback heuristic
    provider; the real PyTorch model/training code exists but is never wired into any serving
    path (09_ai_ml_reality_audit items 1, 3).
30. **Physics-grounded reconstruction diagnostics.** Simulation stretch/penetration diagnostics
    in the reconstruction pipeline are set by two hardcoded threshold branches, not computed by
    any physics engine (09_ai_ml_reality_audit item 5).
