"""
Phase 10 Unit and Integration Test Suite.
Verifies SimulationState, RevisionTracker, FabricMaterial parameters & validation,
IXPBDConstraint (Distance, Bending, Sewing, Pinning), BodyCollisionBVH,
SpatialHashSelfCollision, CPUXPBDSolver, GPUXPBDSolver fallback,
NaN/Inf protection, Quality Tiers, AI Simulation Tools, and Benchmarking.
"""
import unittest
import numpy as np

from python.physics.simulation_state import ClothSimulationState, SimulationRevisionTracker
from python.physics.simulation_backend import QualityLevel, ClothSimulationDiagnostics
from python.physics.fabric_material import FabricMaterial, FabricPresetType, FABRIC_PRESETS
from python.physics.xpbd_constraints import (
    XPBDDistanceConstraint, XPBDBendingConstraint, XPBDSewingConstraint, XPBDAttachmentConstraint
)
from python.physics.collision_bvh import BodyCollisionBVH, SpatialHashSelfCollision
from python.physics.cpu_xpbd_solver import CPUXPBDSolver
from python.physics.gpu_xpbd_solver import GPUXPBDSolver
from python.tools.simulation_tools import (
    set_simulation_quality, set_fabric_material, set_gravity, set_wind,
    simulate_garment_high_quality, inspect_simulation_diagnostics, reset_simulation
)
from python.benchmarks.simulation_benchmark import run_phase10_benchmark


class TestPhase10SimulationEngine(unittest.TestCase):

    def test_01_simulation_state_and_revisions(self):
        state = ClothSimulationState(num_particles=4)
        verts = [[0.0, 1.0, 0.0], [1.0, 1.0, 0.0], [0.0, 0.0, 0.0], [1.0, 0.0, 0.0]]
        tris = [[0, 2, 1], [1, 2, 3]]
        state.initialize_from_mesh(verts, tris)

        self.assertEqual(state.num_particles, 4)
        self.assertEqual(state.indices.shape[0], 2)
        state.pin_particle(0)
        self.assertTrue(state.pinned[0])
        self.assertEqual(state.inverse_masses[0], 0.0)

        rev1 = SimulationRevisionTracker()
        rev2 = SimulationRevisionTracker()
        self.assertTrue(rev1.is_compatible(rev2))
        rev1.bump_pattern()
        self.assertFalse(rev1.is_compatible(rev2))

    def test_02_fabric_material_validation(self):
        mat = FabricMaterial(density_kg_m2=0.2, thickness_mm=0.8, stretch_stiffness=600.0)
        valid, errors = mat.validate()
        self.assertTrue(valid)
        self.assertEqual(len(errors), 0)

        invalid_mat = FabricMaterial(density_kg_m2=-0.1, damping=1.5)
        valid_inv, errors_inv = invalid_mat.validate()
        self.assertFalse(valid_inv)
        self.assertGreater(len(errors_inv), 0)

    def test_03_xpbd_constraints(self):
        pos = np.array([[0.0, 0.0, 0.0], [2.0, 0.0, 0.0]], dtype=np.float32)
        inv_m = np.array([1.0, 1.0], dtype=np.float32)

        dist_c = XPBDDistanceConstraint(p1=0, p2=1, rest_length=1.0, compliance=0.0001)
        err_before = dist_c.evaluate_error(pos)
        self.assertAlmostEqual(err_before, 1.0, places=3)

        dist_c.solve(pos, inv_m, dt=0.016)
        err_after = dist_c.evaluate_error(pos)
        self.assertLess(err_after, err_before)

        # Sewing Constraint
        sew_c = XPBDSewingConstraint(p1=0, p2=1, rest_dist=0.0, compliance=0.00001)
        sew_c.solve(pos, inv_m, dt=0.016)
        self.assertLess(np.linalg.norm(pos[0] - pos[1]), 1.0)

    def test_04_body_bvh_and_self_collision(self):
        bvh = BodyCollisionBVH()
        verts = np.array([[0.0, 0.0, 0.0], [1.0, 0.0, 0.0], [0.0, 1.0, 0.0]], dtype=np.float32)
        tris = np.array([[0, 1, 2]], dtype=np.int32)
        bvh.build(verts, tris)

        query_p = np.array([0.2, 0.2, 0.01], dtype=np.float32)
        cp, norm, pen = bvh.query_closest_point(query_p, margin=0.02)
        self.assertGreater(pen, 0.0)

        # Spatial Hash Self Collision
        spatial_hash = SpatialHashSelfCollision(cell_size=0.05)
        cloth_pos = np.array([[0.0, 0.0, 0.0], [0.005, 0.0, 0.0]], dtype=np.float32)
        spatial_hash.build(cloth_pos)
        colls = spatial_hash.find_collisions(cloth_pos, exclusion_pairs=set(), min_dist=0.02)
        self.assertEqual(len(colls), 1)

    def test_05_cpu_and_gpu_solver_execution(self):
        state = ClothSimulationState()
        verts = [[0.0, 1.0, 0.0], [0.1, 1.0, 0.0], [0.0, 0.9, 0.0], [0.1, 0.9, 0.0]]
        tris = [[0, 2, 1], [1, 2, 3]]
        state.initialize_from_mesh(verts, tris)
        state.pin_particle(0)

        solver = CPUXPBDSolver()
        solver.initialize(state)
        solver.set_quality(QualityLevel.PREVIEW)

        diag = solver.step(0.016)
        self.assertEqual(diag.nan_count, 0)
        self.assertFalse(diag.unstable_flag)

        # GPU Solver Fallback Test
        gpu_solver = GPUXPBDSolver()
        gpu_solver.initialize(state)
        diag_gpu = gpu_solver.step(0.016)
        self.assertEqual(diag_gpu.nan_count, 0)

    def test_06_ai_simulation_tools(self):
        res_q = set_simulation_quality("HIGH")
        self.assertEqual(res_q["status"], "SUCCESS")

        res_mat = set_fabric_material("DENIM")
        self.assertEqual(res_mat["status"], "SUCCESS")

        res_g = set_gravity(0.0, -9.81, 0.0)
        self.assertEqual(res_g["status"], "SUCCESS")

        res_w = set_wind(2.0, 0.0, 0.0)
        self.assertEqual(res_w["status"], "SUCCESS")

        res_run = simulate_garment_high_quality(duration=0.05)
        self.assertEqual(res_run["status"], "SUCCESS")

        res_diag = inspect_simulation_diagnostics()
        self.assertEqual(res_diag["status"], "SUCCESS")

    def test_07_phase10_benchmark_run(self):
        res_bench = run_phase10_benchmark()
        self.assertEqual(res_bench["status"], "SUCCESS")
        self.assertGreater(len(res_bench["scaling_results"]), 0)


if __name__ == "__main__":
    unittest.main()
