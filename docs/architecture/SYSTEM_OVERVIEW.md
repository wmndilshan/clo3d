# System Overview

## Scope

CLO3D Platform is an engineering prototype composed of two runtime processes:

1. A native C++20 desktop application for pattern editing, scene display,
   avatar import, cloth simulation, and OpenGL rendering.
2. A Python 3.12 FastAPI control plane for governed agent requests, tool
   planning, workspace authorization, job lifecycle, and analysis services.

The C++ process owns the interactive scene and GPU resources. The Python
process owns the API/session boundary and agent orchestration. The desktop
client communicates with the backend through the WinHTTP client and the API's
REST/WebSocket interfaces; the LLM does not receive direct access to C++ or
OpenGL state.

## Current runtime path

```mermaid
flowchart LR
    UI[Desktop AppShell] --> API[Python FastAPI]
    API --> ADAPTER[python/graph/agent_graph.py]
    ADAPTER --> LG[python/agent/langgraph_agent.py]
    LG --> GOV[agent governance]
    LG --> TOOLS[typed tool registry]
    LG --> JOBS[Python job manager]
    UI --> NET[cpp/network/BackendClient]
    NET --> API
    UI --> PAT[pattern and garment state]
    PAT --> CPU[CPU XPBD solver]
    PAT --> GPU[OpenGL compute XPBD solver]
    CPU --> RENDER[OpenGL cloth renderer]
    GPU --> RENDER
    AV[data/avatars/antonia-low.obj] --> SCENE[body surface query]
    SCENE --> CPU
```

## Important boundary

The CPU and GPU solvers intentionally are not forced behind one execution
interface. CPU XPBD is a host-memory Gauss-Seidel path; GPU XPBD is an
OpenGL compute/Jacobi path with explicit SSBO and synchronization rules. They
share mesh/material concepts and tests, but their resource lifecycles and
execution models remain backend-specific.

## Current maturity

The repository is an **engineering-grade research prototype**, not a
production-ready CLO3D replacement. Geometry, typed tool governance, the
LangGraph path, and several numerical tests are concrete. Physical fabric
validation, full GPU parity, advanced CAD booleans, vision reconstruction,
and production persistence remain limited or experimental.
