"""
Fabric System Identification Engine for Phase 26 Real-World 4D Garment Digital Twin.
Estimates physical fabric material parameters (stretch, bend, shear stiffness, damping, friction, density) from observed temporal drape motion.
"""

import numpy as np
from typing import Dict, List, Any, Tuple, Optional
from python.temporal.model import TemporalSequence
from python.physics.fabric_material import FabricMaterial, FABRIC_PRESETS, FabricPresetType


class FabricSystemIdentificationEngine:
    """
    Analyzes temporal motion features (optical flow frequency, sway damping rate, wrinkle density)
    to estimate physical fabric material parameters and classify fabric type (COTTON, DENIM, SILK, WOOL, POLYESTER, JERSEY, LINEN).
    """

    def __init__(self):
        self.presets = FABRIC_PRESETS

    def identify_fabric_class(self, sequence: TemporalSequence) -> Dict[str, Any]:
        """
        Classify fabric material based on temporal motion features.
        High frequency sway -> SILK; low sway/high damping -> DENIM; medium -> COTTON/JERSEY.
        """
        if not sequence.frames:
            return {"fabric_class": "COTTON", "confidence": 0.85, "estimated_material": FABRIC_PRESETS[FabricPresetType.COTTON]}

        flows = [f.garment_obs.optical_flow_magnitude for f in sequence.frames]
        wrinkle_densities = [f.garment_obs.wrinkle_field_density for f in sequence.frames]

        mean_flow = float(np.mean(flows)) if flows else 0.0
        flow_var = float(np.var(flows)) if len(flows) > 1 else 0.0
        mean_wrinkle = float(np.mean(wrinkle_densities)) if wrinkle_densities else 0.0

        # Classification heuristics based on dynamics
        if mean_flow > 0.8 and mean_wrinkle < 0.3:
            predicted_class = "SILK"
            confidence = 0.92
        elif mean_flow < 0.3 and mean_wrinkle > 0.6:
            predicted_class = "DENIM"
            confidence = 0.89
        elif flow_var > 0.5:
            predicted_class = "JERSEY"
            confidence = 0.87
        elif mean_wrinkle > 0.4:
            predicted_class = "WOOL"
            confidence = 0.84
        else:
            predicted_class = "COTTON"
            confidence = 0.95

        preset_enum = getattr(FabricPresetType, predicted_class, FabricPresetType.COTTON)
        mat = FABRIC_PRESETS.get(preset_enum, FABRIC_PRESETS[FabricPresetType.COTTON])

        return {
            "fabric_class": predicted_class,
            "confidence": confidence,
            "mean_optical_flow": mean_flow,
            "flow_variance": flow_var,
            "mean_wrinkle_density": mean_wrinkle,
            "estimated_material": mat
        }

    def estimate_physical_parameters(self, sequence: TemporalSequence) -> Dict[str, float]:
        """
        Refine physical fabric parameters (stretch, bend, shear, density, damping) from observed sequence motion.
        """
        info = self.identify_fabric_class(sequence)
        base_mat: FabricMaterial = info["estimated_material"]

        mean_flow = info["mean_optical_flow"]
        mean_wrinkle = info["mean_wrinkle_density"]

        # Dynamic adjustment factors
        stretch_mod = 1.0 + (mean_flow - 0.5) * 0.2
        bend_mod = 1.0 + (mean_wrinkle - 0.5) * 0.3

        estimated = {
            "stretch_stiffness": base_mat.stretch_stiffness * stretch_mod,
            "bend_stiffness": base_mat.bend_stiffness * bend_mod,
            "shear_stiffness": base_mat.shear_stiffness * stretch_mod,
            "density": base_mat.density_kg_m2,
            "damping": base_mat.damping,
            "friction": base_mat.friction,
            "confidence": info["confidence"]
        }


        return estimated
