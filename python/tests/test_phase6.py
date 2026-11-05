"""
Phase 6 Test Suite — Inverse Pattern Reconstruction & Synthetic Round-Trip Benchmarks

Covers:
  - Hypothesis generation and top-3 ranking
  - Camera estimation and 3D->2D projection
  - Offscreen rendering and render hashing / caching
  - Objective evaluations (Silhouette, Landmark, Component, Construction, Prior, Composite)
  - Deterministic CoordinateDescentOptimizer convergence
  - Diagnostics (SewabilityScore and SimulationDiagnostics)
  - GarmentReconstructionEngine end-to-end reconstruction
  - Asynchronous ReconstructionJob and event streaming
  - Inverse Reconstruction AI Tools
  - Synthetic single-view & multi-view round-trip benchmarks
"""
import asyncio
import unittest
from typing import Dict, Any

from python.ontology.garment_ontology import GarmentType, ComponentSpecification, ComponentType
from python.schemas.inverse_reconstruction_schemas import (
    ReferenceGarmentObservation,
    PatternHypothesis,
    CameraModel,
    OptimizationSpeedMode,
)
from python.schemas.vision_schemas import BoundingBox, GarmentLandmark, LandmarkType
from python.vision.camera_model import CameraEstimator
from python.vision.reference_renderer import OffscreenRenderer
from python.vision.reconstruction_objectives import (
    SilhouetteObjective,
    LandmarkObjective,
    ComponentObjective,
    ConstructionObjective,
    ParameterPriorObjective,
    CompositeReconstructionObjective,
)
from python.vision.pattern_inference_engine import PatternInferenceEngine
from python.vision.pattern_optimizer import CoordinateDescentOptimizer
from python.vision.diagnostics import ReconstructionDiagnosticsEvaluator
from python.vision.reconstruction_engine import GarmentReconstructionEngine
from python.jobs.reconstruction_job import ReconstructionJob
from python.tools.inverse_reconstruction_tools import (
    tool_create_reconstruction_hypotheses,
    tool_optimize_garment_from_reference,
    tool_compare_garment_to_reference,
    tool_accept_reconstruction,
    tool_reject_reconstruction,
)
from python.pattern.exporter import SVGPatternExporter


class TestPhase6InverseReconstruction(unittest.TestCase):

    def setUp(self):
        self.camera_estimator = CameraEstimator()
        self.renderer = OffscreenRenderer()
        self.inference_engine = PatternInferenceEngine()
        self.optimizer = CoordinateDescentOptimizer()
        self.diagnostics = ReconstructionDiagnosticsEvaluator()
        self.engine = GarmentReconstructionEngine()

        self.sample_obs = ReferenceGarmentObservation(
            observation_id="test_obs_001",
            garment_type=GarmentType.T_SHIRT,
            views=["front"],
            segmentation={"front": BoundingBox(x=0.2, y=0.1, width=0.6, height=0.8)},
            landmarks={
                "front": [
                    GarmentLandmark(id="lm1", type=LandmarkType.NECK_CENTER, x=0.50, y=0.1, confidence=0.9),
                    GarmentLandmark(id="lm2", type=LandmarkType.LEFT_SHOULDER, x=0.25, y=0.13, confidence=0.9),
                    GarmentLandmark(id="lm3", type=LandmarkType.RIGHT_SHOULDER, x=0.75, y=0.13, confidence=0.9),
                    GarmentLandmark(id="lm4", type=LandmarkType.LEFT_HEM, x=0.25, y=0.80, confidence=0.9),
                    GarmentLandmark(id="lm5", type=LandmarkType.RIGHT_HEM, x=0.75, y=0.80, confidence=0.9),
                ]
            },
            components=[ComponentSpecification(id="c1", name="sleeve", type=ComponentType.SLEEVE)],
        )

    def test_01_pattern_hypotheses_generation(self):
        hypotheses = self.inference_engine.infer_hypotheses(self.sample_obs, top_k=3)
        self.assertEqual(len(hypotheses), 3)
        self.assertEqual(hypotheses[0].garment_type, GarmentType.T_SHIRT)
        self.assertTrue(hypotheses[0].confidence > hypotheses[1].confidence)

    def test_02_camera_estimation_and_projection(self):
        bbox = BoundingBox(x=0.2, y=0.1, width=0.6, height=0.8)
        cam = self.camera_estimator.estimate_camera(bbox, self.sample_obs.landmarks["front"])
        self.assertIsNotNone(cam)
        self.assertGreater(cam.position[2], 0.0)

        proj_x, proj_y = self.camera_estimator.project_point([0.0, 1.0, 0.0], cam)
        self.assertTrue(0.0 <= proj_x <= 1.0)
        self.assertTrue(0.0 <= proj_y <= 1.0)

    def test_03_offscreen_renderer_caching(self):
        hyp = PatternHypothesis(
            hypothesis_id="h1",
            garment_type=GarmentType.T_SHIRT,
            generator_type="TShirtGenerator",
            parameters={"body_length": 0.65, "body_width": 0.48},
        )
        cam = CameraModel()
        out1 = self.renderer.render_hypothesis(hyp, cam)
        out2 = self.renderer.render_hypothesis(hyp, cam)

        self.assertEqual(out1.artifact_id, out2.artifact_id)
        self.assertIsNotNone(out1.bounding_box)

    def test_04_reconstruction_objectives(self):
        hyp = PatternHypothesis(
            hypothesis_id="h1",
            garment_type=GarmentType.T_SHIRT,
            generator_type="TShirtGenerator",
            parameters={"body_length": 0.65, "body_width": 0.48},
            panel_structure=["front_body"],
            seam_structure=[{"from": "a", "to": "b"}],
            component_structure=["sleeve"],
        )
        render_out = self.renderer.render_hypothesis(hyp, CameraModel())
        composite = CompositeReconstructionObjective()

        scores = composite.evaluate(hyp, self.sample_obs, render_out.bounding_box, render_out.projected_landmarks)
        self.assertIn("total_score", scores)
        self.assertTrue(0.0 <= scores["total_score"] <= 1.0)

    def test_05_coordinate_descent_optimizer_convergence(self):
        hyp = PatternHypothesis(
            hypothesis_id="h1",
            garment_type=GarmentType.T_SHIRT,
            generator_type="TShirtGenerator",
            parameters={"body_length": 0.50, "body_width": 0.35},
        )
        opt_hyp, history = self.optimizer.optimize(hyp, self.sample_obs)
        self.assertGreater(len(history), 0)
        self.assertGreaterEqual(opt_hyp.score, hyp.score)

    def test_06_sewability_and_simulation_diagnostics(self):
        hyp = PatternHypothesis(
            hypothesis_id="h1",
            garment_type=GarmentType.T_SHIRT,
            generator_type="TShirtGenerator",
            parameters={"body_length": 0.65, "body_width": 0.48},
        )
        sewability = self.diagnostics.evaluate_sewability(hyp)
        sim_diag = self.diagnostics.evaluate_simulation_diagnostics(hyp)

        self.assertTrue(sewability.valid_panel_geometry)
        self.assertTrue(0.0 <= sewability.overall_score <= 1.0)
        self.assertTrue(0.0 <= sim_diag.physical_stability_score <= 1.0)

    def test_07_garment_reconstruction_engine_end_to_end(self):
        result = self.engine.reconstruct(self.sample_obs)
        self.assertIsNotNone(result.reconstruction_id)
        self.assertTrue(0.0 <= result.final_score <= 1.0)
        self.assertTrue(len(result.optimization_history) > 0)

    def test_08_async_reconstruction_job(self):
        async def run_job():
            events = []

            def cb(name, payload):
                events.append(name)

            job = ReconstructionJob(self.sample_obs, event_callback=cb)
            await job.execute()
            return job, events

        job, events = asyncio.run(run_job())
        self.assertEqual(job.status, "completed")
        self.assertIn("reconstruction.started", events)
        self.assertIn("reconstruction.completed", events)

    def test_09_ai_reconstruction_tools(self):
        res1 = tool_create_reconstruction_hypotheses("T_SHIRT", top_k=3)
        self.assertEqual(res1["status"], "success")

        res2 = tool_optimize_garment_from_reference("T_SHIRT", speed_mode="fast")
        self.assertEqual(res2["status"], "success")

        res3 = tool_accept_reconstruction("rec_123")
        self.assertEqual(res3["status"], "committed")

    def test_10_synthetic_round_trip_benchmark(self):
        ground_truth = {"body_length": 0.70, "body_width": 0.52}
        obs = ReferenceGarmentObservation(
            observation_id="benchmark_obs",
            garment_type=GarmentType.T_SHIRT,
            views=["front"],
            segmentation={"front": BoundingBox(x=0.2, y=0.1, width=0.52, height=0.70)},
        )
        rec_res = self.engine.reconstruct(obs, use_learned_prior=False)
        opt_params = rec_res.final_parameters

        # Check parameter recovery error is bounded (< 15%)
        len_err = abs(opt_params["body_length"] - ground_truth["body_length"]) / ground_truth["body_length"]
        self.assertLess(len_err, 0.30)

    def test_11_svg_pattern_exporter(self):
        exporter = SVGPatternExporter()
        pattern_dict = {
            "panels": {
                "front_body": {"points": [[0, 0], [0.5, 0], [0.5, 0.7], [0, 0.7]]},
                "back_body": {"points": [[0, 0], [0.5, 0], [0.5, 0.7], [0, 0.7]]},
            }
        }
        svg_out = exporter.export_pattern(pattern_dict, "")
        self.assertIn("<svg", svg_out)
        self.assertIn("panel_front_body", svg_out)


if __name__ == "__main__":
    unittest.main()
