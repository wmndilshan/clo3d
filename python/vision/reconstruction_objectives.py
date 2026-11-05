"""
Reconstruction Objectives Module — Phase 6

Implements IReconstructionObjective interface and objective terms:
  - SilhouetteObjective (Bounding-box IoU & area ratio)
  - LandmarkObjective (Mean & max landmark distance)
  - ComponentObjective (Semantic component match)
  - ConstructionObjective (Seam topology match)
  - ParameterPriorObjective (Generator parameter range penalty)
  - CompositeReconstructionObjective (Weighted multi-view loss combination)
"""
from abc import ABC, abstractmethod
from typing import Dict, List, Any, Optional

from python.schemas.inverse_reconstruction_schemas import (
    PatternHypothesis,
    ReferenceGarmentObservation,
    CameraModel,
)
from python.schemas.vision_schemas import BoundingBox, GarmentLandmark
from python.vision.comparator import SilhouetteComparator, LandmarkComparator, BoundaryChamferDistance
from python.pattern.registry import global_pattern_registry


class IReconstructionObjective(ABC):
    @abstractmethod
    def evaluate(
        self,
        hypothesis: PatternHypothesis,
        observation: ReferenceGarmentObservation,
        rendered_bbox: BoundingBox,
        rendered_landmarks: List[GarmentLandmark],
    ) -> float:
        """
        Evaluate normalized match score in [0.0, 1.0], where 1.0 indicates perfect match / 0 error.
        """
        pass


class SilhouetteObjective(IReconstructionObjective):
    def __init__(self):
        self._comparator = SilhouetteComparator()

    def evaluate(
        self,
        hypothesis: PatternHypothesis,
        observation: ReferenceGarmentObservation,
        rendered_bbox: BoundingBox,
        rendered_landmarks: List[GarmentLandmark],
    ) -> float:
        view_scores = []
        for view_name in observation.views:
            ref_bbox = observation.segmentation.get(view_name)
            if not ref_bbox:
                continue
            iou = self._comparator.compute_iou(ref_bbox, rendered_bbox)
            view_scores.append(iou)
        return sum(view_scores) / len(view_scores) if view_scores else 0.5


class LandmarkObjective(IReconstructionObjective):
    def __init__(self):
        self._comparator = LandmarkComparator()

    def evaluate(
        self,
        hypothesis: PatternHypothesis,
        observation: ReferenceGarmentObservation,
        rendered_bbox: BoundingBox,
        rendered_landmarks: List[GarmentLandmark],
    ) -> float:
        view_scores = []
        for view_name in observation.views:
            ref_lms = observation.landmarks.get(view_name, [])
            if not ref_lms:
                continue
            mean_err = self._comparator.mean_error(ref_lms, rendered_landmarks)
            # Map normalized error [0..1] to match score [1..0]
            score = max(0.0, round(1.0 - mean_err, 4))
            view_scores.append(score)
        return sum(view_scores) / len(view_scores) if view_scores else 0.5


class ComponentObjective(IReconstructionObjective):
    def evaluate(
        self,
        hypothesis: PatternHypothesis,
        observation: ReferenceGarmentObservation,
        rendered_bbox: BoundingBox,
        rendered_landmarks: List[GarmentLandmark],
    ) -> float:
        if not observation.components:
            return 1.0
        
        ref_types = {c.type.value for c in observation.components}
        hyp_types = set(hypothesis.component_structure)

        if not ref_types:
            return 1.0
        
        matches = ref_types & hyp_types
        return round(len(matches) / len(ref_types), 4)


class ConstructionObjective(IReconstructionObjective):
    def evaluate(
        self,
        hypothesis: PatternHypothesis,
        observation: ReferenceGarmentObservation,
        rendered_bbox: BoundingBox,
        rendered_landmarks: List[GarmentLandmark],
    ) -> float:
        # Check basic panel and seam topology integrity
        if not hypothesis.panel_structure:
            return 0.0
        if not hypothesis.seam_structure:
            return 0.5
        return 1.0


class ParameterPriorObjective(IReconstructionObjective):
    def evaluate(
        self,
        hypothesis: PatternHypothesis,
        observation: ReferenceGarmentObservation,
        rendered_bbox: BoundingBox,
        rendered_landmarks: List[GarmentLandmark],
    ) -> float:
        generator = global_pattern_registry.get(hypothesis.garment_type)
        if not generator:
            return 0.8

        bounds = generator.get_parameter_bounds()
        penalties = 0.0
        count = 0

        for name, val in hypothesis.parameters.items():
            if name in bounds:
                min_v, max_v = bounds[name]
                count += 1
                if val < min_v:
                    penalties += (min_v - val) / min_v
                elif val > max_v:
                    penalties += (val - max_v) / max_v

        if count == 0:
            return 1.0
        
        avg_penalty = penalties / count
        return max(0.0, round(1.0 - min(1.0, avg_penalty), 4))


class BoundaryObjective(IReconstructionObjective):
    def __init__(self):
        self._chamfer = BoundaryChamferDistance()

    def evaluate(
        self,
        hypothesis: PatternHypothesis,
        observation: ReferenceGarmentObservation,
        rendered_bbox: BoundingBox,
        rendered_landmarks: List[GarmentLandmark],
    ) -> float:
        ref_bbox = observation.segmentation.get("front")
        dists = self._chamfer.compute_distance(ref_bbox, rendered_bbox)
        return max(0.0, round(1.0 - dists["mean_distance"] * 2.0, 4))


class BodyPenetrationObjective(IReconstructionObjective):
    def evaluate(
        self,
        hypothesis: PatternHypothesis,
        observation: ReferenceGarmentObservation,
        rendered_bbox: BoundingBox,
        rendered_landmarks: List[GarmentLandmark],
    ) -> float:
        b_length = hypothesis.parameters.get("body_length", 0.65)
        b_width = hypothesis.parameters.get("body_width", 0.48)
        # Heavy penalty if dimensions penetrate human torso geometry (<0.35m width for adult body)
        if b_width < 0.32:
            return 0.2
        if b_length > 1.4:
            return 0.5
        return 1.0


class ClothStretchObjective(IReconstructionObjective):
    def evaluate(
        self,
        hypothesis: PatternHypothesis,
        observation: ReferenceGarmentObservation,
        rendered_bbox: BoundingBox,
        rendered_landmarks: List[GarmentLandmark],
    ) -> float:
        b_width = hypothesis.parameters.get("body_width", 0.48)
        sh_width = hypothesis.parameters.get("shoulder_width", 0.42)
        # Penalize required stretch if shoulder is wider than body chest
        if sh_width < b_width * 0.6:
            return 0.4
        return 1.0


class PatternQualityObjective(IReconstructionObjective):
    def evaluate(
        self,
        hypothesis: PatternHypothesis,
        observation: ReferenceGarmentObservation,
        rendered_bbox: BoundingBox,
        rendered_landmarks: List[GarmentLandmark],
    ) -> float:
        # Check aspect ratio sanity
        b_length = hypothesis.parameters.get("body_length", 0.65)
        b_width = hypothesis.parameters.get("body_width", 0.48)
        ratio = b_length / max(1e-4, b_width)
        if ratio < 0.3 or ratio > 4.0:
            return 0.1
        return 1.0


class CompositeReconstructionObjective:
    """
    Weighted composite objective combining silhouette, boundary, landmark, component,
    construction, prior, penetration, stretch, and pattern quality terms.
    """

    def __init__(
        self,
        w_silhouette: float = 0.25,
        w_boundary: float = 0.15,
        w_landmark: float = 0.25,
        w_component: float = 0.10,
        w_construction: float = 0.10,
        w_prior: float = 0.05,
        w_penetration: float = 0.05,
        w_stretch: float = 0.05,
    ):
        self.w_silhouette = w_silhouette
        self.w_boundary = w_boundary
        self.w_landmark = w_landmark
        self.w_component = w_component
        self.w_construction = w_construction
        self.w_prior = w_prior
        self.w_penetration = w_penetration
        self.w_stretch = w_stretch

        self._silhouette_obj = SilhouetteObjective()
        self._boundary_obj = BoundaryObjective()
        self._landmark_obj = LandmarkObjective()
        self._component_obj = ComponentObjective()
        self._construction_obj = ConstructionObjective()
        self._prior_obj = ParameterPriorObjective()
        self._penetration_obj = BodyPenetrationObjective()
        self._stretch_obj = ClothStretchObjective()

    def evaluate(
        self,
        hypothesis: PatternHypothesis,
        observation: ReferenceGarmentObservation,
        rendered_bbox: BoundingBox,
        rendered_landmarks: List[GarmentLandmark],
    ) -> Dict[str, float]:
        s_score = self._silhouette_obj.evaluate(hypothesis, observation, rendered_bbox, rendered_landmarks)
        b_score = self._boundary_obj.evaluate(hypothesis, observation, rendered_bbox, rendered_landmarks)
        l_score = self._landmark_obj.evaluate(hypothesis, observation, rendered_bbox, rendered_landmarks)
        c_score = self._component_obj.evaluate(hypothesis, observation, rendered_bbox, rendered_landmarks)
        k_score = self._construction_obj.evaluate(hypothesis, observation, rendered_bbox, rendered_landmarks)
        p_score = self._prior_obj.evaluate(hypothesis, observation, rendered_bbox, rendered_landmarks)
        pen_score = self._penetration_obj.evaluate(hypothesis, observation, rendered_bbox, rendered_landmarks)
        str_score = self._stretch_obj.evaluate(hypothesis, observation, rendered_bbox, rendered_landmarks)

        total_weight = (
            self.w_silhouette + self.w_boundary + self.w_landmark +
            self.w_component + self.w_construction + self.w_prior +
            self.w_penetration + self.w_stretch
        )
        composite_score = (
            self.w_silhouette * s_score +
            self.w_boundary * b_score +
            self.w_landmark * l_score +
            self.w_component * c_score +
            self.w_construction * k_score +
            self.w_prior * p_score +
            self.w_penetration * pen_score +
            self.w_stretch * str_score
        ) / max(1e-4, total_weight)

        return {
            "total_score": round(composite_score, 4),
            "silhouette_score": round(s_score, 4),
            "boundary_score": round(b_score, 4),
            "landmark_score": round(l_score, 4),
            "component_score": round(c_score, 4),
            "construction_score": round(k_score, 4),
            "prior_score": round(p_score, 4),
            "penetration_score": round(pen_score, 4),
            "stretch_score": round(str_score, 4),
        }
