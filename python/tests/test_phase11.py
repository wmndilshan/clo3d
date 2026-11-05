"""
Phase 11 Unit and Integration Test Suite.
Verifies IRenderBackend, ShaderManager, PBRMaterial, FabricRenderMaterial,
OffscreenRenderPipeline, CameraConfig, AI Rendering Tools, and Rendering Benchmarks.
"""
import unittest
import numpy as np

from python.rendering.fabric_appearance import FabricRenderMaterial, FabricVisualPresetType, FABRIC_VISUAL_PRESETS
from python.rendering.render_pipeline import OffscreenRenderPipeline, RenderQualityTier, CameraConfig
from python.tools.rendering_tools import (
    set_render_quality, set_fabric_appearance, set_light_preset, set_camera_preset,
    render_garment, compare_render_to_reference, export_render, inspect_render_diagnostics
)
from python.benchmarks.rendering_benchmark import run_phase11_rendering_benchmark


class TestPhase11RenderingEngine(unittest.TestCase):

    def test_01_fabric_appearance_validation(self):
        mat = FabricRenderMaterial(roughness=0.5, metallic=0.0, sheen=0.2, weave_scale_mm=1.0)
        valid, errors = mat.validate()
        self.assertTrue(valid)
        self.assertEqual(len(errors), 0)

        invalid_mat = FabricRenderMaterial(roughness=1.5, weave_scale_mm=-0.1)
        valid_inv, errors_inv = invalid_mat.validate()
        self.assertFalse(valid_inv)
        self.assertGreater(len(errors_inv), 0)

    def test_02_fabric_presets(self):
        cotton = FABRIC_VISUAL_PRESETS[FabricVisualPresetType.COTTON]
        denim = FABRIC_VISUAL_PRESETS[FabricVisualPresetType.DENIM]
        silk = FABRIC_VISUAL_PRESETS[FabricVisualPresetType.SILK]

        self.assertEqual(cotton.preset_type, FabricVisualPresetType.COTTON)
        self.assertNotEqual(cotton.base_color_rgb, denim.base_color_rgb)
        self.assertGreater(silk.sheen, cotton.sheen)

    def test_03_offscreen_rendering_candidate(self):
        pipeline = OffscreenRenderPipeline(width=256, height=256)
        pos = np.zeros((50, 3), dtype=np.float32)
        tris = np.zeros((80, 3), dtype=np.int32)

        res = pipeline.render_candidate(pos, tris)
        self.assertEqual(res.width, 256)
        self.assertEqual(res.height, 256)
        self.assertEqual(res.rgb_image.shape, (256, 256, 3))
        self.assertEqual(res.silhouette_mask.shape, (256, 256))

    def test_04_difference_heatmap_calculation(self):
        pipeline = OffscreenRenderPipeline(width=128, height=128)
        img1 = np.ones((128, 128, 3), dtype=np.float32) * 0.8
        img2 = np.ones((128, 128, 3), dtype=np.float32) * 0.2

        heatmap = pipeline.compute_difference_heatmap(img1, img2)
        self.assertEqual(heatmap.shape, (128, 128))
        self.assertAlmostEqual(float(np.mean(heatmap)), 1.0, places=3)

    def test_05_ai_semantic_rendering_tools(self):
        res_q = set_render_quality("HIGH")
        self.assertEqual(res_q["status"], "SUCCESS")

        res_mat = set_fabric_appearance("SILK")
        self.assertEqual(res_mat["status"], "SUCCESS")

        res_light = set_light_preset("NEUTRAL_STUDIO")
        self.assertEqual(res_light["status"], "SUCCESS")

        res_cam = set_camera_preset("FRONT")
        self.assertEqual(res_cam["status"], "SUCCESS")

        res_render = render_garment(256, 256)
        self.assertEqual(res_render["status"], "SUCCESS")

        ref_dummy = np.zeros((256, 256, 3), dtype=np.float32)
        res_comp = compare_render_to_reference(ref_dummy)
        self.assertEqual(res_comp["status"], "SUCCESS")

        res_exp = export_render("test_output.png")
        self.assertEqual(res_exp["status"], "SUCCESS")

        res_diag = inspect_render_diagnostics()
        self.assertEqual(res_diag["status"], "SUCCESS")

    def test_06_rendering_benchmark(self):
        res_bench = run_phase11_rendering_benchmark()
        self.assertEqual(res_bench["status"], "SUCCESS")
        self.assertEqual(len(res_bench["resolution_benchmarks"]), 4)
        self.assertIn("COTTON", res_bench["material_visual_signatures"])


if __name__ == "__main__":
    unittest.main()
