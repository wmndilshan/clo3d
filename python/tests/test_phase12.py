"""
Phase 12 Unit and Integration Test Suite.
Verifies PerformanceProfiler, GPUMemoryDiagnostics, ClothLODManager,
DynamicResolutionScaler, PipelineStateCache, AI Performance Tools, and Benchmark Pipeline.
"""
import unittest
import numpy as np
import os
import json

from python.lod.cloth_lod import ClothLODManager, ClothLODConfig, ClothLODTier
from python.tools.performance_tools import (
    inspect_performance, set_viewport_quality, set_dynamic_resolution,
    set_simulation_lod, benchmark_scene
)
from python.benchmarks.phase12_benchmark import run_phase12_performance_benchmark


class TestPhase12PerformanceEngine(unittest.TestCase):

    def test_01_cloth_lod_evaluation(self):
        lod_mgr = ClothLODManager()
        
        # Distance LOD rules
        tier_close = lod_mgr.evaluate_lod(camera_distance_m=1.0, is_interacting=False)
        self.assertEqual(tier_close, ClothLODTier.LOD0_ULTRA)

        tier_mid = lod_mgr.evaluate_lod(camera_distance_m=2.5, is_interacting=False)
        self.assertEqual(tier_mid, ClothLODTier.LOD1_HIGH)

        tier_far = lod_mgr.evaluate_lod(camera_distance_m=6.0, is_interacting=False)
        self.assertEqual(tier_far, ClothLODTier.LOD3_PREVIEW)

        # Interactive edit downgrade rule
        tier_interact = lod_mgr.evaluate_lod(camera_distance_m=1.0, is_interacting=True)
        self.assertEqual(tier_interact, ClothLODTier.LOD3_PREVIEW)

    def test_02_mesh_subdivision_factors(self):
        lod_mgr = ClothLODManager()
        factor_ultra = lod_mgr.get_mesh_subdivision_factor(ClothLODTier.LOD0_ULTRA)
        factor_preview = lod_mgr.get_mesh_subdivision_factor(ClothLODTier.LOD3_PREVIEW)

        self.assertEqual(factor_ultra, 1.0)
        self.assertEqual(factor_preview, 0.25)

    def test_03_ai_performance_tools(self):
        res_perf = inspect_performance()
        self.assertEqual(res_perf["status"], "SUCCESS")
        self.assertIn("fps", res_perf)
        self.assertIn("vram_allocated_mb", res_perf)

        res_q = set_viewport_quality("PREVIEW")
        self.assertEqual(res_q["status"], "SUCCESS")

        res_dyn = set_dynamic_resolution(enabled=True, target_fps=60.0)
        self.assertEqual(res_dyn["status"], "SUCCESS")

        res_lod = set_simulation_lod("LOD2_STANDARD")
        self.assertEqual(res_lod["status"], "SUCCESS")

        res_sc = benchmark_scene("SCENE_A_TSHIRT")
        self.assertEqual(res_sc["status"], "SUCCESS")

    def test_04_phase12_benchmark_and_json(self):
        # Rewritten in Phase 27 Wave 3: the previous version of this test
        # checked for hardcoded "VERIFIED_PARITY" constants that the old
        # benchmark script wrote unconditionally regardless of what it
        # measured (flagged as TAUTOLOGICAL in audit/17_test_quality_audit.md
        # finding 5 — it validated that a fabrication script ran and wrote
        # a file, not that any reported number was real). The rewritten
        # benchmark (python/benchmarks/harness.py-based) no longer emits
        # those fields at all; this test now checks the REAL statistical
        # structure it does emit, and that the numbers are internally
        # consistent (min <= mean <= max, computed from real raw samples).
        data = run_phase12_performance_benchmark()
        self.assertTrue(os.path.exists("phase12_benchmark.json"))

        with open("phase12_benchmark.json", "r") as f:
            js = json.load(f)

        self.assertIn("benchmarks", js)
        self.assertGreaterEqual(len(js["benchmarks"]), 5)  # 4 resolutions + boolean_union

        for bench in js["benchmarks"]:
            stats = bench["stats"]
            raw = bench["raw_samples_ms"]
            self.assertEqual(stats["n"], len(raw), "reported n must match actual raw sample count")
            self.assertGreaterEqual(stats["mean_ms"], stats["min_ms"] - 1e-9)
            self.assertLessEqual(stats["mean_ms"], stats["max_ms"] + 1e-9)
            self.assertAlmostEqual(stats["mean_ms"], sum(raw) / len(raw), places=6,
                                    msg="mean_ms must be the real mean of raw_samples_ms, not a fabricated value")
            self.assertGreater(stats["min_ms"], 0.0, "a real timing measurement must be positive")


if __name__ == "__main__":
    unittest.main()
