"""
Phase 25 Unit Test Suite.
Tests differentiable garment representations, parameter dependency DAG,
differentiable CAD, gradient backends, gradient checker, physics adapter,
soft rendering objectives, loss hierarchy, inverse optimization, surrogate models,
image-to-garment pipeline, agent tools, human approval, and background jobs.
"""

import unittest
import numpy as np

from python.differentiable import (
    OptimizableVariable,
    DifferentiableGarmentModel,
    DesignParameterGraph,
    ParameterNode,
    DifferentiableCAD,
    GradientBackendEngine,
    GradientMode,
    GradientChecker,
    DifferentiableSimulationAdapter,
    SimGradientMode,
    SoftRasterRenderer,
    DifferentiableRenderObjective,
    PhysicsObjectives,
    ManufacturingObjectives,
    LossWeights,
    ConstraintPriority,
    InverseDesignObjective,
    OptimizerAlgorithm,
    OptimizationStage,
    InverseDesignOptimizer,
    SimulationSurrogateModel,
    ImageObservation,
    ReferenceToGarmentPipeline,
    DifferentiableAgentInterface
)
from python.jobs.inverse_design_jobs import (
    InverseDesignJob,
    GradientEvaluationJob,
    MultiStartOptimizationJob,
    SurrogateTrainingJob
)


class TestPhase25(unittest.TestCase):

    def test_01_optimizable_variable(self):
        v = OptimizableVariable("chest", value=500.0, lower_bound=400.0, upper_bound=600.0)
        self.assertEqual(v.value, 500.0)
        v.value = 700.0
        self.assertEqual(v.clamp(), 600.0)

    def test_02_differentiable_garment_model_init(self):
        model = DifferentiableGarmentModel()
        self.assertIn("chest_width", model.variables)
        self.assertIn("garment_length", model.variables)
        vec = model.get_parameter_vector(["chest_width", "garment_length"])
        self.assertEqual(len(vec), 2)

    def test_03_parameter_graph_invalidation(self):
        graph = DesignParameterGraph()
        graph.invalidate(ParameterNode.GARMENT_GLOBAL)
        self.assertTrue(graph.is_dirty(ParameterNode.GARMENT_GLOBAL))
        self.assertTrue(graph.is_dirty(ParameterNode.CAD_GEOMETRY))
        self.assertTrue(graph.is_dirty(ParameterNode.PHYSICS_MESH))
        self.assertTrue(graph.is_dirty(ParameterNode.SIMULATION))
        self.assertTrue(graph.is_dirty(ParameterNode.RENDER))

    def test_04_differentiable_cad_lines(self):
        p1 = np.array([0.0, 0.0])
        p2 = np.array([3.0, 4.0])
        length = DifferentiableCAD.line_length(p1, p2)
        self.assertAlmostEqual(length, 5.0)
        g1, g2 = DifferentiableCAD.grad_line_length(p1, p2)
        self.assertEqual(len(g1), 2)

    def test_05_differentiable_cad_bezier(self):
        p0 = np.array([0.0, 0.0])
        p1 = np.array([10.0, 20.0])
        p2 = np.array([30.0, 20.0])
        p3 = np.array([40.0, 0.0])
        pt = DifferentiableCAD.bezier_point(p0, p1, p2, p3, 0.5)
        self.assertEqual(len(pt), 2)
        arc_len = DifferentiableCAD.bezier_arc_length(p0, p1, p2, p3)
        self.assertGreater(arc_len, 40.0)

    def test_06_differentiable_cad_panel_mesh(self):
        verts, tris = DifferentiableCAD.panel_rectangle(400.0, 600.0)
        self.assertEqual(len(verts), 4)
        self.assertEqual(len(tris), 2)

    def test_07_gradient_backend_finite_difference(self):
        engine = GradientBackendEngine()
        fn = lambda x: float(x[0]**2 + 3.0 * x[1])
        x = np.array([2.0, 5.0])
        grad = engine.compute_gradient(fn, x)
        self.assertAlmostEqual(grad[0], 4.0, places=3)
        self.assertAlmostEqual(grad[1], 3.0, places=3)

    def test_08_gradient_checker_verification(self):
        checker = GradientChecker()
        fn = lambda x: float(x[0]**2 + x[1]**2)
        grad_fn = lambda x: 2.0 * x
        x = np.array([3.0, 4.0])
        res = checker.check_gradient(fn, grad_fn, x)
        self.assertTrue(res.passed)
        self.assertLess(res.max_absolute_error, 1e-3)

    def test_09_differentiable_simulation_adapter(self):
        adapter = DifferentiableSimulationAdapter()
        params = np.array([480.0, 700.0, 100.0])
        res = adapter.simulate_forward(params)
        self.assertIn("mesh_vertices", res)
        self.assertTrue(res["converged"])
        grad = adapter.compute_sim_gradient(lambda r: r["strain_energy"], params)
        self.assertEqual(len(grad), 3)

    def test_10_soft_raster_renderer(self):
        renderer = SoftRasterRenderer(image_size=(64, 64))
        verts = np.array([[-100, -100, 0], [100, -100, 0], [100, 100, 0], [-100, 100, 0]], dtype=np.float64)
        tris = np.array([[0, 1, 2], [0, 2, 3]], dtype=np.int32)
        cam = np.array([2000.0, 0.0, 0.0, 50.0])
        sil = renderer.render_silhouette(verts, tris, cam)
        self.assertEqual(sil.shape, (64, 64))
        self.assertGreater(np.sum(sil), 0)

    def test_11_render_objective_losses(self):
        mask1 = np.ones((10, 10))
        mask2 = np.ones((10, 10))
        iou_loss = DifferentiableRenderObjective.soft_silhouette_iou_loss(mask1, mask2)
        self.assertAlmostEqual(iou_loss, 0.0, places=4)
        dice_loss = DifferentiableRenderObjective.dice_loss(mask1, mask2)
        self.assertAlmostEqual(dice_loss, 0.0, places=4)

    def test_12_physics_objectives(self):
        pen_loss = PhysicsObjectives.penetration_loss(5)
        self.assertEqual(pen_loss, 500.0)

    def test_13_manufacturing_objectives(self):
        mfg_loss = ManufacturingObjectives.panel_validity_loss(400.0, 600.0)
        self.assertEqual(mfg_loss, 0.0)
        mfg_bad = ManufacturingObjectives.panel_validity_loss(10.0, 600.0)
        self.assertGreater(mfg_bad, 0.0)

    def test_14_constraint_priority(self):
        user_rank = ConstraintPriority.get_rank("user_constraint")
        prior_rank = ConstraintPriority.get_rank("generic_prior")
        self.assertGreater(user_rank, prior_rank)

    def test_15_inverse_design_objective_loss(self):
        loss_engine = InverseDesignObjective()
        model = DifferentiableGarmentModel()
        render_outs = {"silhouette_pred": np.ones((32, 32))}
        gt = {"silhouette_gt": np.ones((32, 32))}
        sim_outs = {"penetration_count": 0}
        losses = loss_engine.evaluate_total_loss(model, render_outs, gt, sim_outs)
        self.assertIn("total_loss", losses)

    def test_16_inverse_optimizer_single_stage(self):
        opt = InverseDesignOptimizer(max_iterations=5)
        model = DifferentiableGarmentModel()
        gt = {"silhouette_gt": np.ones((256, 256))}
        chks = opt.optimize_stage(model, gt, keys=["chest_width", "garment_length"])
        self.assertGreater(len(chks), 0)

    def test_17_inverse_optimizer_coarse_to_fine(self):
        opt = InverseDesignOptimizer(max_iterations=2)
        model = DifferentiableGarmentModel()
        gt = {"silhouette_gt": np.ones((256, 256))}
        res = opt.run_coarse_to_fine(model, gt)
        self.assertIn("chest_width", res)

    def test_18_optimizer_multi_start_pareto(self):
        opt = InverseDesignOptimizer(max_iterations=2)
        model = DifferentiableGarmentModel()
        gt = {"silhouette_gt": np.ones((256, 256))}
        cands = opt.run_multi_start(model, gt, n_candidates=2)
        self.assertEqual(len(cands), 2)
        self.assertEqual(cands[0].pareto_rank, 1)

    def test_19_surrogate_model(self):
        surrogate = SimulationSurrogateModel()
        params = np.array([480.0, 700.0, 100.0])
        pred = surrogate.predict(params)
        self.assertGreater(pred.drape_sag_mm, 0.0)

    def test_20_surrogate_active_learning_fallback(self):
        surrogate = SimulationSurrogateModel(uncertainty_threshold=0.01)
        params = np.array([1200.0, 1500.0, 100.0]) # High uncertainty
        adapter = DifferentiableSimulationAdapter()
        pred = surrogate.predict(params, physics_fallback_fn=adapter.simulate_forward)
        self.assertTrue(pred.used_active_physics)

    def test_21_image_to_garment_pipeline(self):
        pipe = ReferenceToGarmentPipeline()
        pipe.add_observation(ImageObservation(view_name="front", image_shape=(256, 256), silhouette_mask=np.ones((256, 256)), landmarks=np.zeros((2, 2))))
        rec = pipe.run_reconstruction(initial_hypothesis="Tshirt")
        self.assertEqual(len(rec.candidates), 3)

    def test_22_agent_interface_tool_dispatch(self):
        agent = DifferentiableAgentInterface()
        res = agent.optimize_garment(hypothesis="Blouse")
        self.assertFalse(res["applied"])
        self.assertTrue(res["human_approval_required"])

    def test_23_human_approval_gate(self):
        agent = DifferentiableAgentInterface()
        res = agent.optimize_garment()
        top_id = res["top_candidate_id"]
        app_res = agent.accept_candidate(top_id, human_signature="Chief_Designer_Alice")
        self.assertEqual(app_res["status"], "APPROVED")

    def test_24_async_inverse_design_jobs(self):
        job = InverseDesignJob("job_01", hypothesis="Tshirt")
        res = job.execute()
        self.assertEqual(job.status, "COMPLETED")
        self.assertIn("best_candidate_id", res)

        grad_job = GradientEvaluationJob("job_02")
        g_res = grad_job.execute()
        self.assertIn("gradient_norm", g_res)

        surr_job = SurrogateTrainingJob("job_03")
        s_res = surr_job.execute()
        self.assertIn("r2_score", s_res)


if __name__ == "__main__":
    unittest.main()
