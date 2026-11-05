"""
Synthetic Dataset Generator — Phase 7

Generates reproducible synthetic reference garment observations with ground-truth
parameters, camera parameters, and body references across TRAIN/VAL/TEST splits.
"""
import random
from typing import Dict, List, Tuple, Any, Optional

from python.schemas.benchmark_schemas import DatasetSplit
from python.schemas.inverse_reconstruction_schemas import (
    ReferenceGarmentObservation,
    CameraModel,
    ProjectionType,
)
from python.schemas.vision_schemas import (
    BoundingBox,
    GarmentLandmark,
    LandmarkType,
)
from python.pattern.registry import global_pattern_registry


class ControlledSyntheticDatasetGenerator:
    """
    Generates controlled synthetic benchmark samples with random seeds.
    """

    def generate_sample(
        self,
        sample_id: str,
        garment_type: str = "T_SHIRT",
        split: DatasetSplit = DatasetSplit.TEST,
        seed: int = 42,
        hard_case: bool = False,
    ) -> Tuple[ReferenceGarmentObservation, Dict[str, float]]:
        rng = random.Random(seed)

        generator = global_pattern_registry.get(garment_type)
        bounds = generator.get_parameter_bounds() if generator else {
            "body_length": (0.4, 1.2),
            "body_width": (0.3, 0.9),
            "shoulder_width": (0.2, 0.7),
            "sleeve_length": (0.1, 0.9),
        }

        # Generate ground truth parameters within bounds
        gt_params: Dict[str, float] = {}
        for p_name, (p_min, p_max) in bounds.items():
            if hard_case and rng.random() > 0.5:
                # Extreme bounds for hard case
                val = p_max * 0.95 if rng.random() > 0.5 else p_min * 1.05
            else:
                val = p_min + (p_max - p_min) * rng.uniform(0.2, 0.8)
            gt_params[p_name] = round(val, 4)

        # Derive synthetic bounding box from parameters
        b_width = gt_params.get("body_width", 0.5)
        b_length = gt_params.get("body_length", 0.7)
        
        bbox_w = min(0.9, max(0.2, b_width * 0.9))
        bbox_h = min(0.9, max(0.2, b_length * 0.8))

        if hard_case:
            # Add perspective distortion
            bbox_w = round(bbox_w * rng.uniform(0.8, 1.2), 4)

        bbox = BoundingBox(
            x=round((1.0 - bbox_w) / 2.0, 4),
            y=0.15,
            width=bbox_w,
            height=bbox_h,
            confidence=0.90 if not hard_case else 0.70,
        )

        # Generate synthetic landmarks
        landmarks = [
            GarmentLandmark(id="lm_col", type=LandmarkType.NECK_CENTER, x=0.5, y=0.18, confidence=0.9),
            GarmentLandmark(id="lm_sl", type=LandmarkType.LEFT_SHOULDER, x=0.5 - b_width * 0.4, y=0.22, confidence=0.9),
            GarmentLandmark(id="lm_sr", type=LandmarkType.RIGHT_SHOULDER, x=0.5 + b_width * 0.4, y=0.22, confidence=0.9),
            GarmentLandmark(id="lm_hl", type=LandmarkType.LEFT_HEM, x=0.5 - b_width * 0.45, y=0.18 + b_length * 0.7, confidence=0.9),
            GarmentLandmark(id="lm_hr", type=LandmarkType.RIGHT_HEM, x=0.5 + b_width * 0.45, y=0.18 + b_length * 0.7, confidence=0.9),
        ]

        cam = CameraModel(
            position=[0.0, 1.0, 2.5 if not hard_case else 3.5],
            orientation=[0.0, 0.0, 0.0 if not hard_case else 5.0],
            focal_length=50.0,
            projection_type=ProjectionType.PERSPECTIVE,
            confidence=0.90 if not hard_case else 0.70,
        )

        obs = ReferenceGarmentObservation(
            observation_id=sample_id,
            garment_type=garment_type,
            image_artifact_ids={"front": f"art_synth_{seed}"},
            views=["front"],
            segmentation={"front": bbox},
            landmarks={"front": landmarks},
            components=[],
            camera_estimate=cam,
            scale_reference=1.70,
            confidence=0.92 if not hard_case else 0.75,
        )

        return obs, gt_params
