"""
Learned Garment Model Interfaces — Phase 8

Defines ILearnedGarmentModel and LearnedGarmentModelProvider abstractions for model-agnostic
neural prediction, supporting PyTorch, ONNX, and graceful Phase 7 Heuristic fallback.
"""
from abc import ABC, abstractmethod
from typing import Dict, List, Optional, Any, Tuple
from python.schemas.inverse_reconstruction_schemas import ReferenceGarmentObservation
from python.schemas.learned_garment_schemas import LearnedPrediction, ParameterPrediction, ModelMetadata
from python.ontology.garment_ontology import GarmentType
from python.pattern.registry import global_pattern_registry


class ILearnedGarmentModel(ABC):
    """
    Model-independent interface for learned garment prior prediction.
    """

    @abstractmethod
    def predict_garment_type(self, observation: ReferenceGarmentObservation) -> Tuple[str, Dict[str, float]]:
        """Return (top1_garment_type, type_probabilities)."""
        pass

    @abstractmethod
    def predict_parameters(
        self,
        observation: ReferenceGarmentObservation,
        garment_type: Optional[str] = None
    ) -> Dict[str, ParameterPrediction]:
        """Return dict of parameter_name -> ParameterPrediction."""
        pass

    @abstractmethod
    def predict_components(
        self,
        observation: ReferenceGarmentObservation,
        garment_type: Optional[str] = None
    ) -> Tuple[List[str], Dict[str, float]]:
        """Return (detected_components, component_probabilities)."""
        pass

    @abstractmethod
    def predict_uncertainty(self, observation: ReferenceGarmentObservation) -> Dict[str, float]:
        """Return param_name -> uncertainty_std_dev."""
        pass

    @abstractmethod
    def predict_embedding(self, observation: ReferenceGarmentObservation) -> List[float]:
        """Return dense feature embedding vector."""
        pass

    @abstractmethod
    def predict(self, observation: ReferenceGarmentObservation) -> LearnedPrediction:
        """Full inference call returning structured LearnedPrediction object."""
        pass


class LearnedGarmentModelProvider(ABC):
    """
    Abstract provider producing ILearnedGarmentModel instances.
    """

    @abstractmethod
    def get_model(self, garment_type: Optional[str] = None) -> ILearnedGarmentModel:
        """Return active learned model instance."""
        pass

    @abstractmethod
    def is_available(self) -> bool:
        """Check if provider dependencies/checkpoints are available."""
        pass


class FallbackModelProvider(ILearnedGarmentModel, LearnedGarmentModelProvider):
    """
    Phase 7 Heuristic Fallback Provider when neural models are unavailable, uncalibrated,
    or fail validation. Uses generator registry defaults and bounding box rules.
    """

    def __init__(self, model_version: str = "v7.0-deterministic-fallback"):
        self.model_version = model_version

    def get_model(self, garment_type: Optional[str] = None) -> ILearnedGarmentModel:
        return self

    def is_available(self) -> bool:
        return True

    def predict_garment_type(self, observation: ReferenceGarmentObservation) -> Tuple[str, Dict[str, float]]:
        g_type = observation.garment_type or "T_SHIRT"
        probs = {"T_SHIRT": 0.16, "SHIRT": 0.16, "PANTS": 0.16, "SKIRT": 0.16, "DRESS": 0.16, "HOODIE": 0.16}
        if g_type in probs:
            probs[g_type] = 0.85
            norm = sum(probs.values())
            probs = {k: v / norm for k, v in probs.items()}
        return g_type, probs

    def predict_parameters(
        self,
        observation: ReferenceGarmentObservation,
        garment_type: Optional[str] = None
    ) -> Dict[str, ParameterPrediction]:
        g_type_str = garment_type or observation.garment_type or "T_SHIRT"
        try:
            enum_type = GarmentType(g_type_str)
        except ValueError:
            enum_type = GarmentType.T_SHIRT

        gen = global_pattern_registry.find(enum_type)
        if not gen:
            priors = {"body_length": 0.65, "body_width": 0.48, "shoulder_width": 0.42, "sleeve_length": 0.22}
            bounds = {"body_length": (0.3, 1.5), "body_width": (0.2, 1.0), "shoulder_width": (0.2, 0.8), "sleeve_length": (0.1, 1.0)}
        else:
            priors = gen.get_default_priors()
            bounds = gen.get_parameter_bounds()

        # Heuristic scaling from bounding box if available
        bbox = observation.segmentation.get("front") or observation.segmentation.get("default")
        scale = observation.scale_reference or 1.70
        if bbox:
            h_meters = bbox.height * scale
            w_meters = bbox.width * scale
            if "body_length" in priors:
                priors["body_length"] = max(bounds["body_length"][0], min(bounds["body_length"][1], h_meters * 0.75))
            if "body_width" in priors:
                priors["body_width"] = max(bounds["body_width"][0], min(bounds["body_width"][1], w_meters * 0.85))

        res = {}
        for p_name, val in priors.items():
            min_b, max_b = bounds.get(p_name, (val * 0.5, val * 1.5))
            norm_val = max(0.0, min(1.0, (val - min_b) / (max_b - min_b) if max_b > min_b else 0.5))
            res[p_name] = ParameterPrediction(
                name=p_name,
                value=round(val, 4),
                normalized_value=round(norm_val, 4),
                confidence=0.60,
                uncertainty=0.10,
                unit="m",
            )
        return res

    def predict_components(
        self,
        observation: ReferenceGarmentObservation,
        garment_type: Optional[str] = None
    ) -> Tuple[List[str], Dict[str, float]]:
        comps = ["front_panel", "back_panel"]
        probs = {"front_panel": 0.95, "back_panel": 0.95, "left_sleeve": 0.80, "right_sleeve": 0.80}
        return comps, probs

    def predict_uncertainty(self, observation: ReferenceGarmentObservation) -> Dict[str, float]:
        params = self.predict_parameters(observation)
        return {k: v.uncertainty for k, v in params.items()}

    def predict_embedding(self, observation: ReferenceGarmentObservation) -> List[float]:
        # Return deterministic dummy 32-dim feature embedding
        return [0.1] * 32

    def predict(self, observation: ReferenceGarmentObservation) -> LearnedPrediction:
        top1_type, type_probs = self.predict_garment_type(observation)
        params = self.predict_parameters(observation, garment_type=top1_type)
        comps, comp_probs = self.predict_components(observation, garment_type=top1_type)
        unc = {k: v.uncertainty for k, v in params.items()}
        emb = self.predict_embedding(observation)

        return LearnedPrediction(
            garment_type=top1_type,
            type_probabilities=type_probs,
            parameters=params,
            parameter_uncertainty=unc,
            components=comps,
            component_probabilities=comp_probs,
            embedding=emb,
            model_version=self.model_version,
            is_fallback=True,
        )
