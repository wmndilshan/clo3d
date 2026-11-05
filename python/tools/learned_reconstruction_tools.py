"""
Learned Reconstruction AI Tools — Phase 8

Typed semantic AI tools for inspecting learned model predictions, comparing heuristic vs learned
initializations, executing neural-guided reconstructions, and querying model confidence.
"""
from typing import Dict, List, Any, Optional

from python.schemas.inverse_reconstruction_schemas import ReferenceGarmentObservation
from python.schemas.learned_garment_schemas import LearnedPrediction
from python.ml.inference.service import LearnedGarmentModelService
from python.ml.registry import global_model_registry
from python.vision.reconstruction_engine import GarmentReconstructionEngine
from python.vision.benchmark import ReconstructionBenchmark


def predict_garment_parameters(
    observation_dict: Dict[str, Any],
    model_version: Optional[str] = None
) -> Dict[str, Any]:
    """
    AI Tool: Predict garment type, normalized parameters, components, and uncertainty from an observation dictionary.
    """
    try:
        obs = ReferenceGarmentObservation(**observation_dict)
    except Exception as exc:
        return {"error": f"Invalid ReferenceGarmentObservation: {str(exc)}"}

    service = LearnedGarmentModelService(model_version=model_version)
    pred = service.get_learned_prediction(obs)
    return pred.model_dump()


def inspect_learned_prediction(model_version: Optional[str] = None) -> Dict[str, Any]:
    """
    AI Tool: Inspect active learned model metadata, version, and status.
    """
    meta = global_model_registry.get_metadata(model_version)
    if meta:
        return meta.model_dump()
    return {"error": f"Model version {model_version} not found."}


def compare_learned_vs_optimized(
    garment_types: Optional[List[str]] = None,
    samples_per_type: int = 2
) -> Dict[str, Any]:
    """
    AI Tool: Execute comparative benchmark across Pipeline A (Heuristic), Pipeline B (Learned Hybrid), and Pipeline C (Learned Only).
    """
    bm = ReconstructionBenchmark()
    res = bm.run_comparative_benchmark(garment_types=garment_types, samples_per_type=samples_per_type)
    return {
        "pipeline_a_summary": res["pipeline_a_heuristic_opt"].summary_metrics.get("normalized_param_error", {}).model_dump() if "normalized_param_error" in res["pipeline_a_heuristic_opt"].summary_metrics else {},
        "pipeline_b_summary": res["pipeline_b_learned_opt"].summary_metrics.get("normalized_param_error", {}).model_dump() if "normalized_param_error" in res["pipeline_b_learned_opt"].summary_metrics else {},
        "pipeline_c_summary": res["pipeline_c_learned_only"].summary_metrics.get("normalized_param_error", {}).model_dump() if "normalized_param_error" in res["pipeline_c_learned_only"].summary_metrics else {},
    }


def run_neural_reconstruction(
    observation_dict: Dict[str, Any],
    speed_mode: str = "fast"
) -> Dict[str, Any]:
    """
    AI Tool: Execute end-to-end hybrid neural + deterministic pattern reconstruction.
    """
    try:
        obs = ReferenceGarmentObservation(**observation_dict)
    except Exception as exc:
        return {"error": f"Invalid observation input: {str(exc)}"}

    engine = GarmentReconstructionEngine()
    res = engine.reconstruct(obs, speed_mode=speed_mode, use_learned_prior=True)
    return res.model_dump()
