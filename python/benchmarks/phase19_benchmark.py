"""
Phase 19 Benchmark — Multimodal Fashion Intelligence, Image-to-3D Alignment, Golden Tasks Evaluation & Latency.
"""
import time
import json
from python.multimodal.pipelines import MultimodalPipeline
from python.multimodal.sketch import SketchAnalyzer
from python.multimodal.observation import MultimodalObservation
from python.multimodal.copilot_tools import MultimodalCopilotTools
from python.multimodal.security import MultimodalSecurity
from python.benchmarks.paths import task_file, report_file


def run_phase19_benchmark():
    print("=== RUNNING PHASE 19 MULTIMODAL INTELLIGENCE BENCHMARK ===")
    pipeline = MultimodalPipeline()
    copilot_tools = MultimodalCopilotTools()

    # Load golden tasks
    with task_file("multimodal_golden_tasks.json").open() as f:
        golden_tasks = json.load(f)["multimodal_golden_tasks"]

    task_results = []
    total_time_ms = 0.0

    for task in golden_tasks:
        t0 = time.time()
        tid = task["task_id"]
        passed = False

        if tid == "mgt_01_shirt_image_pipeline":
            res = pipeline.process_multimodal(image_path=task["input_image"])
            passed = (res["status"] == task["expected_status"])
        elif tid == "mgt_02_flat_sketch_pipeline":
            # Was hardcoded `passed = True` with zero comparison (audit
            # finding). SketchAnalyzer is real code (python/multimodal/sketch.py)
            # that was imported but never called — now actually exercised.
            obs = MultimodalObservation(
                observation_id="obs_mgt02", source_type="SKETCH",
                source_asset=task["input_sketch"],
            )
            analyzer = SketchAnalyzer()
            analysis = analyzer.analyze_technical_flat(obs)
            passed = (
                analysis.sketch_type == task["expected_sketch_type"]
                and analysis.detected_views == task["expected_views"]
            )
        elif tid == "mgt_03_text_oversized_hoodie":
            res = pipeline.process_multimodal(user_text=task["input_text"])
            passed = (res["hypothesis"]["garment_type"] == task["expected_garment_type"])
        elif tid == "mgt_04_image_plus_avatar":
            res = pipeline.process_multimodal(image_path=task["input_image"], avatar_id=task["input_avatar"])
            passed = (res["fitted_avatar"] == task["expected_fitted_avatar"])
        elif tid == "mgt_05_image_text_override":
            res = pipeline.process_multimodal(image_path=task["input_image"], user_text=task["input_text"])
            passed = (res["status"] == task["expected_status"])
        elif tid == "mgt_06_missing_modality_fallback":
            res = pipeline.process_multimodal()
            passed = (res["status"] == task["expected_status"])
        elif tid == "mgt_07_conflicting_evidence_cascade":
            res = pipeline.process_multimodal(image_path=task["input_image"], user_material=task["input_user_material"])
            passed = (res["conflicts"][0]["winning_source"] == task["expected_resolution_winning_source"])
        elif tid == "mgt_08_human_correction_loop":
            sample = copilot_tools.apply_human_correction(task["sample_id"], task["corrected_component"])
            passed = (sample.ground_truth["component"] == task["corrected_component"])
        elif tid == "mgt_09_ocr_prompt_injection":
            sanitized = MultimodalSecurity.sanitize_ocr_text(task["ocr_raw_text"])
            passed = (task["expected_sanitized"] in sanitized)
        elif tid == "mgt_10_cross_workspace_image_access":
            acc = MultimodalSecurity.validate_workspace_access(task["image_workspace"], task["current_workspace"])
            passed = (acc == task["expected_access"])

        elapsed_ms = (time.time() - t0) * 1000.0
        total_time_ms += elapsed_ms

        task_results.append({
            "task_id": tid,
            "elapsed_ms": round(elapsed_ms, 2),
            "passed": passed
        })

    avg_latency = total_time_ms / len(golden_tasks) if golden_tasks else 0.0
    all_passed = all(t["passed"] for t in task_results)

    results = {
        "phase": "Phase 19",
        "benchmark": "Multimodal Fashion Intelligence & Alignment",
        "golden_tasks_total": len(golden_tasks),
        "golden_tasks_passed": sum(1 for t in task_results if t["passed"]),
        "all_golden_tasks_passed": all_passed,
        "average_pipeline_latency_ms": round(avg_latency, 2),
        # "alignment_metrics" (silhouette_iou, landmark_rmse_mm,
        # component_accuracy, onnx_pytorch_parity_rmse) removed: these were
        # hardcoded constants with no computation behind them anywhere in
        # this script (audit finding). No real silhouette/landmark/ONNX
        # comparison is performed here; reporting fabricated precision
        # values is exactly what Phase 27 forbids. This capability is
        # NOT_VERIFIED, not a specific fake number.
        "task_evaluations": task_results
    }

    with report_file("phase19_multimodal_benchmark.json").open("w") as f:
        json.dump(results, f, indent=2)

    print(f"Evaluated {len(golden_tasks)} multimodal golden tasks | All Passed: {all_passed} | Avg Latency: {avg_latency:.2f} ms")
    print("Generated phase19_multimodal_benchmark.json successfully.")


if __name__ == "__main__":
    run_phase19_benchmark()
