"""
Garment Reconstruction Engine — Phase 6

Main coordinator orchestrating observation parsing, hypothesis generation & ranking,
multi-stage parameter optimization, diagnostics evaluation, and result synthesis.
"""
import uuid
from typing import List, Optional, Any

from python.schemas.inverse_reconstruction_schemas import (
    ReferenceGarmentObservation,
    PatternHypothesis,
    GarmentReconstructionResult,
    OptimizationSpeedMode,
)
from python.vision.pattern_inference_engine import PatternInferenceEngine
from python.vision.pattern_optimizer import CoordinateDescentOptimizer
from python.vision.diagnostics import ReconstructionDiagnosticsEvaluator
from python.pattern.registry import global_pattern_registry


class GarmentReconstructionEngine:
    """
    Core inverse reconstruction pipeline orchestrator.
    """

    def __init__(
        self,
        inference_engine: Optional[PatternInferenceEngine] = None,
        optimizer: Optional[CoordinateDescentOptimizer] = None,
        diagnostics_evaluator: Optional[ReconstructionDiagnosticsEvaluator] = None,
        objective: Optional[Any] = None,
        learned_service: Optional[Any] = None,
    ):
        self.inference_engine = inference_engine or PatternInferenceEngine()
        if optimizer:
            self.optimizer = optimizer
        elif objective:
            self.optimizer = CoordinateDescentOptimizer(objective=objective)
        else:
            self.optimizer = CoordinateDescentOptimizer()
        self.diagnostics_evaluator = diagnostics_evaluator or ReconstructionDiagnosticsEvaluator()

        from python.ml.inference.service import LearnedGarmentModelService
        self.learned_service = learned_service or LearnedGarmentModelService()

    def reconstruct(
        self,
        observation: ReferenceGarmentObservation,
        speed_mode: OptimizationSpeedMode = OptimizationSpeedMode.FAST,
        top_k: int = 3,
        use_learned_prior: bool = True,
    ) -> GarmentReconstructionResult:
        reconstruction_id = f"rec_{uuid.uuid4().hex[:8]}"

        learned_pred = None
        hypotheses = []

        # Step 1: Infer candidate hypotheses (Learned Prior vs Phase 7 Fallback)
        if use_learned_prior and self.learned_service:
            try:
                learned_pred, hypotheses = self.learned_service.generate_ranked_hypotheses(observation, top_k=top_k)
            except Exception:
                hypotheses = []

        if not hypotheses:
            hypotheses = self.inference_engine.infer_hypotheses(observation, top_k=top_k)

        if not hypotheses:
            raise ValueError("No pattern hypotheses could be generated from observation.")

        # Step 2: Optimize best candidate hypothesis
        best_hyp = hypotheses[0]
        optimized_hyp, history = self.optimizer.optimize(best_hyp, observation, speed_mode=speed_mode)

        # Update remaining hypotheses scores
        alt_hypotheses = hypotheses[1:]

        # Step 3: Run sewability and physical simulation diagnostics
        sewability = self.diagnostics_evaluator.evaluate_sewability(optimized_hyp)
        sim_diag = self.diagnostics_evaluator.evaluate_simulation_diagnostics(optimized_hyp)

        warnings = list(sim_diag.warnings)
        if sewability.overall_score < 0.70:
            warnings.append("Low sewability score — review pattern panel geometry.")

        last_hist = history[-1] if history else None
        silhouette_score = last_hist.silhouette_score if last_hist else 0.8

        result = GarmentReconstructionResult(
            reconstruction_id=reconstruction_id,
            best_hypothesis=optimized_hyp,
            alternative_hypotheses=alt_hypotheses,
            final_parameters=dict(optimized_hyp.parameters),
            final_score=optimized_hyp.score,
            component_scores={
                "silhouette": last_hist.silhouette_score if last_hist else 0.8,
                "landmarks": last_hist.landmark_score if last_hist else 0.8,
                "construction": last_hist.construction_score if last_hist else 0.9,
                "sewability": sewability.overall_score,
                "simulation": sim_diag.physical_stability_score,
            },
            landmark_errors={"mean_error": round(1.0 - (last_hist.landmark_score if last_hist else 0.8), 4)},
            silhouette_score=silhouette_score,
            sewability=sewability,
            simulation_diagnostics=sim_diag,
            warnings=warnings,
            model_versions={
                "ontology_version": "v5.0",
                "generator_type": optimized_hyp.generator_type,
                "optimizer": "CoordinateDescentOptimizer_v6",
                "learned_model_version": learned_pred.model_version if learned_pred else "v7.0-heuristic",
            },
            optimization_history=history,
            artifact_ids=[h.render_artifact_id for h in history if h.render_artifact_id],
        )

        return result
