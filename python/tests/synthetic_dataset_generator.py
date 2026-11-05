"""
Synthetic Multi-View Dataset & Parametric Garment Pipeline Generator for Phase 5.
"""
from typing import Dict, List, Any
import math

from python.ontology.garment_ontology import GarmentType
from python.ontology.parameter_registry import GARMENT_PARAMETER_SCHEMAS
from python.pattern.registry import global_pattern_registry
from python.artifacts.artifact_store import global_artifact_store, ImageArtifact
from python.vision.multiview_fusion import SingleViewObservation
from python.schemas.vision_schemas import GarmentLandmark, LandmarkType


class SyntheticGarmentDatasetGenerator:
    """
    Generates synthetic multi-view observations & ground-truth specifications for test verification.
    """

    def generate_synthetic_multiview(
        self,
        garment_type: GarmentType,
        param_overrides: Dict[str, float] = None
    ) -> List[SingleViewObservation]:
        schema = GARMENT_PARAMETER_SCHEMAS.get(garment_type, GARMENT_PARAMETER_SCHEMAS[GarmentType.T_SHIRT])
        params = {k: v.default_value for k, v in schema.items()}
        if param_overrides:
            params.update(param_overrides)

        # Generate front, back, and side observations
        obs_front = SingleViewObservation(
            view_name="front",
            artifact_id="art_front_synth",
            camera_angle_deg=0.0,
            quality_score=0.98,
            landmarks=[
                GarmentLandmark(id="lm_f_sh_l", type=LandmarkType.LEFT_SHOULDER, x=0.30, y=0.80, confidence=0.95),
                GarmentLandmark(id="lm_f_sh_r", type=LandmarkType.RIGHT_SHOULDER, x=0.70, y=0.80, confidence=0.95),
                GarmentLandmark(id="lm_f_hem_l", type=LandmarkType.LEFT_HEM, x=0.32, y=0.20, confidence=0.92),
                GarmentLandmark(id="lm_f_hem_r", type=LandmarkType.RIGHT_HEM, x=0.68, y=0.20, confidence=0.92),
            ]
        )

        obs_back = SingleViewObservation(
            view_name="back",
            artifact_id="art_back_synth",
            camera_angle_deg=180.0,
            quality_score=0.95,
            landmarks=[
                GarmentLandmark(id="lm_b_sh_l", type=LandmarkType.LEFT_SHOULDER, x=0.30, y=0.80, confidence=0.92),
                GarmentLandmark(id="lm_b_sh_r", type=LandmarkType.RIGHT_SHOULDER, x=0.70, y=0.80, confidence=0.92),
                GarmentLandmark(id="lm_b_hem_l", type=LandmarkType.LEFT_HEM, x=0.32, y=0.20, confidence=0.90),
                GarmentLandmark(id="lm_b_hem_r", type=LandmarkType.RIGHT_HEM, x=0.68, y=0.20, confidence=0.90),
            ]
        )

        return [obs_front, obs_back]
