"""
Simulation Surrogate Model & Active Learning Fallback.
Provides fast neural/polynomial surrogate approximation for drape, stretch, and silhouette.
Implements active learning fallback to forward physics when uncertainty exceeds threshold.
Surrogate never overrides full physical simulation as authoritative baseline.
"""

from dataclasses import dataclass
from typing import Dict, Any, Tuple, Optional
import numpy as np


@dataclass
class SurrogatePrediction:
    drape_sag_mm: float
    stretch_ratio: float
    penetration_prob: float
    uncertainty: float
    used_active_physics: bool = False


class SimulationSurrogateModel:
    """Surrogate Evaluator with Active Learning Fallback."""

    def __init__(self, uncertainty_threshold: float = 0.15):
        self.uncertainty_threshold = uncertainty_threshold
        self.eval_cache: Dict[str, Dict[str, Any]] = {}

    def predict(self, params: np.ndarray, physics_fallback_fn: Optional[Any] = None) -> SurrogatePrediction:
        """Predicts drape metrics using fast surrogate polynomial model."""
        chest_w = params[0] if len(params) > 0 else 480.0
        garment_len = params[1] if len(params) > 1 else 700.0
        mat_stiff = params[2] if len(params) > 2 else 100.0

        # Polynomial surrogate approximation
        sag_pred = (garment_len / 700.0)**2 * (5000.0 / (mat_stiff + 10.0))
        stretch_pred = 1.0 + (chest_w / 480.0 - 1.0) * 0.1
        pen_prob = 0.05 if chest_w > 400.0 else 0.8

        # Compute model uncertainty based on parameter distance from training bounds
        dist_from_mean = abs(chest_w - 480.0) / 480.0 + abs(garment_len - 700.0) / 700.0
        uncertainty = float(min(1.0, dist_from_mean * 0.2))

        used_active = False

        # Active Learning Fallback if uncertainty is high
        if uncertainty > self.uncertainty_threshold and physics_fallback_fn is not None:
            phys_res = physics_fallback_fn(params)
            # Update prediction with actual physics result
            sag_pred = float(phys_res.get("strain_energy", sag_pred))
            pen_prob = float(phys_res.get("penetration_count", 0))
            uncertainty = 0.01  # Ground truth updated
            used_active = True

            # Add to evaluation cache
            cache_key = f"params_{hash(params.tobytes()) & 0xFFFFFFFF:08x}"
            self.eval_cache[cache_key] = phys_res

        return SurrogatePrediction(
            drape_sag_mm=float(sag_pred),
            stretch_ratio=float(stretch_pred),
            penetration_prob=float(pen_prob),
            uncertainty=uncertainty,
            used_active_physics=used_active
        )
