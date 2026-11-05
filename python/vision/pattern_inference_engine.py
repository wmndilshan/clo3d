"""
Pattern Inference Engine Module — Phase 6

Infers top-N PatternHypothesis candidates from ReferenceGarmentObservation,
initializes parametric estimates, and scores hypotheses.
"""
import uuid
from typing import List, Dict, Any, Optional

from python.ontology.garment_ontology import GarmentType, GarmentFamily, ComponentSpecification
from python.schemas.inverse_reconstruction_schemas import (
    PatternHypothesis,
    ReferenceGarmentObservation,
)
from python.pattern.registry import global_pattern_registry
from python.schemas.vision_schemas import MaterialEstimate


class PatternInferenceEngine:
    """
    Inference engine that parses reference observation and produces multiple
    plausible PatternHypothesis candidates.
    """

    def infer_hypotheses(
        self,
        observation: ReferenceGarmentObservation,
        top_k: int = 3,
    ) -> List[PatternHypothesis]:
        garment_type = observation.garment_type
        generator = global_pattern_registry.find(garment_type)

        if not generator:
            # Fallback to T-Shirt generator if specified generator is not available
            garment_type = GarmentType.T_SHIRT
            generator = global_pattern_registry.get(GarmentType.T_SHIRT)

        default_priors = generator.get_default_priors() if generator else {
            "body_length": 0.65,
            "body_width": 0.48,
            "shoulder_width": 0.42,
            "sleeve_length": 0.22,
        }

        # Initialize parameters from observation landmarks if available
        init_params = dict(default_priors)
        first_view = observation.views[0] if observation.views else "front"
        bbox = observation.segmentation.get(first_view)
        if bbox:
            # Estimate body dimensions relative to bounding box
            init_params["body_length"] = round(max(0.3, min(1.4, bbox.height * 1.1)), 4)
            init_params["body_width"] = round(max(0.2, min(0.9, bbox.width * 0.9)), 4)

        hypotheses: List[PatternHypothesis] = []

        # Hypothesis 1: Standard primary generator construction
        hyp1 = PatternHypothesis(
            hypothesis_id=f"hyp_{uuid.uuid4().hex[:8]}",
            garment_type=garment_type,
            generator_type=generator.__class__.__name__ if generator else "TShirtGenerator",
            parameters=dict(init_params),
            panel_structure=["front_body", "back_body", "left_sleeve", "right_sleeve"],
            seam_structure=[{"from": "front_body.shoulder_left", "to": "back_body.shoulder_left"}],
            component_structure=[c.type.value for c in observation.components],
            is_symmetric=True,
            confidence=0.88,
            provenance="primary_generator_inference",
            topology_signature=f"{garment_type.value}_std",
        )
        hypotheses.append(hyp1)

        # Hypothesis 2: Alternative relaxed / fitted parameter variation
        relaxed_params = dict(init_params)
        relaxed_params["body_width"] = round(init_params["body_width"] * 1.1, 4)
        hyp2 = PatternHypothesis(
            hypothesis_id=f"hyp_{uuid.uuid4().hex[:8]}",
            garment_type=garment_type,
            generator_type=generator.__class__.__name__ if generator else "TShirtGenerator",
            parameters=relaxed_params,
            panel_structure=["front_body", "back_body", "left_sleeve", "right_sleeve"],
            seam_structure=[{"from": "front_body.shoulder_left", "to": "back_body.shoulder_left"}],
            component_structure=[c.type.value for c in observation.components],
            is_symmetric=True,
            confidence=0.75,
            provenance="relaxed_fit_hypothesis",
            topology_signature=f"{garment_type.value}_relaxed",
        )
        hypotheses.append(hyp2)

        # Hypothesis 3: Structural variation (e.g. sleeveless / fitted variation)
        fitted_params = dict(init_params)
        fitted_params["sleeve_length"] = round(init_params.get("sleeve_length", 0.22) * 0.5, 4)
        hyp3 = PatternHypothesis(
            hypothesis_id=f"hyp_{uuid.uuid4().hex[:8]}",
            garment_type=garment_type,
            generator_type=generator.__class__.__name__ if generator else "TShirtGenerator",
            parameters=fitted_params,
            panel_structure=["front_body", "back_body"],
            seam_structure=[{"from": "front_body.shoulder_left", "to": "back_body.shoulder_left"}],
            component_structure=[c.type.value for c in observation.components],
            is_symmetric=True,
            confidence=0.68,
            provenance="short_sleeve_hypothesis",
            topology_signature=f"{garment_type.value}_short_sleeve",
        )
        hypotheses.append(hyp3)

        return hypotheses[:top_k]
