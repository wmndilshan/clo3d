# Contributing

1. Inspect the live call path before changing a subsystem. Do not rely on
   phase reports as proof that a feature is wired.
2. Keep dependency direction toward domain code: UI/API adapters may depend on
   domain services; domain and solver code must not depend on ImGui or FastAPI.
3. Preserve numerical defaults, tolerances, fixed-point scales, and solver
   ordering unless the change is explicitly a physics change with new
   evidence.
4. Mark mock, unavailable, heuristic, and measured results explicitly in both
   code and UI.
5. Add a focused regression test for each behavior change. Keep experiments
   separate from CTest regression tests.
6. Record external assets and licenses under `data/`.
7. Run the relevant Python tests, CTest subset, desktop smoke test, and the
   full suite when practical. Report skipped GPU tests and environment
   failures honestly.

The canonical Python agent path is `python/graph/agent_graph.py` to
`python/agent/langgraph_agent.py`. Do not reintroduce a parallel legacy agent
service.
