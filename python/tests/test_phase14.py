"""
Phase 14 Unit and Integration Test Suite.
Verifies RealGarmentSample schemas, IDataSource abstractions, Dataset leakage protection,
BodyMeasurementCalibrator, FabricCalibrationService, VirtualTryOnEngine, RealWorldReconstructionEngine,
PatternRoundtripValidator (DXF/SVG), AI Tools, and phase14_realworld_benchmark.
"""
import unittest
import os
import json

from python.dataset.schema import RealGarmentSample, CameraMetadata, RealGarmentObservation
from python.dataset.data_source import RealAnnotatedDataSource, DatasetLeakageProtection
from python.avatar.avatar_model import AvatarModel
from python.tryon.tryon_engine import BodyMeasurementCalibrator, FabricCalibrationService, VirtualTryOnEngine
from python.reconstruction.real_world_reconstruction import RealWorldReconstructionEngine, PatternRoundtripValidator
from python.tools.realworld_tools import (
    import_real_reference, inspect_real_observation, estimate_body_from_reference,
    reconstruct_real_garment, create_virtual_try_on, inspect_fit_diagnostics,
    accept_reconstruction, reject_reconstruction
)
from python.benchmarks.phase14_benchmark import run_phase14_realworld_benchmark


class TestPhase14RealWorldEngine(unittest.TestCase):

    def test_01_real_garment_schema_and_hashing(self):
        sample = RealGarmentSample(
            sample_id="test_001",
            image_paths=["path/a.jpg", "path/b.jpg"],
            garment_type="T-Shirt",
            garment_family="TOPS"
        )
        self.assertEqual(sample.sample_id, "test_001")
        self.assertTrue(len(sample.image_hash) > 0)
        self.assertEqual(sample.license_metadata["license"], "CC-BY-4.0")

    def test_02_data_leakage_protection(self):
        ds = RealAnnotatedDataSource()
        train_s = ds.load_samples()[:1]
        test_s = ds.load_samples()[1:]

        integrity = DatasetLeakageProtection.verify_split_integrity(train_s, test_s)
        self.assertEqual(integrity["status"], "PASS")
        self.assertEqual(integrity["overlap_count"], 0)

    def test_03_body_and_fabric_calibration(self):
        avatar = AvatarModel()
        calib_res = BodyMeasurementCalibrator.calibrate({"height": 1.82, "chest": 1.05}, avatar)
        self.assertEqual(calib_res["status"], "SUCCESS")
        self.assertEqual(avatar.parameters["height"], 1.82)

        fab_res = FabricCalibrationService.calibrate_material({"roughness_cue": 0.8, "sheen_cue": 0.1})
        self.assertEqual(fab_res["status"], "CALIBRATED")
        self.assertIn("estimated_density_kg_m2", fab_res)

    def test_04_virtual_tryon_engine(self):
        avatar = AvatarModel()
        tryon = VirtualTryOnEngine(avatar)
        res = tryon.execute_tryon(mode="STATIC_TRY_ON")

        self.assertEqual(res["status"], "SUCCESS")
        self.assertIn(res["fit_classification"], ["GOOD_FIT", "TIGHT", "LOOSE", "INVALID"])

    def test_05_real_reconstruction_engine(self):
        avatar = AvatarModel()
        engine = RealWorldReconstructionEngine(avatar)
        sample = RealGarmentSample("s1", ["img.jpg"], "T-Shirt", "TOPS")
        res = engine.reconstruct_from_sample(sample)

        self.assertEqual(res["status"], "SUCCESS")
        self.assertIn("overall_confidence", res)
        self.assertIn("confidence_breakdown", res)

    def test_06_dxf_svg_roundtrip_validation(self):
        val_res = PatternRoundtripValidator.validate_svg_dxf({"front": "M 0 0 L 10 0"})
        self.assertEqual(val_res["status"], "VALIDATED")
        self.assertEqual(val_res["cad_compatibility"], "VERIFIED_DXF_AAMA")

    def test_07_ai_realworld_tools(self):
        r_imp = import_real_reference("s_01", "img.jpg")
        self.assertEqual(r_imp["status"], "SUCCESS")

        r_obs = inspect_real_observation("s_01")
        self.assertEqual(r_obs["status"], "SUCCESS")

        r_body = estimate_body_from_reference(1.78, 0.98)
        self.assertEqual(r_body["status"], "SUCCESS")

        r_try = create_virtual_try_on()
        self.assertEqual(r_try["status"], "SUCCESS")

        r_acc = accept_reconstruction("s_01")
        self.assertEqual(r_acc["status"], "SUCCESS")

    def test_08_phase14_benchmark_export(self):
        data = run_phase14_realworld_benchmark()
        self.assertEqual(data["phase"], "Phase 14 Real-World & Virtual Try-On")
        self.assertTrue(os.path.exists("phase14_realworld_benchmark.json"))


if __name__ == "__main__":
    unittest.main()
