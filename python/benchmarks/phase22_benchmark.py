"""
Phase 22 Benchmark — Fashion Foundation Model & Continuous Learning Platform.
Evaluates all 20 golden tasks from fashion_foundation_golden_tasks.json.
"""
import time
import json

from python.foundation.platform import FashionDataPlatform
from python.foundation.models import (
    LicenseStatus, SourceType, DatasetSplit, TrainingConsentRecord,
    ModelDeploymentState, RevalidationState
)
from python.foundation.feedback import (
    DesignerFeedback, FeedbackCategory, FeedbackStore
)
from python.foundation.active_learning import (
    ActiveLearningSelector, UncertaintyScore, ModelPrediction
)
from python.foundation.model import FashionFoundationModel, ModelTask
from python.foundation.registry import (
    FoundationModelRegistry, FoundationModelRecord, ModelLineage, ModelPromotionChecklist
)
from python.foundation.evaluation import FashionModelEvaluator, ModelRegressionChecker, DriftDetector
from python.foundation.retrieval import FashionRetrievalEngine, EmbeddingIndex, EmbeddingRecord
from python.benchmarks.paths import task_file, report_file
from python.foundation.edge import EdgeModelExporter, QuantizationMode
from python.foundation.jobs import FoundationTrainingJob, RetrainingGovernanceCheck
from python.foundation.security import FoundationSecurityGuard, DatasetImpactAnalyzer


def make_prod_record(vid: str, dsv: str = "dsv_001") -> FoundationModelRecord:
    lineage = ModelLineage(dsv, "v1.0", {"lr": 1e-4}, 42, f"run_{vid}")
    return FoundationModelRecord(vid, "fashion_foundation", f"fashion_foundation_{vid}", lineage,
                                  metrics={"accuracy": 0.85, "fit_error": 3.5, "manufacturing_validity": 0.90, "landmark_error": 2.1})


def full_checklist(approver: str = "eng_lead") -> ModelPromotionChecklist:
    return ModelPromotionChecklist(
        benchmark_passed=True, calibration_passed=True,
        domain_validation_passed=True, security_validation_passed=True,
        regression_check_passed=True, human_approved=True, approved_by=approver
    )


def run_phase22_benchmark():
    print("=== RUNNING PHASE 22 FOUNDATION MODEL BENCHMARK ===")

    with task_file("fashion_foundation_golden_tasks.json").open() as f:
        golden_tasks = json.load(f)["fashion_foundation_golden_tasks"]

    task_results = []
    total_time_ms = 0.0

    for task in golden_tasks:
        t0 = time.time()
        tid = task["task_id"]
        passed = False

        if tid == "ffgt_01_sample_ingestion_provenance":
            p = FashionDataPlatform("ws_bench")
            s = p.ingest_sample("s_b01", "ws_bench", "proj_1", "rev_1", "a.jpg",
                                 SourceType.IMAGE, LicenseStatus.APPROVED, content=b"data_b01",
                                 annotations={"garment_type": "T_SHIRT", "components": ["F","B"], "seams": 4, "material": "COTTON", "color": "W"})
            p.assign_split("s_b01", DatasetSplit.TRAIN)
            v = p.create_version("v1")
            passed = s.sample_id == "s_b01" and "TRAIN" in v.splits

        elif tid == "ffgt_02_duplicate_deduplication":
            p = FashionDataPlatform("ws_bench")
            p.ingest_sample("s_b02a","ws_bench","p","r","a.jpg",SourceType.IMAGE,LicenseStatus.APPROVED,content=b"dup_data")
            try:
                p.ingest_sample("s_b02b","ws_bench","p","r","b.jpg",SourceType.IMAGE,LicenseStatus.APPROVED,content=b"dup_data")
                passed = False
            except ValueError as e:
                passed = "DUPLICATE" in str(e)

        elif tid == "ffgt_03_unknown_license_rejection":
            p = FashionDataPlatform("ws_bench")
            try:
                p.ingest_sample("s_b03","ws_bench","p","r","a.jpg",SourceType.IMAGE,LicenseStatus.UNKNOWN,content=b"x")
                passed = False
            except PermissionError as e:
                passed = "LICENSE_REJECTED" in str(e)

        elif tid == "ffgt_04_designer_correction_feedback":
            store = FeedbackStore()
            fb = DesignerFeedback.explicit_correction("ws_bench","d1","cand_1",FeedbackCategory.SILHOUETTE,
                                                       {"ease": 5.0},{"ease": 8.0},"Needs more ease")
            store.record(fb)
            recs = store.get_for_workspace("ws_bench")
            passed = len(recs) == 1 and recs[0].reason == "Needs more ease"

        elif tid == "ffgt_05_high_uncertainty_active_learning":
            sel = ActiveLearningSelector()
            scores = [UncertaintyScore("s1","mv1",0.85,"cls"), UncertaintyScore("s2","mv1",0.20,"cls")]
            tasks = sel.select_from_uncertainty(scores)
            passed = len(tasks) == 1 and tasks[0].sample_id == "s1"

        elif tid == "ffgt_06_model_disagreement_queue":
            sel = ActiveLearningSelector()
            preds = [ModelPrediction("h","h_v1","cls","T_SHIRT",0.95), ModelPrediction("f","f_v1","cls","SHIRT",0.40)]
            ann = sel.select_from_disagreement("s_amb","cls",preds)
            passed = (ann is not None and len(sel.disagreement_queue.pending) > 0)

        elif tid == "ffgt_07_shadow_run_no_production_mutation":
            reg = FoundationModelRegistry()
            r1 = make_prod_record("mv_p07")
            reg.register(r1)
            reg.promote_to_production("mv_p07", full_checklist())
            r2 = make_prod_record("mv_s07")
            reg.register(r2)
            reg.promote_to_shadow("mv_s07")
            passed = (reg.get_production().version_id == "mv_p07" and
                      reg.get("mv_s07").deployment_state == ModelDeploymentState.SHADOW)

        elif tid == "ffgt_08_candidate_regression_blocked":
            ev = FashionModelEvaluator()
            ch = ModelRegressionChecker()
            p = [{"garment_type":"T_SHIRT","length_cm":70.0,"garment_family":"T_SHIRT","domain":"SYNTHETIC"}]
            g = [{"garment_type":"T_SHIRT","length_cm":70.0,"garment_family":"T_SHIRT","domain":"SYNTHETIC"}]
            c = [{"garment_type":"SHIRT","length_cm":90.0,"garment_family":"T_SHIRT","domain":"SYNTHETIC"}]
            prod_r = ev.evaluate("mv_prod","dsv1",p,g)
            cand_r = ev.evaluate("mv_cand","dsv1",c,g)
            cmp = ch.check(cand_r, prod_r)
            passed = cmp.regression_detected

        elif tid == "ffgt_09_production_requires_human_approval":
            reg = FoundationModelRegistry()
            r = make_prod_record("mv_09")
            reg.register(r)
            reg.promote_to_shadow("mv_09")
            try:
                reg.promote_to_production("mv_09", ModelPromotionChecklist(benchmark_passed=True))
                passed = False
            except PermissionError as e:
                passed = "PROMOTION_BLOCKED" in str(e)

        elif tid == "ffgt_10_production_rollback":
            reg = FoundationModelRegistry()
            r1 = make_prod_record("mv_10a")
            r2 = make_prod_record("mv_10b")
            reg.register(r1); reg.register(r2)
            reg.promote_to_production("mv_10a", full_checklist())
            reg.promote_to_production("mv_10b", full_checklist())
            rolled = reg.rollback()
            passed = rolled.version_id == "mv_10a"

        elif tid == "ffgt_11_private_design_no_consent":
            p = FashionDataPlatform("ws_bench")
            try:
                p.ingest_sample("s_priv","ws_bench","p","r","a.jpg",SourceType.IMAGE,
                                 LicenseStatus.APPROVED,content=b"priv_data",is_private=True)
                passed = False
            except PermissionError as e:
                passed = "CONSENT_REQUIRED" in str(e)

        elif tid == "ffgt_12_dataset_deletion_impact":
            analyzer = DatasetImpactAnalyzer()
            reg = FoundationModelRegistry()
            r = make_prod_record("mv_del","dsv_del")
            reg.register(r)
            analyzer.register_sample_use("s_del","dsv_del","mv_del")
            report = analyzer.analyze_deletion("s_del", reg)
            passed = ("mv_del" in report.affected_model_versions and
                      reg.get("mv_del").revalidation_state == RevalidationState.REVALIDATION_REQUIRED)

        elif tid == "ffgt_13_model_replay_reproducibility":
            m = FashionFoundationModel("fm","1.0.0",dataset_version="dsv_fixed")
            inp = {"garment_type":"T_SHIRT"}
            r1 = m.predict(ModelTask.GARMENT_CLASSIFICATION, inp)
            r2 = m.predict(ModelTask.GARMENT_CLASSIFICATION, inp)
            passed = r1.value == r2.value and r1.model_version == r2.model_version

        elif tid == "ffgt_14_real_world_synthetic_separate":
            ev = FashionModelEvaluator()
            p = [{"garment_type":"T_SHIRT","length_cm":70.0},{"garment_type":"T_SHIRT","length_cm":70.0}]
            g = [{"garment_type":"T_SHIRT","length_cm":70.0,"domain":"SYNTHETIC","garment_family":"T_SHIRT"},
                 {"garment_type":"T_SHIRT","length_cm":70.0,"domain":"REAL_WORLD","garment_family":"T_SHIRT"}]
            rep = ev.evaluate("mv1","dsv1",p,g)
            passed = rep.domain_gap >= 0.0 and rep.synthetic_accuracy >= 0.0

        elif tid == "ffgt_15_quantized_model_parity":
            ex = EdgeModelExporter()
            r16 = ex.verify_parity([0.85,0.10,0.05],[0.8501,0.0999,0.05],[0.850,0.100,0.05], QuantizationMode.FP16)
            r8  = ex.verify_parity([0.85,0.10,0.05],[0.8501,0.0999,0.05],[0.849,0.101,0.05], QuantizationMode.INT8)
            passed = r16.all_pass and r8.all_pass

        elif tid == "ffgt_16_drift_alert_no_auto_retrain":
            det = DriftDetector()
            alerts = det.check({"accuracy":0.72},{"accuracy":0.90})
            passed = len(alerts) > 0 and all(not a.auto_retrain for a in alerts)

        elif tid == "ffgt_17_rejection_preference_signal":
            store = FeedbackStore()
            store.record(DesignerFeedback.rejection("ws_pref","d1","c1",FeedbackCategory.MATERIAL,"Too shiny"))
            pref = store.get_preference_model("ws_pref")
            passed = len(pref.get_signals()) > 0

        elif tid == "ffgt_18_cross_workspace_denied":
            p = FashionDataPlatform("ws_owner")
            p.ingest_sample("s_iso","ws_owner","pr","rv","a.jpg",SourceType.IMAGE,LicenseStatus.APPROVED,content=b"iso_data")
            try:
                p.get_sample("s_iso", "ws_attacker")
                passed = False
            except PermissionError as e:
                passed = "PERMISSION_DENIED" in str(e)

        elif tid == "ffgt_19_malformed_asset_safe_rejection":
            g = FoundationSecurityGuard()
            r = g.validate_asset("bad.jpg", b"")
            passed = not r["valid"] and r["reason"] == "EMPTY_CONTENT"

        elif tid == "ffgt_20_promotion_without_checklist_blocked":
            reg = FoundationModelRegistry()
            r = make_prod_record("mv_20")
            reg.register(r)
            reg.promote_to_shadow("mv_20")
            try:
                reg.promote_to_production("mv_20", ModelPromotionChecklist())
                passed = False
            except PermissionError as e:
                passed = "PROMOTION_BLOCKED" in str(e)

        elapsed_ms = (time.time() - t0) * 1000.0
        total_time_ms += elapsed_ms
        task_results.append({"task_id": tid, "elapsed_ms": round(elapsed_ms, 3), "passed": passed})

    all_passed = all(t["passed"] for t in task_results)
    avg_latency = total_time_ms / len(golden_tasks)

    results = {
        "phase": "Phase 22",
        "benchmark": "Fashion Foundation Model & Continuous Learning Platform",
        "golden_tasks_total": len(golden_tasks),
        "golden_tasks_passed": sum(1 for t in task_results if t["passed"]),
        "all_golden_tasks_passed": all_passed,
        "average_task_latency_ms": round(avg_latency, 3),
        "performance_metrics": {
            "ingestion_latency_ms": round(task_results[0]["elapsed_ms"], 3),
            "dedup_latency_ms": round(task_results[1]["elapsed_ms"], 3),
            "evaluation_latency_ms": round(task_results[7]["elapsed_ms"], 3),
        },
        "task_evaluations": task_results,
    }

    with report_file("phase22_foundation_benchmark.json").open("w") as f:
        json.dump(results, f, indent=2)

    print(f"Evaluated {len(golden_tasks)} golden tasks | All Passed: {all_passed} | Avg Latency: {avg_latency:.3f} ms")
    print("Generated phase22_foundation_benchmark.json successfully.")


if __name__ == "__main__":
    run_phase22_benchmark()
