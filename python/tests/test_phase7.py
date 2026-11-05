"""
Phase 7 Regression & Benchmark Test Suite
"""
import unittest

from python.schemas.benchmark_schemas import DatasetSplit, ReconstructionQualityLevel
from python.vision.synthetic_dataset_generator import ControlledSyntheticDatasetGenerator
from python.vision.benchmark import ReconstructionBenchmark
from python.vision.comparator import BoundaryChamferDistance
from python.vision.reconstruction_objectives import CompositeReconstructionObjective
from python.vision.ablation_runner import AblationFramework
from python.tools.benchmark_tools import run_phase7_benchmark


class TestPhase7HighFidelityReconstruction(unittest.TestCase):

    def test_synthetic_dataset_generator_reproducibility(self):
        gen = ControlledSyntheticDatasetGenerator()
        obs1, gt1 = gen.generate_sample("s1", "T_SHIRT", DatasetSplit.TEST, seed=42)
        obs2, gt2 = gen.generate_sample("s1", "T_SHIRT", DatasetSplit.TEST, seed=42)
        
        self.assertEqual(gt1, gt2)
        self.assertEqual(obs1.garment_type, obs2.garment_type)
        self.assertEqual(obs1.camera_estimate.position, obs2.camera_estimate.position)

    def test_boundary_chamfer_distance(self):
        calc = BoundaryChamferDistance()
        from python.schemas.vision_schemas import BoundingBox
        box1 = BoundingBox(x=0.2, y=0.2, width=0.5, height=0.5)
        box2 = BoundingBox(x=0.22, y=0.22, width=0.48, height=0.48)

        res = calc.compute_distance(box1, box2)
        self.assertIn("mean_distance", res)
        self.assertLess(res["mean_distance"], 0.1)

    def test_composite_objective_physics_terms(self):
        obj = CompositeReconstructionObjective()
        from python.schemas.inverse_reconstruction_schemas import PatternHypothesis
        from python.schemas.vision_schemas import BoundingBox

        hyp = PatternHypothesis(
            hypothesis_id="h1",
            garment_type="T_SHIRT",
            generator_type="ParametricTShirtGenerator",
            parameters={"body_length": 0.65, "body_width": 0.48, "shoulder_width": 0.42},
            score=0.8,
        )
        gen = ControlledSyntheticDatasetGenerator()
        obs, _ = gen.generate_sample("s1", "T_SHIRT", DatasetSplit.TEST, seed=42)
        bbox = BoundingBox(x=0.25, y=0.15, width=0.48, height=0.65)

        scores = obj.evaluate(hyp, obs, bbox, [])
        self.assertIn("penetration_score", scores)
        self.assertIn("stretch_score", scores)
        self.assertIn("boundary_score", scores)
        self.assertGreater(scores["total_score"], 0.0)

    def test_reconstruction_benchmark_execution(self):
        bm = ReconstructionBenchmark()
        res = bm.run_benchmark(garment_types=["T_SHIRT"], samples_per_type=2, base_seed=123)

        self.assertEqual(res.total_samples, 2)
        self.assertGreater(res.successful_samples, 0)
        self.assertIn("parameter_mae", res.summary_metrics)
        self.assertLess(res.summary_metrics["normalized_param_error"].mean, 0.40)

    def test_ablation_framework(self):
        ablation = AblationFramework()
        res = ablation.run_ablation_study(samples_per_type=1)

        self.assertIn("full_composite", res)
        self.assertIn("no_physics", res)

    def test_phase7_benchmark_tool(self):
        tool_out = run_phase7_benchmark(garment_types=["T_SHIRT"], samples_per_type=1)
        self.assertIn("benchmark_id", tool_out)
        self.assertIn("summary_metrics", tool_out)


if __name__ == "__main__":
    unittest.main()
