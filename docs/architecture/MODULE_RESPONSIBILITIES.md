# Module Responsibilities

## C++ modules

| Module | Responsibility | Public boundary |
|---|---|---|
| `cpp/core` | IDs, application state, shared types | `AppState.h`, core headers |
| `cpp/geometry` | vectors, meshes, triangulation, OBJ import, mesh queries | `Mesh.h`, `ObjImporter.h`, query headers |
| `cpp/garment` | garment domain objects, materials, mesh assembly, startup garment | `Garment.h`, `DefaultTShirtMesh.h` |
| `cpp/pattern` | parametric pattern generators and pattern editing types | generator/editor headers |
| `cpp/scene` | body surface and scene-level geometry queries | `BodySurfaceQuery.h`, `HumanBody.h` |
| `cpp/physics` | CPU/GPU XPBD constraints, collision, material calibration | solver and constraint headers |
| `cpp/rendering` | OpenGL resource ownership, shaders, cloth vertex streaming | `RenderPipeline.h`, `ClothRenderer.h` |
| `cpp/tools` | typed native tool registry and CLI | `ToolRegistry.h`, `engine_cli.cpp` |
| `cpp/network` | desktop-to-backend HTTP client | `BackendClient.h` |
| `cpp/serialization` / `cpp/export` | project and mesh persistence | project/export headers |
| `apps/desktop` | application lifecycle, ImGui shell, viewport integration | `main.cpp`, `AppShell.*` |

## Python modules

| Module | Responsibility |
|---|---|
| `python/api` | FastAPI routes, session/revision checks, audit log, WebSocket/job endpoints |
| `python/graph` | API-compatible graph adapter and reconstruction graph entrypoints |
| `python/agent` | Canonical LangGraph state machine, tool registry, governance, evidence |
| `python/providers` | LLM provider interface and explicit mock/provider modes |
| `python/jobs` | Cooperative background job lifecycle and progress |
| `python/cad`, `python/pattern` | geometry/CAD and pattern-domain operations |
| `python/ml`, `python/vision`, `python/reconstruction` | analysis pipelines and model-serving experiments |
| `python/collection_ai`, `python/multimodal` | higher-level copilot tools built on canonical evidence utilities |
| `python/tests` | Python unit/integration/regression tests |

The deleted `python/ai` service stack is not a supported compatibility layer.
New agent functionality belongs under `python/agent` and is exposed through
`python/graph`/`python/api` only.
