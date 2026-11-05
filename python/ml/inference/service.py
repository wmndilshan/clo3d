"""
Learned Garment Model Service — Phase 8

Production inference service wrapping model predictions and interfacing seamlessly with
GarmentReconstructionEngine to provide strong initial parameter priors and top-K hypothesis rankings.
"""
from typing import Dict, List, Optional, Tuple, Any
from python.schemas.inverse_reconstruction_schemas import ReferenceGarmentObservation
from python.schemas.inverse_reconstruction_schemas import PatternHypothesis
from python.schemas.learned_garment_schemas import LearnedPrediction
from python.ml.interface import ILearnedGarmentModel
from python.ml.registry import global_model_registry


class LearnedGarmentModelService:
    """
    Production inference service bridging learned neural models with the garment reconstruction engine.
    """

    def __init__(self, model_version: Optional[str] = None, model: Optional[ILearnedGarmentModel] = None):
        self.model = model or global_model_registry.get_model(model_version)

    def get_learned_prediction(self, observation: ReferenceGarmentObservation) -> LearnedPrediction:
        """Fetch structured LearnedPrediction from model."""
        return self.model.predict(observation)

    def generate_ranked_hypotheses(
        self,
        observation: ReferenceGarmentObservation,
        top_k: int = 3
    ) -> Tuple[LearnedPrediction, List[PatternHypothesis]]:
        """
        Rank pattern hypotheses using model type probabilities and parameter predictions.
        """
        pred = self.get_learned_prediction(observation)

        # Sort garment types by probability
        sorted_types = sorted(
            pred.type_probabilities.items(),
            key=lambda x: x[1],
            reverse=True
        )[:top_k]

        generator_map = {
            "T_SHIRT": "ParametricTShirtGenerator",
            "SHIRT": "BasicShirtPatternGenerator",
            "PANTS": "BasicPantsPatternGenerator",
            "SKIRT": "BasicSkirtPatternGenerator",
            "DRESS": "BasicDressPatternGenerator",
            "HOODIE": "BasicHoodiePatternGenerator",
        }

        hypotheses = []
        for rank, (g_type, prob) in enumerate(sorted_types):
            gen_type = generator_map.get(g_type, "ParametricTShirtGenerator")
            params = {k: v.value for k, v in pred.parameters.items()}

            hyp = PatternHypothesis(
                hypothesis_id=f"hyp_learned_{rank + 1}_{g_type}",
                garment_type=g_type,
                generator_type=gen_type,
                parameters=params,
                score=round(prob, 4),
            )
            hypotheses.append(hyp)

        return pred, hypotheses
