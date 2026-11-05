"""
Phase 27 Wave 10 — Real Image-to-Pattern Pipeline Integration Test.

Verifies end-to-end integration:
REAL IMAGE → REAL OBSERVATION → REAL LANDMARKS/SEGMENTATION → GARMENT PARAMETER ESTIMATION → CAD PATTERN INFERENCE
"""

import pytest

from python.multimodal.observation import ImageIngestionPipeline
from python.multimodal.vision import VisionProcessor
from python.vision.parameter_estimator import GarmentParameterEstimator
from python.vision.classical_segmenter import ClassicalGarmentSegmenter
from python.vision.classical_landmarks import ClassicalLandmarkDetector
from python.schemas.vision_schemas import ParameterSource
from python.artifacts.artifact_store import ImageArtifact
from python.tests.fixtures.generate_test_fixtures import generate_all_fixtures


@pytest.fixture(scope="module")
def image_fixtures():
    return generate_all_fixtures()


class TestWave10PipelineIntegration:

    def test_real_image_to_estimated_garment_parameters(self, image_fixtures):
        pipeline = ImageIngestionPipeline()
        processor = VisionProcessor()
        estimator = GarmentParameterEstimator()

        # Ingest wide T-shirt image
        obs_wide = pipeline.ingest_image(image_fixtures["yellow_tshirt_wide"])
        assert obs_wide.content_hash != ""

        # Extract real pixel landmarks & segmentation
        landmarks_wide = processor.detect_garment_landmarks(obs_wide)
        seg_res_wide = processor.segmenter.segment_tensor(processor._ensure_tensor(obs_wide)[0])

        # Estimate physical CAD parameters from observed pixel keypoints
        params_wide = estimator.estimate(landmarks_wide, seg_res_wide)

        assert "body_width" in params_wide
        assert "shoulder_width" in params_wide
        assert params_wide["shoulder_width"].source == ParameterSource.AI_ESTIMATE
        assert params_wide["shoulder_width"].confidence > 0.80

        # Ingest long purple T-shirt image
        obs_long = pipeline.ingest_image(image_fixtures["purple_tshirt_long"])
        landmarks_long = processor.detect_garment_landmarks(obs_long)
        seg_res_long = processor.segmenter.segment_tensor(processor._ensure_tensor(obs_long)[0])
        params_long = estimator.estimate(landmarks_long, seg_res_long)

        # Verify physical CAD parameters differ based on pixel observations
        assert params_wide["shoulder_width"].value > params_long["shoulder_width"].value, (
            f"Wide T-shirt estimated shoulder ({params_wide['shoulder_width'].value:.3f}m) "
            f"must be larger than long T-shirt estimated shoulder ({params_long['shoulder_width'].value:.3f}m)"
        )

        assert params_long["body_length"].value > params_wide["body_length"].value, (
            f"Long T-shirt estimated length ({params_long['body_length'].value:.3f}m) "
            f"must be longer than wide T-shirt estimated length ({params_wide['body_length'].value:.3f}m)"
        )
