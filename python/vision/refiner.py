"""
Iterative parameter refinement loop.

Adjusts a controlled subset of GarmentParameters to minimise reconstruction
error (silhouette IoU + landmark alignment).  The loop is deterministic and
bounded — no unbounded optimisation.

Does NOT modify mesh vertices.  Only adjusts parametric inputs.
"""
import asyncio
from dataclasses import dataclass, field
from typing import Callable, Dict, List, Optional

from python.schemas.vision_schemas import (
    EstimatedParameter,
    GarmentSpecification,
    ParameterSource,
    ReconstructionQuality,
)
from python.vision.comparator import compute_reconstruction_quality

# Parameters eligible for automatic refinement (in order of priority)
REFINABLE_PARAMS = ["body_length", "body_width", "shoulder_width", "sleeve_length"]

# Step sizes for gradient-free search (metres)
STEP_SIZES = {
    "body_length":    0.01,
    "body_width":     0.01,
    "shoulder_width": 0.005,
    "sleeve_length":  0.01,
}


@dataclass
class RefinementEvent:
    iteration: int
    quality: ReconstructionQuality
    adjusted_params: Dict[str, float]


class ParameterRefiner:
    """
    Deterministic hill-climbing parameter refinement.
    Adjusts one parameter at a time, keeps the change that improves the score.

    Parameters:
        max_iterations:         Hard cap on refinement loops.
        convergence_threshold:  Stops early if improvement per iteration falls below this.
        timeout_seconds:        Cancellation guard for long-running jobs.
        event_callback:         Called after each iteration (for progress streaming).
    """

    def __init__(
        self,
        max_iterations: int = 20,
        convergence_threshold: float = 0.005,
        timeout_seconds: float = 30.0,
        event_callback: Optional[Callable[[RefinementEvent], None]] = None,
    ):
        self.max_iterations = max_iterations
        self.convergence_threshold = convergence_threshold
        self.timeout_seconds = timeout_seconds
        self.event_callback = event_callback

    def refine(
        self,
        spec: GarmentSpecification,
        score_fn: Callable[[GarmentSpecification], ReconstructionQuality],
    ) -> tuple[GarmentSpecification, List[RefinementEvent]]:
        """
        Run the refinement loop.

        Args:
            spec:     Initial GarmentSpecification.
            score_fn: Function that generates a garment from spec and returns quality score.

        Returns:
            Tuple of (best_spec, list of RefinementEvents per iteration).
        """
        import time
        start = time.time()
        history: List[RefinementEvent] = []
        current_spec = spec.model_copy(deep=True)
        best_quality = score_fn(current_spec)

        for iteration in range(self.max_iterations):
            if time.time() - start > self.timeout_seconds:
                break  # Timeout guard

            improved = False
            for param_name in REFINABLE_PARAMS:
                if param_name not in current_spec.parameters:
                    continue
                param = current_spec.parameters[param_name]
                step = STEP_SIZES.get(param_name, 0.01)

                for delta in (step, -step):
                    candidate = current_spec.model_copy(deep=True)
                    new_val = max(0.05, param.value + delta)
                    candidate.parameters[param_name] = EstimatedParameter(
                        value=round(new_val, 4),
                        confidence=min(param.confidence * 1.02, 0.99),  # slight boost after opt
                        source=ParameterSource.OPTIMIZED,
                    )
                    quality = score_fn(candidate)

                    if quality.overall_score > best_quality.overall_score + 1e-4:
                        best_quality = quality
                        current_spec = candidate
                        improved = True
                        break  # one improvement per param per iteration

            event = RefinementEvent(
                iteration=iteration + 1,
                quality=best_quality,
                adjusted_params={
                    k: v.value for k, v in current_spec.parameters.items()
                    if k in REFINABLE_PARAMS
                },
            )
            history.append(event)

            if self.event_callback:
                self.event_callback(event)

            if not improved or (
                len(history) > 1
                and abs(history[-1].quality.overall_score - history[-2].quality.overall_score)
                < self.convergence_threshold
            ):
                break  # Converged

        return current_spec, history
