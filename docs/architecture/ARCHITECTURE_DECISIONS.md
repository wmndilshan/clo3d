# Architecture Decisions

## ADR-001: Keep CPU and GPU solvers as separate backends

CPU XPBD uses host vectors and sequential constraint updates. GPU XPBD uses
OpenGL compute shaders, SSBOs, and parallel updates. They share mesh/material
data and validation scenarios but do not share an artificial execution class.

## ADR-002: LangGraph is the only agent orchestration path

The old `python/ai` service and pre-LangGraph agent were removed after an
import/reference audit. The API enters through `python/graph/agent_graph.py`
and delegates to `python/agent/langgraph_agent.py`. Governance and evidence
utilities live beside the canonical agent.

## ADR-003: Preserve research artifacts

Phase reports, benchmark inputs, calibration fixtures, and numerical outputs
are historical evidence. They are not deleted merely because a newer runtime
path supersedes them. Current implementation truth is documented separately.

## ADR-004: Delay wholesale C++ directory migration

The existing CMake subsystem split is coherent enough for the current
prototype. Moving everything into a new `core/`/`backends/` hierarchy would
create broad include and build churn without solving the more important issues
of oversized application integration files and mixed diagnostic/test targets.
