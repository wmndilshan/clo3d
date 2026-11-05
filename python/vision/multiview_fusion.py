"""
Multi-View Perception & Landmark Fusion Engine for Phase 5.
"""
from typing import Dict, List, Optional, Any, Tuple
from pydantic import BaseModel, Field
import math

from python.schemas.vision_schemas import GarmentLandmark, LandmarkType


class SingleViewObservation(BaseModel):
    view_name: str  # "front", "back", "side"
    artifact_id: str
    landmarks: List[GarmentLandmark] = Field(default_factory=list)
    camera_angle_deg: float = 0.0
    quality_score: float = 1.0


class MultiViewFusionEngine:
    """
    Fuses landmarks across front, back, and side camera views.
    Resolves view inconsistencies, applies weighted confidence fusion, and checks symmetry.
    """

    def fuse_landmarks(self, observations: List[SingleViewObservation]) -> Tuple[List[GarmentLandmark], List[str]]:
        if not observations:
            return [], ["No multi-view observations provided"]

        warnings = []
        fused_dict: Dict[LandmarkType, List[Tuple[float, float, float]]] = {}

        for obs in observations:
            weight = obs.quality_score
            for lm in obs.landmarks:
                if lm.type not in fused_dict:
                    fused_dict[lm.type] = []
                fused_dict[lm.type].append((lm.x, lm.y, lm.confidence * weight))

        fused_landmarks: List[GarmentLandmark] = []

        for lm_type, coords in fused_dict.items():
            total_weight = sum(c[2] for c in coords)
            if total_weight <= 0:
                continue

            avg_x = sum(c[0] * c[2] for c in coords) / total_weight
            avg_y = sum(c[1] * c[2] for c in coords) / total_weight
            avg_conf = min(1.0, total_weight / len(coords))

            # Detect landmark variance / inconsistency across views
            if len(coords) > 1:
                variance = sum((c[0] - avg_x)**2 + (c[1] - avg_y)**2 for c in coords) / len(coords)
                if variance > 0.05:
                    warnings.append(f"High cross-view inconsistency for landmark '{lm_type.value}' (var={variance:.4f})")

            fused_landmarks.append(GarmentLandmark(
                id=f"fused_{lm_type.value}",
                type=lm_type,
                x=avg_x,
                y=avg_y,
                confidence=avg_conf
            ))

        return fused_landmarks, warnings

    def evaluate_symmetry(self, landmarks: List[GarmentLandmark]) -> Dict[str, float]:
        """Check symmetry between left and right landmarks (shoulder, armhole, sleeve, hem)."""
        pairs = [
            (LandmarkType.LEFT_SHOULDER, LandmarkType.RIGHT_SHOULDER),
            (LandmarkType.LEFT_ARMHOLE, LandmarkType.RIGHT_ARMHOLE),
            (LandmarkType.LEFT_SLEEVE_END, LandmarkType.RIGHT_SLEEVE_END),
            (LandmarkType.LEFT_HEM, LandmarkType.RIGHT_HEM),
        ]
        lm_map = {lm.type: lm for lm in landmarks}
        asymmetry_score = 0.0
        count = 0

        for left_t, right_t in pairs:
            if left_t in lm_map and right_t in lm_map:
                l_lm = lm_map[left_t]
                r_lm = lm_map[right_t]
                # Compare Y positions (height alignment) and distance from center X=0.5
                y_diff = abs(l_lm.y - r_lm.y)
                dist_l = abs(l_lm.x - 0.5)
                dist_r = abs(r_lm.x - 0.5)
                x_sym_diff = abs(dist_l - dist_r)
                asymmetry_score += (y_diff + x_sym_diff)
                count += 1

        score = 1.0 - (asymmetry_score / max(1, count))
        return {
            "symmetry_score": max(0.0, min(1.0, score)),
            "is_symmetric": score > 0.85
        }
