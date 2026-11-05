# Data Flow

## Garment to render

```mermaid
sequenceDiagram
    participant UI as Desktop UI
    participant P as Pattern/Garment
    participant S as XPBD Solver
    participant C as Body Collision Query
    participant R as Render Pipeline

    UI->>P: create or edit parameters
    P->>P: generate panels and topology
    P->>S: initialize mesh, constraints, material
    UI->>S: advance frame dt
    S->>C: project cloth outside avatar surface
    C-->>S: corrected particle positions
    S-->>R: positions, normals, UVs, indices
    R->>R: upload/update OpenGL buffers
    R-->>UI: shaded garment viewport
```

## Agent request

1. The desktop client sends a typed request to FastAPI.
2. FastAPI resolves the workspace and checks membership/revision.
3. `GarmentAgentGraph` adapts the request state to the compiled
   `LangGraphAgent`.
4. LangGraph validates the plan, maps each tool to a permission category, and
   records provenance.
5. Read-only and Python tools return immediately; long-running tools create a
   workspace-owned job.
6. The API returns tool results and broadcasts job/audit events.

No claim in this flow implies that every downstream CAD, vision, or native
engine operation is production-complete. A result marked unavailable or
mocked is an intentional capability boundary.
