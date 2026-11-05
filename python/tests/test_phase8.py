"""
Phase 8 Unit & Integration Test Suite — Learned Garment Priors and Hybrid Reconstruction
"""
import unittest
import os
import shutil
import tempfile

from python.schemas.vision_schemas import BoundingBox, GarmentLandmark, LandmarkType
from python.schemas.inverse_reconstruction_schemas import ReferenceGarmentObservation, CameraModel, ProjectionType
from python.schemas.learned_garment_schemas import LearnedPrediction, ModelMetadata
from python.ml.interface import FallbackModelProvider
from python.ml.registry import global_model_registry, ModelRegistry
from python.ml.models.garment_net import MultiTaskGarmentNet, HAS_TORCH
if HAS_TORCH:
    import torch
from python.ml.datasets.garment_dataset import GarmentDataset
from python.ml.training.trainer import GarmentModelTrainer, PyTorchGarmentModel, PyTorchModelProvider
from python.ml.training.onnx_exporter import export_pytorch_to_onnx, validate_onnx_parity, HAS_ONNX
from python.ml.evaluation.evaluator import ModelEvaluator
from python.ml.inference.service import LearnedGarmentModelService
from python.vision.reconstruction_engine import GarmentReconstructionEngine
from python.vision.benchmark import ReconstructionBenchmark
from python.tools.learned_reconstruction_tools import predict_garment_parameters, inspect_learned_prediction, compare_learned_vs_optimized


class TestPhase8LearnedHybridReconstruction(unittest.TestCase):
    """
    Test suite for Phase 8 components.
    """

    def setUp(self):
        self.tmp_dir = tempfile.mkdtemp()
        self.obs = ReferenceGarmentObservation(
            observation_id="test_obs_p8",
            garment_type="T_SHIRT",
            image_artifact_ids={"front": "art_test_p8"},
            views=["front"],
            segmentation={"front": BoundingBox(x=0.2, y=0.1, width=0.6, height=0.8)},
            landmarks={"front": [
                GarmentLandmark(id="lm_1", type=LandmarkType.NECK_CENTER, x=0.5, y=0.2, confidence=0.9),
                GarmentLandmark(id="lm_2", type=LandmarkType.LEFT_SHOULDER, x=0.3, y=0.25, confidence=0.9),
            ]},
            camera_estimate=CameraModel(position=[0, 1, 2.5], orientation=[0, 0, 0], focal_length=50.0, projection_type=ProjectionType.PERSPECTIVE, confidence=0.9),
            scale_reference=1.70,
            confidence=0.90,
        )

    def tearDown(self):
        shutil.rmtree(self.tmp_dir, ignore_errors=True)

    def test_fallback_model_provider(self):
        fallback = FallbackModelProvider()
        pred = fallback.predict(self.obs)
        self.assertEqual(pred.garment_type, "T_SHIRT")
        self.assertTrue(pred.is_fallback)
        self.assertIn("body_length", pred.parameters)
        self.assertGreater(pred.parameters["body_length"].value, 0.0)

    def test_model_registry(self):
        reg = ModelRegistry()
        m = reg.get_model("v7.0-fallback")
        self.assertIsNotNone(m)
        pred = m.predict(self.obs)
        self.assertTrue(pred.is_fallback)

    def test_multitask_garment_net_forward(self):
        if not HAS_TORCH:
            self.skipTest("PyTorch not installed.")

        net = MultiTaskGarmentNet()
        dummy_img = torch.zeros(2, 4, 64, 64)
        dummy_lm = torch.zeros(2, 16 * 3)
        type_logits, params, log_var, comps, fused = net(dummy_img, dummy_lm)

        self.assertEqual(type_logits.shape, (2, 6))
        self.assertEqual(params.shape, (2, 8))
        self.assertEqual(log_var.shape, (2, 8))
        self.assertEqual(comps.shape, (2, 6))
        self.assertEqual(fused.shape, (2, 128))

    def test_garment_dataset_and_trainer(self):
        if not HAS_TORCH:
            self.skipTest("PyTorch not installed.")

        ds = GarmentDataset(num_samples_per_type=2, base_seed=4000)
        self.assertEqual(len(ds), 12)

        trainer = GarmentModelTrainer()
        metrics = trainer.train(ds, epochs=1, batch_size=4)
        self.assertIn("total_loss", metrics)

        ckpt_path = os.path.join(self.tmp_dir, "test_net.pt")
        meta = trainer.save_checkpoint(ckpt_path)
        self.assertTrue(os.path.exists(ckpt_path))
        self.assertEqual(meta.model_name, "MultiTaskGarmentNet")

    def test_onnx_export_and_parity(self):
        if not (HAS_TORCH and HAS_ONNX):
            self.skipTest("PyTorch or ONNX runtime not installed.")

        net = MultiTaskGarmentNet()
        onnx_path = os.path.join(self.tmp_dir, "model.onnx")
        exported = export_pytorch_to_onnx(net, onnx_path)
        self.assertTrue(exported)
        self.assertTrue(os.path.exists(onnx_path))

        is_valid, stats = validate_onnx_parity(net, onnx_path)
        self.assertTrue(is_valid)
        self.assertLessEqual(stats["max_diff"], 1e-3)

    def test_model_evaluator(self):
        fallback = FallbackModelProvider()
        eval_samples = [(self.obs, {"body_length": 0.65, "body_width": 0.48}, "T_SHIRT")]
        metrics = ModelEvaluator.evaluate_model(fallback, eval_samples)
        self.assertEqual(metrics["type_accuracy"], 1.0)
        self.assertIn("body_length", metrics["parameter_metrics"])

    def test_learned_service_and_hybrid_reconstruction(self):
        service = LearnedGarmentModelService()
        pred, hyps = service.generate_ranked_hypotheses(self.obs, top_k=3)
        self.assertGreater(len(hyps), 0)
        self.assertEqual(hyps[0].garment_type, pred.garment_type)

        engine = GarmentReconstructionEngine()
        res = engine.reconstruct(self.obs, speed_mode="fast", use_learned_prior=True)
        self.assertIsNotNone(res.reconstruction_id)
        self.assertIn("learned_model_version", res.model_versions)

    def test_comparative_tri_pipeline_benchmark(self):
        bm = ReconstructionBenchmark()
        comp_res = bm.run_comparative_benchmark(garment_types=["T_SHIRT"], samples_per_type=1, base_seed=900)
        self.assertIn("pipeline_a_heuristic_opt", comp_res)
        self.assertIn("pipeline_b_learned_opt", comp_res)
        self.assertIn("pipeline_c_learned_only", comp_res)

    def test_learned_reconstruction_ai_tools(self):
        pred_dict = predict_garment_parameters(self.obs.model_dump())
        self.assertIn("garment_type", pred_dict)

        meta_dict = inspect_learned_prediction()
        self.assertIn("model_name", meta_dict)

        comp_dict = compare_learned_vs_optimized(garment_types=["T_SHIRT"], samples_per_type=1)
        self.assertIn("pipeline_a_summary", comp_dict)


if __name__ == "__main__":
    unittest.main()
