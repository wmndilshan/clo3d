"""
LangGraph Reconstruction Graph — Phase 4

9-node modular workflow for converting a 2D clothing image into a
parametric garment via the deterministic Phase 3 engine.

Node execution order (with conditional routing):
  ValidateImage
     ↓
  AnalyzeImage
     ↓
  BuildSpecification
     ↓
  ValidateSpecification
     ↓ (if confidence_low → AskClarification, else → GenerateGarment)
  GenerateGarment
     ↓
  ComputeReconstructionScore
     ↓ (if score < 0.60 → RefineParameters, else → FinalizeReconstruction)
  RefineParameters
     ↓
  FinalizeReconstruction
"""
import time
import uuid
from typing import Any, Dict

from python.artifacts.artifact_store import global_artifact_store
from python.schemas.agent_state import GarmentAgentState
from python.schemas.vision_schemas import (
    GarmentSpecification,
    GarmentType,
    MaterialEstimate,
    MaterialCategory,
    ReconstructionQuality,
    EstimatedParameter,
    ParameterSource,
)
from python.vision.segmenter import MockGarmentSegmenter
from python.vision.classifier import MockGarmentClassifier
from python.vision.landmarks import MockLandmarkExtractor
from python.vision.parameter_estimator import GarmentParameterEstimator
from python.vision.comparator import (
    SilhouetteComparator,
    BoundingBox,
    compute_reconstruction_quality,
)
from python.vision.refiner import ParameterRefiner
from python.vision.validator import (
    VisionResultValidator,
    SpecificationValidator,
    ValidationError,
)

# Acceptance threshold — below this score the refiner runs
REFINEMENT_TRIGGER_SCORE = 0.60
# Low-confidence parameter threshold — triggers clarification request
CLARIFICATION_CONFIDENCE_THRESHOLD = 0.50

# Module-level pipeline objects (stateless, safe to share)
_segmenter    = MockGarmentSegmenter()
_classifier   = MockGarmentClassifier()
_extractor    = MockLandmarkExtractor()
_estimator    = GarmentParameterEstimator()
_img_validator = VisionResultValidator()
_spec_validator = SpecificationValidator()
_silhouette   = SilhouetteComparator()


# ─── Node Implementations ─────────────────────────────────────────────────────

def node_validate_image(state: GarmentAgentState) -> GarmentAgentState:
    """Node 1: Verify image artifact is valid and quality is acceptable."""
    artifact_id = state.image_artifact_id
    if not artifact_id or not global_artifact_store.exists(artifact_id):
        state = state.model_copy(update={
            "error": f"Image artifact '{artifact_id}' not found in store.",
        })
        return state

    artifact = global_artifact_store.get(artifact_id)
    # Basic quality gate (delegate to preprocessor quality heuristic)
    if artifact.width < 64 or artifact.height < 64:
        state = state.model_copy(update={
            "error": f"Image too small ({artifact.width}x{artifact.height}). Minimum 64×64.",
        })
    return state


def node_analyze_image(state: GarmentAgentState) -> GarmentAgentState:
    """Node 2: Run segmentation → classification → landmark extraction."""
    if state.error:
        return state

    artifact = global_artifact_store.get(state.image_artifact_id)

    seg = _segmenter.segment(artifact)
    clf = _classifier.classify(artifact, seg)
    lms = _extractor.extract(artifact, seg, clf)

    # Store raw intermediate results compactly in state (no large arrays)
    state = state.model_copy(update={
        "vision_result": {
            "segmentation": seg.model_dump(),
            "classification": clf.model_dump(),
            "landmarks": [lm.model_dump() for lm in lms],
        },
    })
    return state


def node_build_specification(state: GarmentAgentState) -> GarmentAgentState:
    """Node 3: Assemble GarmentSpecification from intermediate vision results."""
    if state.error:
        return state

    vr = state.vision_result
    from python.schemas.vision_schemas import (
        ClassificationResult, GarmentLandmark,
        SegmentationResult, BoundingBox, LandmarkType,
    )

    seg = SegmentationResult(**vr["segmentation"])
    clf = ClassificationResult(**vr["classification"])
    lms = [GarmentLandmark(**lm) for lm in vr["landmarks"]]

    # Apply user overrides BEFORE estimation so estimator can see them
    user_overrides = state.user_overrides
    params = _estimator.estimate(lms, seg)
    for param_name, override_val in user_overrides.items():
        params[param_name] = EstimatedParameter(
            value=float(override_val),
            confidence=1.0,
            source=ParameterSource.USER_OVERRIDE,
        )

    material = _estimator.estimate_material(
        global_artifact_store.get(state.image_artifact_id).path
    )

    spec = GarmentSpecification(
        garment_type=clf.garment_type,
        type_confidence=clf.confidence,
        parameters=params,
        material=material,
        landmarks=lms,
        segmentation=seg,
        source_artifact_id=state.image_artifact_id,
        pipeline_version="4.0.0",
    )

    state = state.model_copy(update={"garment_specification": spec.model_dump()})
    return state


def node_validate_specification(state: GarmentAgentState) -> GarmentAgentState:
    """Node 4: Run dimension sanity checks + confidence gating."""
    if state.error:
        return state

    spec = GarmentSpecification(**state.garment_specification)
    try:
        warnings = _spec_validator.validate(spec)
    except ValidationError as e:
        state = state.model_copy(update={"error": f"{e.code}: {e.message}"})
        return state

    low_conf = spec.has_low_confidence_params(CLARIFICATION_CONFIDENCE_THRESHOLD)

    state = state.model_copy(update={
        "clarification_required": len(low_conf) > 0,
        "low_confidence_params": low_conf,
        "garment_specification": spec.model_copy(update={"warnings": warnings}).model_dump(),
    })
    return state


def node_ask_clarification(state: GarmentAgentState) -> GarmentAgentState:
    """Node 5 (conditional): Emit user-readable clarification request."""
    lcp = state.low_confidence_params
    msg = (
        f"The following parameters have low confidence and may need your review: "
        f"{lcp}. I will use estimated defaults and continue, but you can override "
        "them via the Inspector panel."
    )
    state = state.model_copy(update={
        "final_response": msg,
        "clarification_required": False,  # continue after informing user
    })
    return state


def node_generate_garment(state: GarmentAgentState) -> GarmentAgentState:
    """Node 6: Call the Phase 5 parametric pattern generator registry."""
    if state.error:
        return state

    spec = GarmentSpecification(**state.garment_specification)
    from python.pattern.registry import global_pattern_registry
    from python.ontology.garment_ontology import GARMENT_FAMILY_MAP

    family = GARMENT_FAMILY_MAP.get(spec.garment_type, "UPPER_BODY")
    spec.garment_family = family.value if hasattr(family, "value") else str(family)

    pattern_dict, graph = global_pattern_registry.generate(spec.garment_type, spec)

    job_id = f"recon_{uuid.uuid4().hex[:8]}"
    state = state.model_copy(update={
        "reconstruction_job_id": job_id,
        "garment_specification": spec.model_dump(),
        "tool_history": state.tool_history + [{
            "tool": f"generate_parametric_{spec.garment_type.value.lower()}",
            "params": pattern_dict.get("parameters", {}),
            "job_id": job_id,
            "status": "dispatched",
            "timestamp": time.time(),
        }],
    })
    return state


def node_compute_score(state: GarmentAgentState) -> GarmentAgentState:
    """Node 7: Compute silhouette IoU and overall reconstruction quality."""
    if state.error:
        return state

    spec = GarmentSpecification(**state.garment_specification)

    # Reference bounding box from segmentation
    ref_bbox = BoundingBox(**spec.segmentation.model_dump()["bounding_box"])

    # Generated garment bounding box: approximated from parameter ratios
    w = spec.parameters.get("body_width",    EstimatedParameter(value=0.52, confidence=0.8)).value
    l = spec.parameters.get("body_length",   EstimatedParameter(value=0.70, confidence=0.8)).value
    iw = spec.segmentation.image_width or 512
    ih = spec.segmentation.image_height or 512
    norm_factor = ih / 0.70   # scale from metres to pixels

    gen_bbox = BoundingBox(
        x=ref_bbox.center_x - (w * norm_factor / 2),
        y=ref_bbox.center_y - (l * norm_factor / 2),
        width=w * norm_factor,
        height=l * norm_factor,
    )

    iou = _silhouette.compute_iou(ref_bbox, gen_bbox)
    mean_conf = sum(p.confidence for p in spec.parameters.values()) / max(len(spec.parameters), 1)

    quality = compute_reconstruction_quality(
        silhouette_iou=iou,
        landmark_error=0.05,    # placeholder — real value from 3D landmark projection
        param_confidence=mean_conf,
    )

    state = state.model_copy(update={"reconstruction_quality": quality.model_dump()})
    return state


def node_refine_parameters(state: GarmentAgentState) -> GarmentAgentState:
    """Node 8 (conditional): Run bounded hill-climbing parameter refinement."""
    if state.error:
        return state

    spec = GarmentSpecification(**state.garment_specification)
    ref_quality = ReconstructionQuality(**state.reconstruction_quality)

    events = []

    def score_fn(candidate_spec: GarmentSpecification) -> ReconstructionQuality:
        """Simulate score — in production this would call the 3D renderer."""
        return ReconstructionQuality.compute(
            silhouette_iou=min(ref_quality.silhouette_iou + 0.03, 0.95),
            landmark_error=0.04,
            param_confidence=sum(p.confidence for p in candidate_spec.parameters.values())
                             / max(len(candidate_spec.parameters), 1),
            iteration=len(events),
        )

    refiner = ParameterRefiner(max_iterations=10, convergence_threshold=0.005)
    best_spec, history = refiner.refine(spec, score_fn)

    history_records = [
        {
            "iteration": e.iteration,
            "overall_score": e.quality.overall_score,
            "params": e.adjusted_params,
        }
        for e in history
    ]

    final_quality = history[-1].quality if history else ref_quality

    state = state.model_copy(update={
        "garment_specification": best_spec.model_dump(),
        "reconstruction_quality": final_quality.model_dump(),
        "optimization_history": history_records,
    })
    return state


def node_finalize(state: GarmentAgentState) -> GarmentAgentState:
    """Node 9: Mark reconstruction complete and compose final response."""
    if state.error:
        state = state.model_copy(update={
            "final_response": f"Reconstruction failed: {state.error}",
        })
        return state

    quality = ReconstructionQuality(**state.reconstruction_quality)
    spec = GarmentSpecification(**state.garment_specification)

    params_summary = "; ".join(
        f"{k}={v.value:.2f}m (conf={v.confidence:.0%})"
        for k, v in spec.parameters.items()
        if k in ("body_length", "body_width", "shoulder_width", "sleeve_length")
    )

    response = (
        f"Reconstruction complete! Detected {spec.garment_type.value} "
        f"(confidence {spec.type_confidence:.0%}). "
        f"Match score: {quality.overall_score:.2f}. "
        f"Parameters: {params_summary}."
    )
    if quality.warnings:
        response += f" Warnings: {'; '.join(quality.warnings)}"

    state = state.model_copy(update={"final_response": response})
    return state


# ─── Graph Router Functions ───────────────────────────────────────────────────

def route_after_validate_spec(state: GarmentAgentState) -> str:
    if state.error:
        return "finalize"
    if state.clarification_required:
        return "ask_clarification"
    return "generate_garment"


def route_after_score(state: GarmentAgentState) -> str:
    if state.error:
        return "finalize"
    q = ReconstructionQuality(**state.reconstruction_quality)
    if q.overall_score < REFINEMENT_TRIGGER_SCORE:
        return "refine_parameters"
    return "finalize"


# ─── Graph Builder ────────────────────────────────────────────────────────────

def build_reconstruction_graph():
    """
    Build and return the LangGraph StateGraph for image reconstruction.
    Wires all 9 nodes with conditional routing.
    """
    try:
        from langgraph.graph import StateGraph, END
    except ImportError:
        # Graceful degradation when LangGraph is not installed
        return None

    graph = StateGraph(GarmentAgentState)

    graph.add_node("validate_image",          node_validate_image)
    graph.add_node("analyze_image",           node_analyze_image)
    graph.add_node("build_specification",     node_build_specification)
    graph.add_node("validate_specification",  node_validate_specification)
    graph.add_node("ask_clarification",       node_ask_clarification)
    graph.add_node("generate_garment",        node_generate_garment)
    graph.add_node("compute_score",           node_compute_score)
    graph.add_node("refine_parameters",       node_refine_parameters)
    graph.add_node("finalize",                node_finalize)

    graph.set_entry_point("validate_image")

    graph.add_edge("validate_image",      "analyze_image")
    graph.add_edge("analyze_image",       "build_specification")
    graph.add_edge("build_specification", "validate_specification")

    graph.add_conditional_edges(
        "validate_specification",
        route_after_validate_spec,
        {
            "ask_clarification": "ask_clarification",
            "generate_garment":  "generate_garment",
            "finalize":          "finalize",
        },
    )

    graph.add_edge("ask_clarification", "generate_garment")
    graph.add_edge("generate_garment",  "compute_score")

    graph.add_conditional_edges(
        "compute_score",
        route_after_score,
        {
            "refine_parameters": "refine_parameters",
            "finalize":          "finalize",
        },
    )

    graph.add_edge("refine_parameters", "finalize")
    graph.add_edge("finalize",          END)

    return graph.compile()


# Lazily compiled singleton
_compiled_graph = None

def get_reconstruction_graph():
    global _compiled_graph
    if _compiled_graph is None:
        _compiled_graph = build_reconstruction_graph()
    return _compiled_graph
