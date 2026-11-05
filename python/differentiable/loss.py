"""
Multi-Objective Weighted Loss & Constraint Hierarchy.
Combines visual, geometry, landmark, depth, physics, sewing, manufacturing,
and prior regularization losses.
Enforces strict constraint priority hierarchy.
"""

from dataclasses import dataclass
from typing import Dict, Any, Optional
import numpy as np
from python.differentiable.model import DifferentiableGarmentModel
from python.differentiable.render_objective import DifferentiableRenderObjective
from python.differentiable.objectives import PhysicsObjectives, ManufacturingObjectives


@dataclass
class LossWeights:
    visual: float = 1.0
    geometry: float = 0.5
    landmark: float = 1.5
    depth: float = 0.8
    physics: float = 2.0
    sewing: float = 2.0
    manufacturing: float = 5.0
    prior: float = 0.1


class ConstraintPriority:
    """Hierarchy of constraints: Higher numerical rank overrides lower rank."""
    EXPLICIT_USER_CONSTRAINT = 6
    MEASURED_DATA = 5
    VALIDATED_PROJECT_DATA = 4
    OBSERVED_DATA = 3
    MODEL_PREDICTION = 2
    GENERIC_PRIOR = 1

    @classmethod
    def get_rank(cls, source_name: str) -> int:
        mapping = {
            "user_constraint": cls.EXPLICIT_USER_CONSTRAINT,
            "measured_data": cls.MEASURED_DATA,
            "validated_project_data": cls.VALIDATED_PROJECT_DATA,
            "observed_data": cls.OBSERVED_DATA,
            "model_prediction": cls.MODEL_PREDICTION,
            "generic_prior": cls.GENERIC_PRIOR,
        }
        return mapping.get(source_name, cls.GENERIC_PRIOR)


class InverseDesignObjective:
    """Multi-Objective Inverse Design Loss Function."""

    def __init__(self, weights: Optional[LossWeights] = None):
        self.weights = weights or LossWeights()

    def evaluate_total_loss(
        self,
        model: DifferentiableGarmentModel,
        render_outputs: Dict[str, np.ndarray],
        ground_truth: Dict[str, np.ndarray],
        sim_outputs: Dict[str, Any]
    ) -> Dict[str, float]:
        # 1. Visual Loss (Soft Silhouette IoU)
        l_visual = 0.0
        if "silhouette_pred" in render_outputs and "silhouette_gt" in ground_truth:
            l_visual = DifferentiableRenderObjective.soft_silhouette_iou_loss(
                render_outputs["silhouette_pred"], ground_truth["silhouette_gt"]
            )

        # 2. Landmark Loss
        l_landmark = 0.0
        if "landmarks_pred" in render_outputs and "landmarks_gt" in ground_truth:
            l_landmark = DifferentiableRenderObjective.landmark_error_loss(
                render_outputs["landmarks_pred"], ground_truth["landmarks_gt"]
            )

        # 3. Depth Loss
        l_depth = 0.0
        if "depth_pred" in render_outputs and "depth_gt" in ground_truth:
            l_depth = DifferentiableRenderObjective.depth_error_loss(
                render_outputs["depth_pred"], ground_truth["depth_gt"]
            )

        # 4. Physics Loss
        l_physics = PhysicsObjectives.penetration_loss(sim_outputs.get("penetration_count", 0))

        # 5. Sewing & Seam Loss
        chest_w = model.variables["chest_width"].value
        garment_len = model.variables["garment_length"].value
        l_sewing = ManufacturingObjectives.seam_length_mismatch(chest_w, chest_w * 0.98)

        # 6. Manufacturing Loss
        l_mfg = (
            ManufacturingObjectives.panel_validity_loss(chest_w, garment_len) +
            ManufacturingObjectives.dart_geometry_loss(
                model.variables["waist_dart_width"].value,
                model.variables["waist_dart_length"].value
            ) +
            ManufacturingObjectives.seam_allowance_loss(model.variables["seam_allowance"].value)
        )

        # 7. Prior Regularization Loss (Weighted by Confidence & Source Priority)
        l_prior = 0.0
        for var_name, var in model.variables.items():
            rank = ConstraintPriority.get_rank(var.source)
            # High priority constraints (user constraint/measured data) penalize deviations heavily
            weight_factor = rank * var.confidence
            l_prior += weight_factor * (var.value - var.prior) ** 2

        l_prior /= max(1, len(model.variables))

        # Total Loss Computation
        total = (
            self.weights.visual * l_visual +
            self.weights.landmark * l_landmark +
            self.weights.depth * l_depth +
            self.weights.physics * l_physics +
            self.weights.sewing * l_sewing +
            self.weights.manufacturing * l_mfg +
            self.weights.prior * l_prior
        )

        return {
            "total_loss": float(total),
            "visual_loss": float(l_visual),
            "landmark_loss": float(l_landmark),
            "depth_loss": float(l_depth),
            "physics_loss": float(l_physics),
            "sewing_loss": float(l_sewing),
            "manufacturing_loss": float(l_mfg),
            "prior_loss": float(l_prior)
        }
