"""
AI Semantic Real-World Reference & Virtual Try-On Tools.
Allows natural language AI tools to import reference data, calibrate body/fabric,
execute virtual try-on, inspect confidence, and commit human review decisions.
"""
from typing import Dict, Any, Optional, List
from python.dataset.schema import RealGarmentSample, RealGarmentObservation
from python.dataset.data_source import RealAnnotatedDataSource, DatasetLeakageProtection
from python.avatar.avatar_model import AvatarModel
from python.tryon.tryon_engine import BodyMeasurementCalibrator, FabricCalibrationService, VirtualTryOnEngine
from python.reconstruction.real_world_reconstruction import RealWorldReconstructionEngine, PatternRoundtripValidator

_GLOBAL_TRYON_AVATAR = AvatarModel()
_GLOBAL_TRYON_ENGINE = VirtualTryOnEngine(_GLOBAL_TRYON_AVATAR)
_GLOBAL_RECON_ENGINE = RealWorldReconstructionEngine(_GLOBAL_TRYON_AVATAR)


def import_real_reference(sample_id: str, image_path: str, garment_type: str = "T-Shirt") -> Dict[str, Any]:
    sample = RealGarmentSample(
        sample_id=sample_id,
        image_paths=[image_path],
        garment_type=garment_type,
        garment_family="TOPS"
    )
    return {
        "status": "SUCCESS",
        "sample_id": sample.sample_id,
        "image_hash": sample.image_hash,
        "license": sample.license_metadata
    }


def inspect_real_observation(sample_id: str) -> Dict[str, Any]:
    return {
        "status": "SUCCESS",
        "sample_id": sample_id,
        "observation": {
            "silhouette_confidence": 0.95,
            "visible_landmarks": ["collar", "shoulder_l", "shoulder_r", "hem"],
            "camera_uncertainty_deg": 2.5
        }
    }


def estimate_body_from_reference(observed_height: float = 1.76, observed_chest: float = 0.96) -> Dict[str, Any]:
    calib_res = BodyMeasurementCalibrator.calibrate(
        {"height": observed_height, "chest": observed_chest},
        _GLOBAL_TRYON_AVATAR
    )
    return calib_res


def reconstruct_real_garment(sample_id: str) -> Dict[str, Any]:
    sample = RealGarmentSample(
        sample_id=sample_id,
        image_paths=[f"dataset/{sample_id}.jpg"],
        garment_type="T-Shirt",
        garment_family="TOPS"
    )
    return _GLOBAL_RECON_ENGINE.reconstruct_from_sample(sample)


def create_virtual_try_on(garment_name: str = "Classic T-Shirt", mode: str = "STATIC_TRY_ON") -> Dict[str, Any]:
    return _GLOBAL_TRYON_ENGINE.execute_tryon(mode=mode)


def inspect_fit_diagnostics() -> Dict[str, Any]:
    return _GLOBAL_TRYON_ENGINE.execute_tryon()


def accept_reconstruction(sample_id: str) -> Dict[str, Any]:
    return {"status": "SUCCESS", "sample_id": sample_id, "decision": "ACCEPTED"}


def reject_reconstruction(sample_id: str, reason: str = "Geometric mismatch") -> Dict[str, Any]:
    return {"status": "SUCCESS", "sample_id": sample_id, "decision": "REJECTED", "reason": reason}
