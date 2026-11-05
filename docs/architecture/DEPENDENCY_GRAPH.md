# Dependency Graph

## Build dependency direction

```mermaid
flowchart TD
    CORE[clo3d_core] --> GEOM[clo3d_geometry]
    GEOM --> GARMENT[clo3d_garment]
    GARMENT --> PATTERN[clo3d_pattern]
    GARMENT --> SCENE[clo3d_scene]
    GEOM --> RENDER[clo3d_rendering]
    SCENE --> RENDER
    GEOM --> PHYS[clo3d_physics]
    SCENE --> PHYS
    CORE --> TOOLS[clo3d_tools]
    GARMENT --> TOOLS
    PATTERN --> TOOLS
    RENDER --> DESKTOP[clo3d_desktop]
    PHYS --> DESKTOP
    TOOLS --> CLI[clo3d_engine_cli]
    NETWORK[clo3d_network] --> DESKTOP
```

The CMake targets are mostly header-only `INTERFACE` libraries. This keeps
linking simple but increases compile coupling and makes target ownership less
visible than a compiled-library architecture would.

## Python dependency direction

```mermaid
flowchart TD
    API[python/api/main.py] --> GRAPH[python/graph/agent_graph.py]
    GRAPH --> AGENT[python/agent/langgraph_agent.py]
    AGENT --> STATE[graph_state.py]
    AGENT --> REG[tool_registry.py]
    AGENT --> GOV[governance.py]
    AGENT --> PROV[providers]
    AGENT --> JOB[ jobs ]
    AGENT --> CAD[ cad/tools ]
    MULTI[multimodal] --> EVID[agent/evidence.py]
    COLLECTION[collection_ai] --> EVID
```

There are two legitimate graph domains: the request/agent graph and the
image-reconstruction graph. They should share domain services, not call each
other's internal state nodes.

## Boundary findings

- The API-to-agent boundary is explicit and testable.
- Native C++ headers are more coupled than the target architecture requires.
- `apps/desktop/src/AppShell.cpp` and `main.cpp` own too many integration
  responsibilities and should be split incrementally behind stable interfaces.
- Research diagnostics are built from `cpp/physics/CMakeLists.txt` beside
  regression tests. They are clearly commented but not structurally isolated.
