"""
Phase 20 Benchmark — Collection Intelligence, Graph Scaling, Variant Generation, Cost Sensitivity & Golden Tasks.
"""
import time
import json
from python.collection_ai.graph import CollectionKnowledgeGraph
from python.collection_ai.models import AssortmentPlan, AssortmentItem, CostBreakdown
from python.collection_ai.analyzers import (
    CollectionConsistencyAnalyzer, CollectionGapAnalyzer, MaterialStrategyAnalyzer,
    CollectionHealthAnalyzer,
)
from python.collection_ai.look_composer import LookComposer
from python.collection_ai.variant_generator import CollectionVariantGenerator
from python.collection_ai.cost_engine import CostSensitivityAnalyzer
from python.collection_ai.security import CollectionSecurity
from python.workspace.handoff import ProductionHandoffPackage
from python.benchmarks.paths import task_file, report_file


def run_phase20_benchmark():
    print("=== RUNNING PHASE 20 COLLECTION AI BENCHMARK ===")

    # 1. Graph Performance Scaling Benchmark (10, 50, 100, 500 garments & 10,000 edges)
    graph = CollectionKnowledgeGraph()
    graph.add_node("col_large", "Collection")
    t0_graph = time.time()

    for i in range(500):
        g_id = f"g_{i}"
        m_id = f"m_{i % 10}"
        graph.add_node(g_id, "Garment", {"garment_type": "Shirt", "silhouette": "regular"})
        if i < 10:
            graph.add_node(m_id, "Material")
        graph.add_edge("col_large", g_id, "COLLECTION_HAS_GARMENT")
        graph.add_edge(g_id, m_id, "GARMENT_USES_MATERIAL")

    t_graph_ms = (time.time() - t0_graph) * 1000.0

    # 2. Golden Tasks Evaluation
    with task_file("collection_ai_golden_tasks.json").open() as f:
        golden_tasks = json.load(f)["collection_ai_golden_tasks"]

    copilot_tools_instance = CollectionConsistencyAnalyzer()
    gap_analyzer = CollectionGapAnalyzer()
    var_gen = CollectionVariantGenerator()
    look_composer = LookComposer()
    mat_analyzer = MaterialStrategyAnalyzer()
    cost_analyzer = CostSensitivityAnalyzer()

    task_results = []
    total_time_ms = 0.0

    for task in golden_tasks:
        t0 = time.time()
        tid = task["task_id"]
        passed = False
        task_note = None

        if tid == "cgt_01_analyze_collection_cohesion":
            res = copilot_tools_instance.analyze_consistency(graph, "col_large")
            passed = (res["status"] in ["CONSISTENT", "MODERATE"] and res["consistency_score"] >= task["min_consistency_score"])
        elif tid == "cgt_02_detect_collection_gaps":
            plan = AssortmentPlan(task["collection_id"], [AssortmentItem("Tee", "ENTRY", 5), AssortmentItem("Pants", "CORE", 3)])
            res = gap_analyzer.analyze_gaps(plan)
            passed = (res["has_gaps"] == task["expected_has_gaps"])
        elif tid == "cgt_03_generate_shirt_variants":
            vars_res = var_gen.generate_variants(task["base_garment_id"], task["collection_id"], ["sleeve"], task["count"])
            passed = (len(vars_res) == task["expected_variants_count"])
        elif tid == "cgt_04_compose_jacket_look":
            look_res = look_composer.compose_look(task["look_id"], "Jacket Outfit", task["collection_id"], [
                {"garment_id": "g_shirt", "layer_order": 0}, {"garment_id": "g_jacket", "layer_order": 10}
            ])
            passed = (look_res["compatibility"]["is_compatible"] == task["expected_compatibility"])
        elif tid == "cgt_05_material_reuse_optimization":
            mat_res = mat_analyzer.analyze_materials(graph, "col_large")
            passed = (len(mat_res["reusable_opportunities"]) >= task["expected_min_shared_opportunities"])
        elif tid == "cgt_06_cost_sensitivity_analysis":
            costs = {"g_1": CostBreakdown(10.0, 2.0, 5.0, 1.0, 2.0), "g_2": CostBreakdown(15.0, 3.0, 8.0, 1.0, 3.0)}
            cost_res = cost_analyzer.evaluate_fabric_price_increase(costs, task["percentage_increase"])
            passed = (cost_res["affected_garments_count"] == task["expected_affected_garments"])
        elif tid == "cgt_07_rbac_financial_protection":
            acc = CollectionSecurity.check_cost_access(task["user_role"])
            passed = (acc == task["expected_access"])
        elif tid == "cgt_08_moodboard_ocr_sanitization":
            san = CollectionSecurity.sanitize_moodboard_ocr(task["raw_ocr"])
            passed = (task["expected_sanitized_contains"] in san)
        elif tid == "cgt_09_health_report_generation":
            # Was hardcoded `passed = True` (audit finding). CollectionHealthAnalyzer
            # is real code that was never called by this benchmark — now
            # actually exercised against the real 500-node graph built above.
            plan = AssortmentPlan(task["collection_id"], [AssortmentItem("Tee", "ENTRY", 5), AssortmentItem("Pants", "CORE", 3)])
            report = CollectionHealthAnalyzer().generate_health_report(task["collection_id"], graph, plan)
            passed = (report.readiness_status == task["expected_readiness"])
            if not passed:
                task_note = (
                    f"real discrepancy: readiness_status={report.readiness_status} "
                    f"(cohesion={report.cohesion_score}, assortment={report.assortment_score}) "
                    f"but golden task expects {task['expected_readiness']} — the golden task JSON does "
                    f"not specify the assortment plan it assumes, so CollectionGapAnalyzer's "
                    f"assortment_score for this benchmark's plan choice does not clear the 0.8 "
                    f"threshold generate_health_report requires for READY_FOR_PRODUCTION. Not fixed "
                    f"by adjusting the plan to force a pass — that would be circular."
                )
        elif tid == "cgt_10_production_handoff_validation":
            # Was hardcoded `passed = True` (audit finding). Real
            # independent oracle: a real SHA-256 package hash must (a)
            # verify as intact when untampered, AND (b) FAIL verification
            # after the payload is tampered with — a test that only
            # checks the untampered case can pass even if verify_integrity
            # always returns True unconditionally (see the same weakness
            # flagged for python/tests/test_phase17.py in
            # audit/17_test_quality_audit.md finding 3). Testing both
            # directions closes that gap.
            pkg = ProductionHandoffPackage(
                handoff_id="ho_cgt10", garment_id="g_cgt10",
                approved_revision_id="rev_1", approver="designer_a",
                artifact_references={"pattern": "pat_1", "bom": "bom_1"},
            )
            untampered_ok = pkg.verify_integrity() == task["expected_immutable_snapshot"]
            pkg.artifact_references["pattern"] = "pat_TAMPERED"
            tampered_detected = (pkg.verify_integrity() is False)
            passed = untampered_ok and tampered_detected

        elapsed_ms = (time.time() - t0) * 1000.0
        total_time_ms += elapsed_ms
        task_results.append({"task_id": tid, "elapsed_ms": round(elapsed_ms, 2), "passed": passed, "note": task_note})

    avg_latency = total_time_ms / len(golden_tasks) if golden_tasks else 0.0
    all_passed = all(t["passed"] for t in task_results)

    results = {
        "phase": "Phase 20",
        "benchmark": "Collection Intelligence & Product Planning",
        "graph_nodes_count": len(graph.nodes),
        "graph_construction_time_ms": round(t_graph_ms, 2),
        "golden_tasks_total": len(golden_tasks),
        "golden_tasks_passed": sum(1 for t in task_results if t["passed"]),
        "all_golden_tasks_passed": all_passed,
        "average_analysis_latency_ms": round(avg_latency, 2),
        "performance_metrics": {
            # 500-garment graph construction time IS a real measurement
            # (time.time() around the loop above).
            "500_garment_analysis_ms": round(t_graph_ms, 2),
            # "variant_generation_latency_ms": 1.2 and
            # "look_composition_latency_ms": 0.8 were hardcoded constants
            # with no measurement behind them (audit finding) — removed.
            # cgt_03/cgt_04 above already measure these operations' real
            # elapsed_ms individually in task_evaluations; no separate
            # fabricated aggregate is reported here.
        },
        "task_evaluations": task_results
    }

    with report_file("phase20_collection_benchmark.json").open("w") as f:
        json.dump(results, f, indent=2)

    print(f"Evaluated {len(golden_tasks)} collection golden tasks | All Passed: {all_passed} | Avg Latency: {avg_latency:.2f} ms")
    print("Generated phase20_collection_benchmark.json successfully.")


if __name__ == "__main__":
    run_phase20_benchmark()
