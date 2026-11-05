"""
Temporal Multi-Frame Loss Objectives & Regularization for Phase 26 Inverse Design.
Computes frame-weighted visual loss, wrinkle consistency, physics loss, and temporal parameter smoothness.
"""

import numpy as np
from typing import Dict, List, Any, Optional
from python.temporal.model import TemporalSequence
from python.temporal.xpbd_temporal import WrinkleField


class WrinkleConsistencyObjective:
    """
    Evaluates discrepancy between observed wrinkle density and simulated wrinkle field across sequence frames.
    """

    def __init__(self, weight: float = 0.10):
        self.weight = weight

    def evaluate(self, sequence: TemporalSequence, simulated_wrinkles: List[WrinkleField]) -> float:
        if not sequence.frames or not simulated_wrinkles:
            return 0.0

        errors = []
        for idx, f in enumerate(sequence.frames):
            obs_density = f.garment_obs.wrinkle_field_density
            if idx < len(simulated_wrinkles):
                sim_amp = np.mean(simulated_wrinkles[idx].amplitude) if simulated_wrinkles[idx].amplitude else 0.0
                errors.append((obs_density - sim_amp) ** 2)

        return self.weight * float(np.mean(errors)) if errors else 0.0


class TemporalSmoothnessObjective:
    """
    Penalizes frame-to-frame parameter oscillations to ensure CAD garment parameters remain temporally stable.
    $$L_{\\text{smooth}} = \\sum_{t=1}^{T-1} \\| \\theta_t - \\theta_{t-1} \\|^2$$
    """

    def __init__(self, smoothness_weight: float = 0.20):
        self.weight = smoothness_weight

    def evaluate_parameter_trajectory(self, parameter_history: List[Dict[str, float]]) -> float:
        if len(parameter_history) < 2:
            return 0.0

        keys = parameter_history[0].keys()
        diffs = []
        for i in range(1, len(parameter_history)):
            p_prev = parameter_history[i-1]
            p_curr = parameter_history[i]
            step_diff = sum((p_curr[k] - p_prev[k]) ** 2 for k in keys if k in p_prev and k in p_curr)
            diffs.append(step_diff)

        return self.weight * float(np.mean(diffs)) if diffs else 0.0


class TemporalInverseDesignObjective:
    """
    Composite Multi-Frame Temporal Objective Function for Phase 26 Inverse Design:
    $$L_{\\text{total}} = \\sum_{t} w_t L_{\\text{frame}}(t) + \\lambda_{\\text{temporal}} L_{\\text{temporal}} + \\lambda_{\\text{physics}} L_{\\text{physics}} + \\lambda_{\\text{pattern}} L_{\\text{pattern}}$$
    """

    def __init__(
        self,
        w_frame: float = 1.0,
        lambda_temporal: float = 0.15,
        lambda_physics: float = 0.10,
        lambda_pattern: float = 0.05
    ):
        self.w_frame = w_frame
        self.lambda_temporal = lambda_temporal
        self.lambda_physics = lambda_physics
        self.lambda_pattern = lambda_pattern
        self.wrinkle_obj = WrinkleConsistencyObjective()
        self.smoothness_obj = TemporalSmoothnessObjective()

    def evaluate_total_loss(
        self,
        sequence: TemporalSequence,
        frame_losses: List[float],
        parameter_trajectory: Optional[List[Dict[str, float]]] = None,
        simulated_wrinkles: Optional[List[WrinkleField]] = None,
        physics_penetration_energy: float = 0.0
    ) -> Dict[str, float]:
        """Compute breakdown of all loss components across temporal sequence."""
        # 1. Accumulated frame visual loss
        l_frame_total = sum(frame_losses) if frame_losses else 0.0
        mean_l_frame = (l_frame_total / len(frame_losses)) if frame_losses else 0.0

        # 2. Temporal smoothness & wrinkle loss
        l_smooth = self.smoothness_obj.evaluate_parameter_trajectory(parameter_trajectory) if parameter_trajectory else 0.0
        l_wrinkle = self.wrinkle_obj.evaluate(sequence, simulated_wrinkles or [])
        l_temporal = l_smooth + l_wrinkle

        # 3. Physics energy & penetration loss
        l_physics = self.lambda_physics * physics_penetration_energy

        # 4. Pattern prior regularization loss
        l_pattern = 0.0
        if parameter_trajectory and len(parameter_trajectory) > 0:
            latest_params = parameter_trajectory[-1]
            l_pattern = self.lambda_pattern * sum(abs(v) for v in latest_params.values() if isinstance(v, (int, float)))

        total_loss = (self.w_frame * mean_l_frame) + (self.lambda_temporal * l_temporal) + l_physics + l_pattern

        return {
            "total_loss": float(total_loss),
            "frame_loss": float(mean_l_frame),
            "temporal_loss": float(l_temporal),
            "smoothness_loss": float(l_smooth),
            "wrinkle_loss": float(l_wrinkle),
            "physics_loss": float(l_physics),
            "pattern_loss": float(l_pattern)
        }
