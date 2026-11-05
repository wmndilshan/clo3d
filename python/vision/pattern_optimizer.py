"""
Pattern Optimizer Module — Phase 6

Implements IPatternOptimizer interface and CoordinateDescentOptimizer:
Multi-stage parameter optimization (Camera/Scale → Global Dimensions → Major Components → Local Parameters → Refinement).
"""
from abc import ABC, abstractmethod
import time
from typing import Dict, List, Any, Optional, Callable, Tuple

from python.schemas.inverse_reconstruction_schemas import (
    PatternHypothesis,
    ReferenceGarmentObservation,
    OptimizationSpeedMode,
    OptimizationHistoryEntry,
)
from python.vision.camera_model import CameraEstimator
from python.vision.reference_renderer import OffscreenRenderer
from python.vision.reconstruction_objectives import CompositeReconstructionObjective
from python.pattern.registry import global_pattern_registry


class IPatternOptimizer(ABC):
    @abstractmethod
    def optimize(
        self,
        hypothesis: PatternHypothesis,
        observation: ReferenceGarmentObservation,
        speed_mode: OptimizationSpeedMode = OptimizationSpeedMode.FAST,
    ) -> Tuple[PatternHypothesis, List[OptimizationHistoryEntry]]:
        pass


class CoordinateDescentOptimizer(IPatternOptimizer):
    """
    Deterministic multi-stage coordinate descent optimizer for parametric patterns.
    """

    def __init__(
        self,
        max_iterations: int = 15,
        convergence_threshold: float = 0.002,
        renderer: Optional[OffscreenRenderer] = None,
        objective: Optional[CompositeReconstructionObjective] = None,
    ):
        self.max_iterations = max_iterations
        self.convergence_threshold = convergence_threshold
        self.renderer = renderer or OffscreenRenderer()
        self.objective = objective or CompositeReconstructionObjective()

    def optimize(
        self,
        hypothesis: PatternHypothesis,
        observation: ReferenceGarmentObservation,
        speed_mode: OptimizationSpeedMode = OptimizationSpeedMode.FAST,
    ) -> tuple[PatternHypothesis, List[OptimizationHistoryEntry]]:
        current_hyp = hypothesis.model_copy(deep=True)
        generator = global_pattern_registry.get(current_hyp.garment_type)
        bounds = generator.get_parameter_bounds() if generator else {
            "body_length": (0.3, 1.5),
            "body_width": (0.2, 1.0),
            "shoulder_width": (0.2, 0.8),
            "sleeve_length": (0.1, 1.0),
        }

        optimizable_params = generator.get_optimizable_parameters() if generator else list(current_hyp.parameters.keys())
        camera = observation.camera_estimate

        # Initial forward render & evaluation
        render_out = self.renderer.render_hypothesis(current_hyp, camera)
        scores = self.objective.evaluate(current_hyp, observation, render_out.bounding_box, render_out.projected_landmarks)
        best_score = scores["total_score"]
        current_hyp.score = best_score

        history: List[OptimizationHistoryEntry] = []
        entry = OptimizationHistoryEntry(
            iteration=0,
            stage="Stage 1: Camera & Initialization",
            adjusted_parameters=dict(current_hyp.parameters),
            total_score=best_score,
            silhouette_score=scores["silhouette_score"],
            landmark_score=scores["landmark_score"],
            construction_score=scores["construction_score"],
            render_artifact_id=render_out.artifact_id,
        )
        history.append(entry)

        # Stage 1: Camera & Scale Refinement
        cam_estimator = CameraEstimator()
        ref_bbox = observation.segmentation.get("front")
        if ref_bbox:
            camera = cam_estimator.refine_camera(camera, ref_bbox, render_out.bounding_box)

        step_sizes = {
            "body_length": 0.04,
            "body_width": 0.04,
            "shoulder_width": 0.02,
            "sleeve_length": 0.03,
            "waist_width": 0.03,
            "chest_width": 0.03,
        }

        # Multi-stage coarse-to-fine optimization loop
        stages = [
            ("Stage 2: Global Dimensions (Coarse)", ["body_length", "body_width"]),
            ("Stage 3: Component Dimensions", ["shoulder_width", "sleeve_length"]),
            ("Stage 4: Local Refinement (Fine)", [p for p in optimizable_params if p not in ["body_length", "body_width", "shoulder_width", "sleeve_length"]]),
        ]

        total_iter = 0

        for stage_name, stage_params in stages:
            if not stage_params:
                continue

            for local_iter in range(self.max_iterations // len(stages)):
                total_iter += 1
                improved = False

                for param_name in stage_params:
                    if param_name not in current_hyp.parameters:
                        continue

                    curr_val = current_hyp.parameters[param_name]
                    base_step = step_sizes.get(param_name, 0.01)
                    # Adaptive step reduction for fine stage
                    step = base_step if "Coarse" in stage_name else base_step * 0.5
                    p_min, p_max = bounds.get(param_name, (0.05, 2.0))

                    for delta in (step, -step):
                        cand_val = max(p_min, min(p_max, round(curr_val + delta, 4)))
                        cand_hyp = current_hyp.model_copy(deep=True)
                        cand_hyp.parameters[param_name] = cand_val

                        cand_render = self.renderer.render_hypothesis(cand_hyp, camera)
                        cand_scores = self.objective.evaluate(cand_hyp, observation, cand_render.bounding_box, cand_render.projected_landmarks)

                        if cand_scores["total_score"] > best_score + 1e-4:
                            best_score = cand_scores["total_score"]
                            current_hyp = cand_hyp
                            current_hyp.score = best_score
                            improved = True
                            scores = cand_scores
                            render_out = cand_render
                            break

                hist_entry = OptimizationHistoryEntry(
                    iteration=total_iter,
                    stage=stage_name,
                    adjusted_parameters=dict(current_hyp.parameters),
                    total_score=best_score,
                    silhouette_score=scores["silhouette_score"],
                    landmark_score=scores["landmark_score"],
                    construction_score=scores["construction_score"],
                    render_artifact_id=render_out.artifact_id,
                )
                history.append(hist_entry)

                if not improved:
                    break

        return current_hyp, history
