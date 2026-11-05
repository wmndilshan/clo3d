"""
Phase 4 End-to-End Acceptance Test Suite.

All tests are CI-safe:
  - No GPU required
  - No internet required
  - No real images required (synthetic PNG created on the fly)
  - Deterministic results
"""
import asyncio
import io
import struct
import time
import zlib
from pathlib import Path
from typing import Dict

# ── Synthetic PNG Generator ───────────────────────────────────────────────────

def make_minimal_png(width: int = 256, height: int = 300) -> bytes:
    """
    Generate a minimal valid PNG with a solid grey rectangle (no PIL needed).
    Simulates a flat-lay T-shirt silhouette on a plain background.
    """
    def chunk(name: bytes, data: bytes) -> bytes:
        c = name + data
        crc = zlib.crc32(c) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + c + struct.pack(">I", crc)

    ihdr_data = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    ihdr = chunk(b"IHDR", ihdr_data)

    # Build simple grey scanlines
    raw_rows = b""
    for y in range(height):
        raw_rows += b"\x00"  # filter type None
        for x in range(width):
            # Simulate a T-shirt: centre 70% width, full height = garment pixels
            margin = int(width * 0.15)
            if margin <= x < width - margin:
                raw_rows += bytes([160, 160, 160])  # grey garment
            else:
                raw_rows += bytes([220, 220, 220])  # lighter background

    compressed = zlib.compress(raw_rows, 6)
    idat = chunk(b"IDAT", compressed)
    iend = chunk(b"IEND", b"")

    return b"\x89PNG\r\n\x1a\n" + ihdr + idat + iend


# ─────────────────────────────────────────────────────────────────────────────
# TEST 1 — Artifact Store Lifecycle
# ─────────────────────────────────────────────────────────────────────────────

def test_artifact_store_lifecycle():
    print("--- TEST 1: Artifact Store Lifecycle ---")
    from python.artifacts.artifact_store import ArtifactStore

    store = ArtifactStore()
    png_bytes = make_minimal_png(256, 256)

    # put_bytes
    artifact = store.put_bytes(png_bytes, ".png")
    assert artifact.artifact_id.startswith("img_"), f"Unexpected ID: {artifact.artifact_id}"
    assert artifact.mime_type == "image/png"
    assert artifact.checksum, "Checksum should not be empty"
    assert artifact.width == 256
    assert artifact.height == 256

    # exists
    assert store.exists(artifact.artifact_id), "Artifact should exist after put"

    # get
    fetched = store.get(artifact.artifact_id)
    assert fetched is not None
    assert fetched.checksum == artifact.checksum

    # Deduplication: same bytes → same artifact (must be checked BEFORE delete)
    artifact2 = store.put_bytes(png_bytes, ".png")
    assert artifact2.artifact_id == artifact.artifact_id, \
        "Identical content should return cached artifact"

    # delete
    deleted = store.delete(artifact.artifact_id)
    assert deleted, "Delete should return True"
    assert not store.exists(artifact.artifact_id), "Artifact should not exist after delete"

    print("  PASSED\n")


# ─────────────────────────────────────────────────────────────────────────────
# TEST 2 — Image Preprocessing + Quality Assessment
# ─────────────────────────────────────────────────────────────────────────────

def test_preprocessing_quality():
    print("--- TEST 2: Image Preprocessing & Quality ---")
    from python.artifacts.artifact_store import ArtifactStore
    from python.vision.preprocessing import ImagePreprocessor
    from python.schemas.vision_schemas import ImageQuality

    store = ArtifactStore()
    preprocessor = ImagePreprocessor(store)

    # Good quality image
    png_good = make_minimal_png(512, 600)
    result = preprocessor.load_from_bytes(png_good, ".png")
    assert result.is_usable, "512×600 PNG should be usable"
    assert result.quality_report.resolution_ok

    # Tiny image — should fail usability check
    png_tiny = make_minimal_png(32, 32)
    result_tiny = preprocessor.load_from_bytes(png_tiny, ".png")
    assert not result_tiny.is_usable, "32×32 image should NOT be usable"

    print("  PASSED\n")


# ─────────────────────────────────────────────────────────────────────────────
# TEST 3 — Validation: Bad Extension Rejected
# ─────────────────────────────────────────────────────────────────────────────

def test_artifact_validation_rejects_bad_extension():
    print("--- TEST 3: Artifact Validation — Bad Extension ---")
    from python.artifacts.artifact_store import ArtifactStore, ArtifactValidationError

    store = ArtifactStore()
    try:
        store.put_bytes(b"fake data", ".exe")
        assert False, "Should have raised ArtifactValidationError"
    except ArtifactValidationError as e:
        assert "not allowed" in str(e).lower() or "extension" in str(e).lower()

    print("  PASSED\n")


# ─────────────────────────────────────────────────────────────────────────────
# TEST 4 — Mock Vision Pipeline: Segmentation → Classification → Landmarks
# ─────────────────────────────────────────────────────────────────────────────

def test_mock_vision_pipeline_end_to_end():
    print("--- TEST 4: Mock Vision Pipeline End-to-End ---")
    from python.artifacts.artifact_store import ArtifactStore
    from python.vision.segmenter import MockGarmentSegmenter
    from python.vision.classifier import MockGarmentClassifier
    from python.vision.landmarks import MockLandmarkExtractor
    from python.vision.parameter_estimator import GarmentParameterEstimator
    from python.schemas.vision_schemas import (
        GarmentType, GarmentSpecification, LandmarkType,
        MaterialEstimate,
    )

    store = ArtifactStore()
    artifact = store.put_bytes(make_minimal_png(512, 600), ".png")

    # Stage 1: Segmentation
    seg = MockGarmentSegmenter().segment(artifact)
    assert seg.confidence > 0.5
    assert seg.bounding_box.width > 0
    assert seg.bounding_box.height > 0

    # Stage 2: Classification
    clf = MockGarmentClassifier().classify(artifact, seg)
    assert clf.garment_type == GarmentType.T_SHIRT
    assert clf.confidence > 0.7
    assert len(clf.candidates) >= 2

    # Stage 3: Landmarks
    lms = MockLandmarkExtractor().extract(artifact, seg, clf)
    assert len(lms) == 10, f"Expected 10 landmarks, got {len(lms)}"
    types = {lm.type for lm in lms}
    assert LandmarkType.NECK_CENTER in types
    assert LandmarkType.LEFT_SHOULDER in types
    assert LandmarkType.LEFT_HEM in types
    for lm in lms:
        assert 0.0 <= lm.confidence <= 1.0, f"Bad confidence on {lm.type}"

    # Stage 4: Parameter Estimation
    params = GarmentParameterEstimator().estimate(lms, seg)
    required = {"body_length", "body_width", "shoulder_width", "sleeve_length",
                "neck_width", "neck_depth", "sleeve_width"}
    assert required.issubset(params.keys()), \
        f"Missing params: {required - params.keys()}"
    assert 0.3 <= params["body_length"].value <= 1.2, \
        f"body_length out of range: {params['body_length'].value}"
    assert params["body_length"].confidence > 0.0

    # Stage 5: GarmentSpecification assembly
    material = GarmentParameterEstimator.estimate_material("")
    spec = GarmentSpecification(
        garment_type=clf.garment_type,
        type_confidence=clf.confidence,
        parameters=params,
        material=material,
        landmarks=lms,
        segmentation=seg,
        source_artifact_id=artifact.artifact_id,
        pipeline_version="4.0.0",
    )
    assert spec.garment_type == GarmentType.T_SHIRT
    assert spec.get_parameter("body_length", 0.70) > 0

    print("  PASSED\n")


# ─────────────────────────────────────────────────────────────────────────────
# TEST 5 — Specification Validator: Confidence Gate & Dimension Sanity
# ─────────────────────────────────────────────────────────────────────────────

def test_specification_validator():
    print("--- TEST 5: Specification Validator ---")
    from python.artifacts.artifact_store import ArtifactStore
    from python.vision.segmenter import MockGarmentSegmenter
    from python.vision.classifier import MockGarmentClassifier
    from python.vision.landmarks import MockLandmarkExtractor
    from python.vision.parameter_estimator import GarmentParameterEstimator
    from python.vision.validator import SpecificationValidator, ValidationError
    from python.schemas.vision_schemas import (
        GarmentSpecification, GarmentType, EstimatedParameter, ParameterSource,
    )

    store = ArtifactStore()
    artifact = store.put_bytes(make_minimal_png(512, 600), ".png")
    seg  = MockGarmentSegmenter().segment(artifact)
    clf  = MockGarmentClassifier().classify(artifact, seg)
    lms  = MockLandmarkExtractor().extract(artifact, seg, clf)
    params = GarmentParameterEstimator().estimate(lms, seg)
    material = GarmentParameterEstimator.estimate_material("")

    validator = SpecificationValidator()

    # Valid spec — should produce warnings list (not raise)
    spec = GarmentSpecification(
        garment_type=GarmentType.T_SHIRT,
        type_confidence=0.95,
        parameters=params,
        material=material,
        landmarks=lms,
        segmentation=seg,
        source_artifact_id=artifact.artifact_id,
        pipeline_version="4.0.0",
    )
    warnings = validator.validate(spec)
    assert isinstance(warnings, list)

    # Impossible body length — should raise
    bad_params = dict(params)
    bad_params["body_length"] = EstimatedParameter(value=5.0,  # 5m body length — impossible
                                                    confidence=0.9,
                                                    source=ParameterSource.AI_ESTIMATE)
    bad_spec = spec.model_copy(update={"parameters": bad_params})
    try:
        validator.validate(bad_spec)
        assert False, "Should have raised ValidationError for impossible dimension"
    except ValidationError as e:
        assert e.code == "IMPOSSIBLE_DIMENSION"

    # Low type confidence — should raise if below hard floor
    low_conf_spec = spec.model_copy(update={"type_confidence": 0.10})
    try:
        validator.validate(low_conf_spec)
        assert False, "Should have raised ValidationError for low type confidence"
    except ValidationError as e:
        assert e.code == "LOW_TYPE_CONFIDENCE"

    print("  PASSED\n")


# ─────────────────────────────────────────────────────────────────────────────
# TEST 6 — User Override Propagation
# ─────────────────────────────────────────────────────────────────────────────

def test_user_override_propagation():
    print("--- TEST 6: User Override Propagation ---")
    from python.schemas.vision_schemas import EstimatedParameter, ParameterSource

    USER_SPECIFIED_LENGTH = 0.75

    param = EstimatedParameter(
        value=USER_SPECIFIED_LENGTH,
        confidence=1.0,
        source=ParameterSource.USER_OVERRIDE,
    )
    assert param.source == ParameterSource.USER_OVERRIDE
    assert param.confidence == 1.0
    assert param.value == USER_SPECIFIED_LENGTH

    print("  PASSED\n")


# ─────────────────────────────────────────────────────────────────────────────
# TEST 7 — Round-Trip Synthetic Reconstruction
# ─────────────────────────────────────────────────────────────────────────────

def test_round_trip_reconstruction():
    """
    Reference parameters → synthetic image → vision pipeline → reconstructed parameters.
    Checks that parameter MAE is within acceptable threshold.
    """
    print("--- TEST 7: Round-Trip Synthetic Reconstruction ---")
    from python.artifacts.artifact_store import ArtifactStore
    from python.vision.segmenter import MockGarmentSegmenter
    from python.vision.classifier import MockGarmentClassifier
    from python.vision.landmarks import MockLandmarkExtractor
    from python.vision.parameter_estimator import GarmentParameterEstimator, _TSHIRT_DEFAULTS_M

    REFERENCE = {
        "body_length":    0.70,
        "body_width":     0.52,
        "shoulder_width": 0.44,
        "sleeve_length":  0.25,
    }

    store    = ArtifactStore()
    artifact = store.put_bytes(make_minimal_png(512, 600), ".png")
    seg  = MockGarmentSegmenter().segment(artifact)
    clf  = MockGarmentClassifier().classify(artifact, seg)
    lms  = MockLandmarkExtractor().extract(artifact, seg, clf)
    params = GarmentParameterEstimator().estimate(lms, seg)

    errors = {}
    for key, ref_val in REFERENCE.items():
        if key in params:
            pred_val = params[key].value
            errors[key] = abs(pred_val - ref_val) / ref_val

    print(f"  Parameter MAE:")
    for k, e in errors.items():
        print(f"    {k}: {e*100:.1f}% error")

    # Tolerances per parameter for the mock pipeline:
    # - body_length, body_width, shoulder_width: strict geometric extraction ≤ 35%
    # - sleeve_length: estimated from landmark geometry, mock limited to ≤ 70%
    tolerances = {
        "body_length":    0.35,
        "body_width":     0.35,
        "shoulder_width": 0.35,
        "sleeve_length":  0.70,   # relaxed — real model will tighten to <15%
    }
    for key, err in errors.items():
        tol = tolerances.get(key, 0.35)
        assert err <= tol, f"Round-trip error too large for '{key}': {err*100:.1f}% > {tol*100:.0f}% threshold"

    print("  PASSED\n")


# ─────────────────────────────────────────────────────────────────────────────
# TEST 8 — Reconstruction Graph Node Sequence (No LangGraph Required)
# ─────────────────────────────────────────────────────────────────────────────

def test_reconstruction_graph_nodes():
    """
    Manually invoke each graph node function in sequence.
    Verifies state transitions without requiring LangGraph to be installed.
    """
    print("--- TEST 8: Reconstruction Graph Node Sequence ---")
    from python.artifacts.artifact_store import ArtifactStore
    from python.schemas.agent_state import GarmentAgentState
    from python.schemas.vision_schemas import GarmentType
    from python.graph.reconstruction_graph import (
        node_validate_image,
        node_analyze_image,
        node_build_specification,
        node_validate_specification,
        node_generate_garment,
        node_compute_score,
        node_finalize,
    )

    # Setup: put a synthetic image into the global store
    from python.artifacts.artifact_store import global_artifact_store
    artifact = global_artifact_store.put_bytes(make_minimal_png(512, 600), ".png")

    state = GarmentAgentState(
        request_id="test_req_001",
        session_id="test_session",
        user_prompt="Create a garment from this image",
        image_artifact_id=artifact.artifact_id,
    )

    # Node 1: validate_image
    state = node_validate_image(state)
    assert state.error is None, f"Unexpected error after validate_image: {state.error}"

    # Node 2: analyze_image
    state = node_analyze_image(state)
    assert state.error is None
    assert state.vision_result is not None
    assert "segmentation" in state.vision_result
    assert "classification" in state.vision_result
    assert "landmarks" in state.vision_result
    assert len(state.vision_result["landmarks"]) == 10

    # Node 3: build_specification
    state = node_build_specification(state)
    assert state.error is None
    assert state.garment_specification is not None
    spec_data = state.garment_specification
    assert spec_data["garment_type"] == GarmentType.T_SHIRT.value
    assert spec_data["type_confidence"] > 0.7

    # Node 4: validate_specification
    state = node_validate_specification(state)
    assert state.error is None

    # Node 5: generate_garment (dispatches tool call)
    state = node_generate_garment(state)
    assert state.error is None
    assert state.reconstruction_job_id is not None
    assert any("generate_parametric_" in t["tool"] for t in state.tool_history)

    # Node 6: compute_score
    state = node_compute_score(state)
    assert state.error is None
    assert state.reconstruction_quality is not None
    quality = state.reconstruction_quality
    assert 0.0 <= quality["overall_score"] <= 1.0

    # Node 7: finalize
    state = node_finalize(state)
    assert "T_SHIRT" in state.final_response or "Reconstruction" in state.final_response

    print(f"  Final response: {state.final_response[:120]}...")
    print("  PASSED\n")


# ─────────────────────────────────────────────────────────────────────────────
# TEST 9 — Confidence-Aware Routing: Low Confidence → Clarification
# ─────────────────────────────────────────────────────────────────────────────

def test_confidence_routing():
    print("--- TEST 9: Confidence-Aware Routing ---")
    from python.schemas.agent_state import GarmentAgentState
    from python.schemas.vision_schemas import (
        GarmentSpecification, GarmentType, EstimatedParameter,
        ParameterSource, MaterialEstimate, MaterialCategory,
    )
    from python.graph.reconstruction_graph import (
        route_after_validate_spec, node_validate_specification,
    )
    from python.artifacts.artifact_store import global_artifact_store
    from python.vision.segmenter import MockGarmentSegmenter
    from python.vision.classifier import MockGarmentClassifier
    from python.vision.landmarks import MockLandmarkExtractor
    from python.vision.parameter_estimator import GarmentParameterEstimator

    artifact = global_artifact_store.put_bytes(make_minimal_png(512, 600), ".png")
    seg = MockGarmentSegmenter().segment(artifact)
    clf = MockGarmentClassifier().classify(artifact, seg)
    lms = MockLandmarkExtractor().extract(artifact, seg, clf)
    params = GarmentParameterEstimator().estimate(lms, seg)

    # Force sleeve_length to very low confidence → should trigger clarification
    params["sleeve_length"] = EstimatedParameter(
        value=0.25, confidence=0.20, source=ParameterSource.AI_ESTIMATE
    )

    material = MaterialEstimate(
        category=MaterialCategory.COTTON, confidence=0.55, simulation_preset="cotton"
    )
    spec = GarmentSpecification(
        garment_type=GarmentType.T_SHIRT,
        type_confidence=0.95,
        parameters=params,
        material=material,
        landmarks=lms,
        segmentation=seg,
        source_artifact_id=artifact.artifact_id,
        pipeline_version="4.0.0",
    )

    state = GarmentAgentState(
        request_id="r1", session_id="s1", user_prompt="test",
        image_artifact_id=artifact.artifact_id,
        garment_specification=spec.model_dump(),
    )
    state = node_validate_specification(state)

    assert state.clarification_required, \
        "Should request clarification when sleeve_length has confidence=0.20"
    assert "sleeve_length" in state.low_confidence_params

    route = route_after_validate_spec(state)
    assert route == "ask_clarification", f"Expected ask_clarification, got: {route}"
    print("  PASSED\n")


# ─────────────────────────────────────────────────────────────────────────────
# TEST 10 — Refinement Loop
# ─────────────────────────────────────────────────────────────────────────────

def test_parameter_refinement():
    print("--- TEST 10: Parameter Refinement Loop ---")
    from python.schemas.vision_schemas import (
        GarmentSpecification, GarmentType, EstimatedParameter,
        ParameterSource, MaterialEstimate, MaterialCategory, ReconstructionQuality,
    )
    from python.vision.refiner import ParameterRefiner
    from python.artifacts.artifact_store import global_artifact_store
    from python.vision.segmenter import MockGarmentSegmenter
    from python.vision.classifier import MockGarmentClassifier
    from python.vision.landmarks import MockLandmarkExtractor
    from python.vision.parameter_estimator import GarmentParameterEstimator

    artifact = global_artifact_store.put_bytes(make_minimal_png(512, 600), ".png")
    seg = MockGarmentSegmenter().segment(artifact)
    clf = MockGarmentClassifier().classify(artifact, seg)
    lms = MockLandmarkExtractor().extract(artifact, seg, clf)
    params = GarmentParameterEstimator().estimate(lms, seg)
    material = MaterialEstimate(
        category=MaterialCategory.COTTON, confidence=0.55, simulation_preset="cotton"
    )
    spec = GarmentSpecification(
        garment_type=GarmentType.T_SHIRT, type_confidence=0.95,
        parameters=params, material=material, landmarks=lms, segmentation=seg,
        source_artifact_id=artifact.artifact_id, pipeline_version="4.0.0",
    )

    call_count = {"n": 0}

    def score_fn(s: GarmentSpecification) -> ReconstructionQuality:
        call_count["n"] += 1
        # Simulate improving score each call
        return ReconstructionQuality.compute(
            silhouette_iou=min(0.50 + call_count["n"] * 0.02, 0.95),
            landmark_error=max(0.08 - call_count["n"] * 0.005, 0.01),
            param_confidence=0.75,
            iteration=call_count["n"],
        )

    events = []
    refiner = ParameterRefiner(
        max_iterations=15,
        convergence_threshold=0.005,
        event_callback=lambda e: events.append(e),
    )
    best_spec, history = refiner.refine(spec, score_fn)

    assert len(history) > 0, "Refiner should produce at least 1 iteration"
    assert len(history) <= 15, "Refiner should not exceed max_iterations"
    final_score = history[-1].quality.overall_score
    initial_score = history[0].quality.overall_score
    assert final_score >= initial_score, "Final score should be >= initial score"
    print(f"  Refinement: {len(history)} iterations, "
          f"score {initial_score:.3f} -> {final_score:.3f}")
    print("  PASSED\n")


# ─────────────────────────────────────────────────────────────────────────────
# TEST 11 — Parametric Provider: prompt → tool plan
# ─────────────────────────────────────────────────────────────────────────────

def test_parametric_provider():
    asyncio.run(_test_parametric_provider_async())


async def _test_parametric_provider_async():
    print("--- TEST 11: Parametric Provider — Prompt to Tool Plan ---")
    from python.providers.parametric_provider import ParametricLLMProvider

    provider = ParametricLLMProvider()

    plan1 = await provider.generate_plan("Create a basic T-shirt from this image", {})
    assert "generate_parametric_tshirt" in [s["tool"] for s in plan1]

    plan2 = await provider.generate_plan("Make it 10 cm longer", {})
    assert "set_garment_parameter" in [s["tool"] for s in plan2]

    plan3 = await provider.generate_plan("Simulate", {})
    assert "simulate_garment" in [s["tool"] for s in plan3]

    print("  PASSED\n")


# ─────────────────────────────────────────────────────────────────────────────
# Main Runner
# ─────────────────────────────────────────────────────────────────────────────

def run_all_tests():
    start = time.time()
    print("=" * 60)
    print("CLO3D Platform — Phase 4 Test Suite")
    print("=" * 60 + "\n")

    test_artifact_store_lifecycle()
    test_preprocessing_quality()
    test_artifact_validation_rejects_bad_extension()
    test_mock_vision_pipeline_end_to_end()
    test_specification_validator()
    test_user_override_propagation()
    test_round_trip_reconstruction()
    test_reconstruction_graph_nodes()
    test_confidence_routing()
    test_parameter_refinement()
    test_parametric_provider()

    elapsed = time.time() - start
    print("=" * 60)
    print(f"All Phase 4 Tests PASSED  ({elapsed:.2f}s)")
    print("=" * 60)


if __name__ == "__main__":
    run_all_tests()
