"""
Differentiable Garment Representation & Optimizable Variables.
Represents optimizable variables for camera, body, garment dimensions, curves,
seam allowance, darts, pleats, ease, material parameters, and pose.
Each variable maintains bounds, priors, confidence, and source provenance.
"""

from dataclasses import dataclass, field
from typing import Dict, List, Tuple, Any, Optional
import numpy as np


@dataclass
class OptimizableVariable:
    """Represents a single optimizable scalar variable in inverse design."""
    parameter_id: str
    value: float
    lower_bound: float
    upper_bound: float
    prior: float = 0.0
    confidence: float = 1.0  # 0.0 to 1.0
    source: str = "default_prior"  # "user_constraint", "measured_data", "model_prediction", "generic_prior"

    def clamp(self) -> float:
        self.value = float(np.clip(self.value, self.lower_bound, self.upper_bound))
        return self.value

    def is_valid(self) -> bool:
        return self.lower_bound <= self.value <= self.upper_bound


class DifferentiableGarmentModel:
    """
    Authoritative Parametric Differentiable Garment Model.
    Manages parameters for camera, body, global dimensions, panel dimensions,
    curve control points, seam allowance, darts, pleats, ease, material, and pose.
    """

    def __init__(self, model_id: str = "diff_garment_default"):
        self.model_id = model_id
        self.variables: Dict[str, OptimizableVariable] = {}
        self._init_default_parameters()

    def _init_default_parameters(self):
        # Camera parameters
        self.add_variable("cam_distance", value=2000.0, lower=500.0, upper=5000.0, source="default_prior")
        self.add_variable("cam_yaw_deg", value=0.0, lower=-180.0, upper=180.0, source="default_prior")
        self.add_variable("cam_pitch_deg", value=0.0, lower=-45.0, upper=45.0, source="default_prior")
        self.add_variable("cam_focal_length", value=50.0, lower=18.0, upper=200.0, source="default_prior")

        # Body parameters
        self.add_variable("body_height", value=1750.0, lower=1400.0, upper=2100.0, source="measured_data")
        self.add_variable("body_bust", value=920.0, lower=700.0, upper=1400.0, source="measured_data")
        self.add_variable("body_waist", value=740.0, lower=550.0, upper=1200.0, source="measured_data")
        self.add_variable("body_hip", value=980.0, lower=750.0, upper=1400.0, source="measured_data")

        # Global Garment Dimensions
        self.add_variable("chest_width", value=480.0, lower=350.0, upper=700.0, source="generic_prior")
        self.add_variable("garment_length", value=700.0, lower=400.0, upper=1200.0, source="generic_prior")
        self.add_variable("shoulder_width", value=420.0, lower=300.0, upper=600.0, source="generic_prior")

        # Component Dimensions & Curves
        self.add_variable("sleeve_length", value=600.0, lower=150.0, upper=900.0, source="generic_prior")
        self.add_variable("neckline_depth", value=120.0, lower=40.0, upper=300.0, source="generic_prior")
        self.add_variable("neckline_width", value=180.0, lower=100.0, upper=300.0, source="generic_prior")
        self.add_variable("armhole_depth", value=220.0, lower=140.0, upper=350.0, source="generic_prior")

        # Curve Control Points
        self.add_variable("armhole_curve_cp1_x", value=30.0, lower=0.0, upper=100.0, source="generic_prior")
        self.add_variable("armhole_curve_cp1_y", value=50.0, lower=0.0, upper=150.0, source="generic_prior")

        # Darts, Pleats, Ease, Seam Allowance
        self.add_variable("waist_dart_width", value=25.0, lower=0.0, upper=60.0, source="generic_prior")
        self.add_variable("waist_dart_length", value=140.0, lower=50.0, upper=300.0, source="generic_prior")
        self.add_variable("chest_ease", value=40.0, lower=10.0, upper=150.0, source="generic_prior")
        self.add_variable("seam_allowance", value=10.0, lower=5.0, upper=25.0, source="generic_prior")

        # Material Parameters
        self.add_variable("mat_density_gsm", value=200.0, lower=50.0, upper=800.0, source="generic_prior")
        self.add_variable("mat_stretch_stiffness", value=100.0, lower=10.0, upper=1000.0, source="generic_prior")
        self.add_variable("mat_bend_stiffness", value=0.5, lower=0.01, upper=50.0, source="generic_prior")

    def add_variable(self, param_id: str, value: float, lower: float, upper: float,
                     prior: Optional[float] = None, confidence: float = 1.0, source: str = "generic_prior"):
        p = prior if prior is not None else value
        self.variables[param_id] = OptimizableVariable(
            parameter_id=param_id,
            value=value,
            lower_bound=lower,
            upper_bound=upper,
            prior=p,
            confidence=confidence,
            source=source
        )

    def get_parameter_vector(self, keys: Optional[List[str]] = None) -> np.ndarray:
        target_keys = keys or list(self.variables.keys())
        return np.array([self.variables[k].value for k in target_keys], dtype=np.float64)

    def set_parameter_vector(self, vec: np.ndarray, keys: Optional[List[str]] = None):
        target_keys = keys or list(self.variables.keys())
        for i, k in enumerate(target_keys):
            if k in self.variables:
                self.variables[k].value = float(vec[i])
                self.variables[k].clamp()

    def get_bounds(self, keys: Optional[List[str]] = None) -> List[Tuple[float, float]]:
        target_keys = keys or list(self.variables.keys())
        return [(self.variables[k].lower_bound, self.variables[k].upper_bound) for k in target_keys]

    def get_priors(self, keys: Optional[List[str]] = None) -> np.ndarray:
        target_keys = keys or list(self.variables.keys())
        return np.array([self.variables[k].prior for k in target_keys], dtype=np.float64)

    def get_confidences(self, keys: Optional[List[str]] = None) -> np.ndarray:
        target_keys = keys or list(self.variables.keys())
        return np.array([self.variables[k].confidence for k in target_keys], dtype=np.float64)

    def to_dict(self) -> Dict[str, Any]:
        return {k: v.__dict__ for k, v in self.variables.items()}
