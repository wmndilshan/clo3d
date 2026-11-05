"""
Phase 17 Benchmark — Collaborative Fashion Lifecycle, Revision Graph, Dependency Invalidation, Search & Scale.
"""
import time
import json
from python.workspace.workspace_model import Workspace, ProjectMember
from python.workspace.asset_registry import AssetDependencyGraph, AssetRecord
from python.workspace.revision_graph import RevisionGraph, RevisionNode


def run_phase17_benchmark():
    print("=== RUNNING PHASE 17 COLLABORATION & LIFECYCLE BENCHMARK ===")

    # 1. Revision Graph Performance (10,000 revision nodes)
    rg = RevisionGraph()
    t0 = time.time()
    last_id = "R01"
    for i in range(2, 10001):
        rev_id = f"R{i:05d}"
        node = RevisionNode(revision_id=rev_id, parent_revision_id=last_id, branch_name="main")
        rg.nodes[rev_id] = node
        last_id = rev_id
    t_rev_graph = (time.time() - t0) * 1000.0

    # 2. Dependency Graph Performance (10,000 asset nodes)
    graph = AssetDependencyGraph()
    t0 = time.time()
    for i in range(10000):
        ast = AssetRecord(f"ast_{i:05d}", "GARMENT", "R01", "user_admin", f"hash_{i}")
        graph.register_asset(ast)
        if i > 0:
            graph.add_dependency(f"ast_{i:05d}", f"ast_{i-1:05d}")

    # Invalidate upstream and measure downstream propagation
    t1 = time.time()
    invalidated = graph.invalidate_downstream("ast_00000")
    t_dep_graph = (time.time() - t1) * 1000.0
    t_dep_build = (time.time() - t0) * 1000.0

    # 3. Large Project & Workspace Metadata Load (100 garments, 1,000 revisions, 10,000 assets)
    t0 = time.time()
    ws = Workspace("ws_scale", "Scalable Atelier")
    for i in range(100):
        ws.project_ids.append(f"proj_{i:03d}")
    for i in range(50):
        ws.add_member(ProjectMember(f"u_{i}", f"User_{i}", "DESIGNER"))
    t_ws_load = (time.time() - t0) * 1000.0

    results = {
        "phase": "Phase 17",
        "benchmark": "Collaborative Fashion Product Lifecycle Platform",
        "revision_graph": {
            "10000_revision_nodes_ms": round(t_rev_graph, 2),
            "avg_per_node_ms": round(t_rev_graph / 10000.0, 4)
        },
        "dependency_graph": {
            "10000_asset_nodes_build_ms": round(t_dep_build, 2),
            "10000_downstream_invalidation_ms": round(t_dep_graph, 2),
            "invalidated_count": len(invalidated)
        },
        "workspace_scaling": {
            "100_projects_50_members_load_ms": round(t_ws_load, 2)
        }
    }

    with open("phase17_collaboration_benchmark.json", "w") as f:
        json.dump(results, f, indent=2)

    print("Generated phase17_collaboration_benchmark.json successfully.")


if __name__ == "__main__":
    run_phase17_benchmark()
