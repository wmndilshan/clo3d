"""
Phase 22 Unit & Integration Test Suite.
Covers 20 Acceptance Tests:

 1. Sample ingestion with provenance & dataset assignment
 2. Duplicate sample deduplication
 3. Unknown license rejection from training pipeline
 4. Designer correction feedback record
 5. High uncertainty → active learning selection
 6. Model disagreement → human review queue
 7. Candidate shadow run → zero production mutation
 8. Candidate model regression → promotion blocked
 9. Approved candidate → production only after human approval
10. Production rollback → previous model restored
11. Private design → training access denied without consent
12. Dataset deletion → dependency impact report
13. Model replay → reproducible evaluation within tolerance
14. Real-world vs. synthetic metrics reported separately
15. Quantized model → parity within tolerance
16. Production drift → alert only, no auto-retraining
17. Human rejection pattern → preference signal recorded
18. Cross-workspace attempt → PERMISSION_DENIED
19. Malformed asset → safe rejection
20. Model promotion without checklist → BLOCKED
"""
import unittest
import time

from python.foundation.models import (
    FashionTrainingSample, SampleProvenance, DataQualityScore,
    DatasetTier, DatasetSplit, DatasetVersion, TrainingConsentRecord,
    LicenseStatus, ApprovalState, SourceType, ModelDeploymentState,
    RevalidationState, DatasetImpactReport
)
from python.foundation.platform import FashionDataPlatform
from python.foundation.quality import DataQualityGate, DataLeakageDetector, ContentHasher
from python.foundation.pairs import (
    ImagePatternPair, SketchPatternPair, TextPatternPair,
    Image3DPair, Pattern3DPair, GarmentConstructionPair,
    MaterialLearningPair, FitLearningPair
)
from python.foundation.feedback import (
    DesignerFeedback, FeedbackType, FeedbackCategory, FeedbackConfidence,
    DesignerPreferenceModel, FeedbackStore
)
from python.foundation.active_learning import (
    ActiveLearningSelector, UncertaintyScore, ModelPrediction,
    ModelDisagreementQueue, AnnotationTaskType
)
from python.foundation.model import (
    FashionFoundationModel, ModelTask, FallbackModelProvider, UncertaintyHead
)
from python.foundation.registry import (
    FoundationModelRegistry, FoundationModelRecord, ModelLineage,
    ModelPromotionChecklist, ModelImprovementPolicy, ModelDeploymentState as RegDeployState
)
from python.foundation.evaluation import (
    FashionModelEvaluator, ModelRegressionChecker, DriftDetector,
    ContinuousModelEvaluator, EvaluationReport, DomainType
)
from python.foundation.retrieval import (
    FashionRetrievalEngine, EmbeddingIndex, EmbeddingRecord
)
from python.foundation.edge import (
    EdgeModelExporter, QuantizationMode, BatchInferenceRunner
)
from python.foundation.jobs import (
    FoundationTrainingJob, EvaluationJob, DatasetCurationJob,
    ModelPromotionJob, RetrainingGovernanceCheck, JobStatus
)
from python.foundation.security import FoundationSecurityGuard, DatasetImpactAnalyzer


def _make_platform(workspace: str = "ws_test") -> FashionDataPlatform:
    return FashionDataPlatform(workspace)


def _make_sample(platform: FashionDataPlatform, sample_id: str, workspace: str = "ws_test",
                 license: LicenseStatus = LicenseStatus.APPROVED,
                 content: bytes = b"mock_content_data") -> FashionTrainingSample:
    return platform.ingest_sample(
        sample_id=sample_id,
        workspace=workspace,
        project="proj_01",
        revision=f"rev_{sample_id}",
        source_asset=f"asset_{sample_id}.jpg",
        source_type=SourceType.IMAGE,
        license=license,
        creator="designer_a",
        content=content,
        annotations={"garment_type": "T_SHIRT", "components": ["FRONT", "BACK"], "seams": 4,
                     "material": "COTTON", "color": "WHITE"},
        garment_type="T_SHIRT",
    )


def _make_model_record(version_id: str = "mv_001", dataset_version: str = "dsv_001") -> FoundationModelRecord:
    lineage = ModelLineage(
        dataset_version_id=dataset_version,
        code_version="v1.0.0",
        config={"lr": 1e-4, "batch_size": 32},
        training_seed=42,
        training_run_id="run_001",
    )
    return FoundationModelRecord(
        version_id=version_id,
        model_id="fashion_foundation",
        version_name=f"fashion_foundation_{version_id}",
        lineage=lineage,
        metrics={"accuracy": 0.85, "fit_error": 3.5, "manufacturing_validity": 0.90, "landmark_error": 2.1},
    )


class TestPhase22FoundationPlatform(unittest.TestCase):

    # ------------------------------------------------------------------
    # Test 1 — Sample ingestion with provenance & dataset assignment
    # ------------------------------------------------------------------
    def test_01_acceptance_sample_ingestion_with_provenance(self):
        platform = _make_platform()
        sample = _make_sample(platform, "s_001")

        self.assertEqual(sample.sample_id, "s_001")
        self.assertEqual(sample.provenance.workspace, "ws_test")
        self.assertEqual(sample.provenance.project, "proj_01")
        self.assertEqual(sample.provenance.license, LicenseStatus.APPROVED)
        self.assertEqual(sample.tier, DatasetTier.RAW)
        self.assertNotEqual(sample.sha256, "")

        # Assign split
        sample = platform.assign_split("s_001", DatasetSplit.TRAIN)
        self.assertEqual(sample.split, DatasetSplit.TRAIN)

        # Create dataset version
        version = platform.create_version("v1.0", "Initial version")
        self.assertGreater(version.sample_count, 0)
        self.assertTrue(version.locked)
        self.assertIn("TRAIN", version.splits)

    # ------------------------------------------------------------------
    # Test 2 — Duplicate sample deduplication
    # ------------------------------------------------------------------
    def test_02_acceptance_duplicate_deduplication(self):
        platform = _make_platform()
        content = b"unique_garment_pixel_data_001"
        _make_sample(platform, "s_dup_01", content=content)

        with self.assertRaises(ValueError) as ctx:
            _make_sample(platform, "s_dup_02", content=content)

        self.assertIn("DUPLICATE", str(ctx.exception))

    # ------------------------------------------------------------------
    # Test 3 — Unknown license rejection
    # ------------------------------------------------------------------
    def test_03_acceptance_unknown_license_rejection(self):
        platform = _make_platform()

        with self.assertRaises(PermissionError) as ctx:
            _make_sample(platform, "s_bad_lic", license=LicenseStatus.UNKNOWN)

        self.assertIn("LICENSE_REJECTED", str(ctx.exception))

    # ------------------------------------------------------------------
    # Test 4 — Designer correction feedback record
    # ------------------------------------------------------------------
    def test_04_acceptance_designer_correction_feedback(self):
        store = FeedbackStore()
        feedback = DesignerFeedback.explicit_correction(
            workspace="ws_studio",
            designer_id="designer_a",
            target_id="cand_001",
            category=FeedbackCategory.SILHOUETTE,
            before={"ease_chest": 5.0},
            after={"ease_chest": 8.0},
            reason="Needs more relaxed fit",
        )
        store.record(feedback)

        records = store.get_for_workspace("ws_studio")
        self.assertEqual(len(records), 1)
        self.assertEqual(records[0].confidence, FeedbackConfidence.HIGH)
        self.assertEqual(records[0].feedback_type, FeedbackType.CORRECTED)
        self.assertEqual(records[0].reason, "Needs more relaxed fit")

    # ------------------------------------------------------------------
    # Test 5 — High uncertainty → active learning selection
    # ------------------------------------------------------------------
    def test_05_acceptance_high_uncertainty_active_learning(self):
        selector = ActiveLearningSelector()
        scores = [
            UncertaintyScore("s_hi_1", "mv_001", uncertainty=0.85, task="garment_classification"),
            UncertaintyScore("s_lo_1", "mv_001", uncertainty=0.20, task="garment_classification"),
            UncertaintyScore("s_hi_2", "mv_001", uncertainty=0.92, task="garment_classification"),
        ]
        tasks = selector.select_from_uncertainty(scores, top_k=5)

        self.assertEqual(len(tasks), 2)   # Only 2 above threshold (0.5)
        self.assertEqual(tasks[0].sample_id, "s_hi_2")   # Highest uncertainty first

    # ------------------------------------------------------------------
    # Test 6 — Model disagreement → human review queue
    # ------------------------------------------------------------------
    def test_06_acceptance_model_disagreement_queue(self):
        selector = ActiveLearningSelector()
        predictions = [
            ModelPrediction("heuristic", "h_v1", "garment_classification", "T_SHIRT", confidence=0.95),
            ModelPrediction("foundation", "f_v1", "garment_classification", "SHIRT", confidence=0.40),
        ]
        task = selector.select_from_disagreement("s_ambiguous", "garment_classification", predictions)

        self.assertIsNotNone(task)
        self.assertEqual(task.sample_id, "s_ambiguous")
        self.assertGreater(selector.disagreement_queue.pending[0].disagreement_score, 0.0)

    # ------------------------------------------------------------------
    # Test 7 — Candidate shadow run → zero production mutation
    # ------------------------------------------------------------------
    def test_07_acceptance_shadow_run_no_production_mutation(self):
        registry = FoundationModelRegistry()

        # Register & promote production model
        prod_record = _make_model_record("mv_prod")
        registry.register(prod_record)
        checklist = ModelPromotionChecklist(
            benchmark_passed=True, calibration_passed=True,
            domain_validation_passed=True, security_validation_passed=True,
            regression_check_passed=True, human_approved=True, approved_by="lead_eng"
        )
        registry.promote_to_production("mv_prod", checklist)

        # Register candidate and promote to SHADOW
        cand_record = _make_model_record("mv_cand")
        registry.register(cand_record)
        registry.promote_to_shadow("mv_cand")

        # Production model unchanged
        production = registry.get_production()
        self.assertEqual(production.version_id, "mv_prod")
        self.assertEqual(production.deployment_state, ModelDeploymentState.PRODUCTION)

        shadow = registry.get("mv_cand")
        self.assertEqual(shadow.deployment_state, ModelDeploymentState.SHADOW)

    # ------------------------------------------------------------------
    # Test 8 — Candidate model regression → promotion blocked
    # ------------------------------------------------------------------
    def test_08_acceptance_model_regression_promotion_blocked(self):
        evaluator = FashionModelEvaluator()
        checker = ModelRegressionChecker()

        preds_prod = [{"garment_type": "T_SHIRT", "length_cm": 70.0, "garment_family": "T_SHIRT", "domain": "SYNTHETIC"}]
        gt = [{"garment_type": "T_SHIRT", "length_cm": 70.0, "garment_family": "T_SHIRT", "domain": "SYNTHETIC"}]
        preds_cand = [{"garment_type": "SHIRT", "length_cm": 80.0, "garment_family": "T_SHIRT", "domain": "SYNTHETIC"}]

        prod_report = evaluator.evaluate("mv_prod", "dsv_001", preds_prod, gt)
        cand_report = evaluator.evaluate("mv_cand", "dsv_001", preds_cand, gt)

        comparison = checker.check(cand_report, prod_report, tolerance=0.01)
        self.assertTrue(comparison.regression_detected)
        self.assertGreater(len(comparison.regression_details), 0)

    # ------------------------------------------------------------------
    # Test 9 — Approved candidate → production only after human approval
    # ------------------------------------------------------------------
    def test_09_acceptance_production_requires_human_approval(self):
        registry = FoundationModelRegistry()
        record = _make_model_record("mv_cand_09")
        registry.register(record)
        registry.promote_to_shadow("mv_cand_09")

        # Incomplete checklist — must be blocked
        incomplete_checklist = ModelPromotionChecklist(
            benchmark_passed=True, calibration_passed=True,
            human_approved=False  # Missing human approval
        )
        with self.assertRaises(PermissionError) as ctx:
            registry.promote_to_production("mv_cand_09", incomplete_checklist)

        self.assertIn("PROMOTION_BLOCKED", str(ctx.exception))
        self.assertIn("human_approved", str(ctx.exception))

    # ------------------------------------------------------------------
    # Test 10 — Production rollback → previous model restored
    # ------------------------------------------------------------------
    def test_10_acceptance_production_rollback(self):
        registry = FoundationModelRegistry()

        checklist = ModelPromotionChecklist(
            benchmark_passed=True, calibration_passed=True,
            domain_validation_passed=True, security_validation_passed=True,
            regression_check_passed=True, human_approved=True, approved_by="eng_lead"
        )

        # Promote v1 → production
        r1 = _make_model_record("mv_v1")
        registry.register(r1)
        registry.promote_to_production("mv_v1", checklist)

        # Promote v2 → production (v1 goes to deprecated + rollback stack)
        r2 = _make_model_record("mv_v2")
        registry.register(r2)
        registry.promote_to_production("mv_v2", checklist)
        self.assertEqual(registry.get_production().version_id, "mv_v2")

        # Rollback → v1 restored
        restored = registry.rollback()
        self.assertEqual(restored.version_id, "mv_v1")
        self.assertEqual(restored.deployment_state, ModelDeploymentState.PRODUCTION)

    # ------------------------------------------------------------------
    # Test 11 — Private design → training access denied without consent
    # ------------------------------------------------------------------
    def test_11_acceptance_private_design_no_consent(self):
        platform = _make_platform()

        with self.assertRaises(PermissionError) as ctx:
            platform.ingest_sample(
                sample_id="s_private",
                workspace="ws_test",
                project="proj_private",
                revision="rev_p",
                source_asset="private_design.jpg",
                source_type=SourceType.IMAGE,
                license=LicenseStatus.APPROVED,
                creator="designer_secret",
                content=b"private_design_data",
                is_private=True,
            )
        self.assertIn("CONSENT_REQUIRED", str(ctx.exception))

    # ------------------------------------------------------------------
    # Test 12 — Dataset deletion → dependency impact report
    # ------------------------------------------------------------------
    def test_12_acceptance_dataset_deletion_impact(self):
        analyzer = DatasetImpactAnalyzer()
        registry = FoundationModelRegistry()
        record = _make_model_record("mv_dep", "dsv_dep")
        registry.register(record)

        analyzer.register_sample_use("s_dep_001", "dsv_dep", "mv_dep")
        report = analyzer.analyze_deletion("s_dep_001", registry)

        self.assertIn("dsv_dep", report.affected_dataset_versions)
        self.assertIn("mv_dep", report.affected_model_versions)
        self.assertIn("mv_dep", report.models_requiring_revalidation)
        # Confirm registry was updated
        self.assertEqual(
            registry.get("mv_dep").revalidation_state,
            RevalidationState.REVALIDATION_REQUIRED
        )

    # ------------------------------------------------------------------
    # Test 13 — Model replay reproducibility
    # ------------------------------------------------------------------
    def test_13_acceptance_model_replay_reproducibility(self):
        model = FashionFoundationModel(
            model_id="fashion_foundation",
            model_version="1.0.0",
            dataset_version="dsv_fixed",
        )
        inputs = {"garment_type": "T_SHIRT", "image_ref": "img_001.jpg"}

        result1 = model.predict(ModelTask.GARMENT_CLASSIFICATION, inputs)
        result2 = model.predict(ModelTask.GARMENT_CLASSIFICATION, inputs)

        self.assertEqual(result1.value, result2.value)
        self.assertEqual(result1.model_version, result2.model_version)
        self.assertEqual(result1.dataset_version, result2.dataset_version)

    # ------------------------------------------------------------------
    # Test 14 — Real-world vs. synthetic metrics reported separately
    # ------------------------------------------------------------------
    def test_14_acceptance_real_world_synthetic_separate_metrics(self):
        evaluator = FashionModelEvaluator()
        preds = [
            {"garment_type": "T_SHIRT", "length_cm": 70.0},
            {"garment_type": "T_SHIRT", "length_cm": 70.0},
            {"garment_type": "SHIRT", "length_cm": 75.0},
        ]
        gt = [
            {"garment_type": "T_SHIRT", "length_cm": 70.0, "domain": "SYNTHETIC", "garment_family": "T_SHIRT"},
            {"garment_type": "T_SHIRT", "length_cm": 70.0, "domain": "REAL_WORLD", "garment_family": "T_SHIRT"},
            {"garment_type": "SHIRT", "length_cm": 70.0, "domain": "REAL_WORLD", "garment_family": "SHIRT"},
        ]
        report = evaluator.evaluate("mv_001", "dsv_001", preds, gt)

        self.assertIsNotNone(report.synthetic_accuracy)
        self.assertIsNotNone(report.real_world_accuracy)
        self.assertIsNotNone(report.domain_gap)
        self.assertGreaterEqual(report.domain_gap, 0.0)

    # ------------------------------------------------------------------
    # Test 15 — Quantized model parity within tolerance
    # ------------------------------------------------------------------
    def test_15_acceptance_quantized_model_parity(self):
        exporter = EdgeModelExporter()
        pytorch_out = [0.85, 0.10, 0.05]
        onnx_out = [0.8501, 0.0999, 0.0500]
        quantized_fp16 = [0.850, 0.100, 0.050]
        quantized_int8 = [0.849, 0.101, 0.050]

        result_fp16 = exporter.verify_parity(pytorch_out, onnx_out, quantized_fp16, QuantizationMode.FP16)
        result_int8 = exporter.verify_parity(pytorch_out, onnx_out, quantized_int8, QuantizationMode.INT8)

        self.assertTrue(result_fp16.all_pass)
        self.assertTrue(result_int8.all_pass)   # INT8 uses relaxed tolerance

    # ------------------------------------------------------------------
    # Test 16 — Production drift → alert only, no auto-retrain
    # ------------------------------------------------------------------
    def test_16_acceptance_drift_alert_only_no_auto_retrain(self):
        detector = DriftDetector()
        baseline = {"accuracy": 0.90, "fit_error": 3.0}
        current = {"accuracy": 0.78, "fit_error": 4.5}

        alerts = detector.check(current, baseline)

        self.assertGreater(len(alerts), 0)
        for alert in alerts:
            self.assertFalse(alert.auto_retrain, "Drift must NEVER trigger auto-retraining.")

    # ------------------------------------------------------------------
    # Test 17 — Human rejection → preference signal recorded
    # ------------------------------------------------------------------
    def test_17_acceptance_rejection_preference_signal(self):
        store = FeedbackStore()
        feedback = DesignerFeedback.rejection(
            workspace="ws_pref",
            designer_id="designer_b",
            target_id="cand_pref_01",
            category=FeedbackCategory.MATERIAL,
            reason="Too shiny — prefer matte finish",
        )
        store.record(feedback)

        model = store.get_preference_model("ws_pref")
        signals = model.get_signals(FeedbackCategory.MATERIAL)

        self.assertGreater(len(signals), 0)
        self.assertEqual(signals[0].category, FeedbackCategory.MATERIAL)

    # ------------------------------------------------------------------
    # Test 18 — Cross-workspace attempt → PERMISSION_DENIED
    # ------------------------------------------------------------------
    def test_18_acceptance_cross_workspace_permission_denied(self):
        platform = _make_platform("ws_owner")
        _make_sample(platform, "s_isolated", workspace="ws_owner")

        with self.assertRaises(PermissionError) as ctx:
            platform.get_sample("s_isolated", requesting_workspace="ws_attacker")

        self.assertIn("PERMISSION_DENIED", str(ctx.exception))

    # ------------------------------------------------------------------
    # Test 19 — Malformed asset → safe rejection
    # ------------------------------------------------------------------
    def test_19_acceptance_malformed_asset_safe_rejection(self):
        guard = FoundationSecurityGuard()

        empty_result = guard.validate_asset("malformed.jpg", b"")
        self.assertFalse(empty_result["valid"])
        self.assertEqual(empty_result["reason"], "EMPTY_CONTENT")

        large_content = b"x" * (51 * 1024 * 1024)  # 51MB
        large_result = guard.validate_asset("huge.jpg", large_content)
        self.assertFalse(large_result["valid"])
        self.assertEqual(large_result["reason"], "EXCEEDS_SIZE_LIMIT")

    # ------------------------------------------------------------------
    # Test 20 — Model promotion without checklist → BLOCKED
    # ------------------------------------------------------------------
    def test_20_acceptance_promotion_without_checklist_blocked(self):
        registry = FoundationModelRegistry()
        record = _make_model_record("mv_incomplete")
        registry.register(record)
        registry.promote_to_shadow("mv_incomplete")

        # Attempt promotion with empty checklist
        with self.assertRaises(PermissionError) as ctx:
            registry.promote_to_production("mv_incomplete", ModelPromotionChecklist())

        self.assertIn("PROMOTION_BLOCKED", str(ctx.exception))


class TestPhase22DataPlatformExtras(unittest.TestCase):

    def test_multimodal_pairs_coverage(self):
        """Verify all 8 multimodal pair types can be instantiated."""
        pairs = [
            ImagePatternPair("p1", "s1", "img.jpg", {"length_cm": 70.0}),
            SketchPatternPair("p2", "s2", "sketch.jpg", "graph.json"),
            TextPatternPair("p3", "s3", "A relaxed T-shirt", "T_SHIRT", {"length_cm": 70.0}),
            Image3DPair("p4", "s4", "img.jpg", "mesh.obj"),
            Pattern3DPair("p5", "s5", "pattern.dxf", "sim.bin"),
            GarmentConstructionPair("p6", "s6", "img.jpg", "graph.json", "T_SHIRT"),
            MaterialLearningPair("p7", "s7", "mat.jpg", "COTTON", {"roughness": 0.5}, {"bending_stiffness": 0.3}, measured=False),
            FitLearningPair("p8", "s8", "pattern.dxf", "avatar.fbx", "sim.bin", {"ease_actual": 6.0}),
        ]
        self.assertEqual(len(pairs), 8)
        # MaterialLearningPair: physical params must NOT be treated as measurements when measured=False
        mat_pair = pairs[6]
        self.assertFalse(mat_pair.measured)

    def test_training_job_checkpointing_and_cancellation(self):
        """Job cancellation leaves last valid checkpoint."""
        job = FoundationTrainingJob(
            job_id="job_01", model_id="fm_01", dataset_version_id="dsv_01"
        )
        job.start()
        job.current_epoch = 3
        cp = job.checkpoint({"loss": 0.45, "val_accuracy": 0.82})
        job.cancel()

        self.assertEqual(job.status, JobStatus.CANCELLED)
        self.assertIsNotNone(job.last_checkpoint)
        self.assertEqual(job.last_checkpoint.epoch, 3)

    def test_retraining_governance_requires_evidence(self):
        """Retraining must not proceed without evidence + human approval."""
        gov = RetrainingGovernanceCheck()

        # Not justified without human approval
        result = gov.evaluate(drift_score=0.30, feedback_sample_count=150, disagreement_case_count=15, human_approved=False)
        self.assertFalse(result["justified"])

        # Justified with evidence + human approval
        result = gov.evaluate(drift_score=0.30, feedback_sample_count=150, disagreement_case_count=15, human_approved=True)
        self.assertTrue(result["justified"])

    def test_retrieval_engine_approved_filter(self):
        """Retrieval engine must prefer approved samples."""
        engine = FashionRetrievalEngine()
        index = EmbeddingIndex("idx_1", "dsv_001", "emb_v1", "DESIGN")

        # Add one approved, one pending
        index.add(EmbeddingRecord("s_approved", [1.0, 0.0, 0.0], "DESIGN", "emb_v1", "dsv_001",
                                  tier="GOLD", approval_state="APPROVED"))
        index.add(EmbeddingRecord("s_pending", [1.0, 0.0, 0.0], "DESIGN", "emb_v1", "dsv_001",
                                  tier="RAW", approval_state="PENDING"))
        engine.register_index("DESIGN", index)

        results = engine.retrieve_similar_approved([1.0, 0.0, 0.0], top_k=5)

        for r in results:
            self.assertIn("approved", r.retrieval_reason.lower())

    def test_batch_inference_runner(self):
        """Batch inference supports single, batch, and collection modes."""
        runner = BatchInferenceRunner()
        single = runner.run_single("mv_1", {"garment_type": "T_SHIRT"})
        batch = runner.run_batch("mv_1", [{"garment_type": "T_SHIRT"}, {"garment_type": "SHIRT"}])
        collection = runner.run_collection("mv_1", [{"garment_type": "DRESS"}])

        self.assertEqual(single.mode, "SINGLE")
        self.assertEqual(batch.mode, "BATCH")
        self.assertEqual(collection.mode, "COLLECTION")
        self.assertEqual(batch.sample_count, 2)

    def test_uncertainty_head_explicit(self):
        """Uncertainty must remain explicit — never silently collapsed."""
        head = UncertaintyHead()
        from python.foundation.model import ModelTask
        unc, breakdown = head.estimate(ModelTask.GARMENT_CLASSIFICATION, [2.0, 0.5, 0.1])

        self.assertGreater(unc, 0.0)
        self.assertLessEqual(unc, 1.0)
        self.assertGreater(len(breakdown), 0)

    def test_feedback_cross_workspace_isolation(self):
        """Feedback must not cross workspace boundaries."""
        store = FeedbackStore()
        feedback = DesignerFeedback.rejection("ws_a", "d1", "cand_1", FeedbackCategory.COLOR, "Wrong color")
        store.record(feedback)

        with self.assertRaises(PermissionError):
            store.get_for_workspace_cross_check("ws_a", "ws_b")

    def test_dataset_version_immutable(self):
        """Dataset versions are immutable once created (locked=True)."""
        platform = _make_platform()
        _make_sample(platform, "s_lock")
        version = platform.create_version("locked_v1")
        self.assertTrue(version.locked)

    def test_continuous_evaluator_drift_no_auto_retrain(self):
        """ContinuousModelEvaluator drift detection never auto-retrains."""
        cont_eval = ContinuousModelEvaluator()
        preds = [{"garment_type": "T_SHIRT", "length_cm": 70.0, "domain": "SYNTHETIC", "garment_family": "T_SHIRT"}]
        gt = [{"garment_type": "T_SHIRT", "length_cm": 70.0, "domain": "SYNTHETIC", "garment_family": "T_SHIRT"}]

        cont_eval.run_evaluation("mv_1", "dsv_1", preds, gt)
        # Second run with drift
        preds_drifted = [{"garment_type": "SHIRT", "length_cm": 80.0, "domain": "SYNTHETIC", "garment_family": "SHIRT"}]
        cont_eval.run_evaluation("mv_1", "dsv_1", preds_drifted, gt)

        for alert in cont_eval.drift_alerts:
            self.assertFalse(alert.auto_retrain)


if __name__ == "__main__":
    unittest.main()
