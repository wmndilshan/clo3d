"""
Phase 27 Wave 10 — Mandatory Adversarial Pixel Tests.

Validates that vision processing decisions depend genuinely on image pixels,
not misleading filenames or hardcoded assumptions.
"""

import os
import io
import pytest
from PIL import Image, ImageDraw

from python.multimodal.observation import ImageIngestionPipeline, MultimodalObservation
from python.multimodal.vision import VisionProcessor
from python.vision.image_decoder import ImageDecoder, PixelNormalizer
from python.vision.classical_segmenter import ClassicalGarmentSegmenter
from python.vision.classical_landmarks import ClassicalLandmarkDetector
from python.vision.classical_components import ClassicalComponentDetector
from python.vision.classical_color_material import ClassicalColorMaterialExtractor
from python.tests.fixtures.generate_test_fixtures import generate_all_fixtures, FIXTURES_DIR


@pytest.fixture(scope="module")
def image_fixtures():
    return generate_all_fixtures()


class TestWave10AdversarialPixels:

    def test_misleading_filename_color_extraction(self, tmp_path):
        """
        Adversarial test: Name a file 'blue_shirt.png' but draw bright RED pixels in it.
        System MUST detect RED, NOT blue!
        """
        misleading_path = str(tmp_path / "blue_shirt.png")

        # Create RED image with filename 'blue_shirt.png'
        img = Image.new("RGB", (256, 256), (255, 255, 255))
        draw = ImageDraw.Draw(img)
        draw.rectangle([50, 50, 206, 206], fill=(240, 20, 20))  # Bright red garment
        img.save(misleading_path)

        pipeline = ImageIngestionPipeline()
        obs = pipeline.ingest_image(misleading_path)

        processor = VisionProcessor()
        colors = processor.extract_colors(obs)

        # Assert pixel-dependent color extraction succeeds
        assert colors["PRIMARY_COLOR_NAME"] == "RED", f"Expected RED color extraction, got {colors['PRIMARY_COLOR_NAME']}"
        assert colors["BODY"][0] > 0.70, f"Red channel should be high, got {colors['BODY']}"
        assert colors["BODY"][2] < 0.30, f"Blue channel should be low, got {colors['BODY']}"

    def test_misleading_filename_hood_detection(self, tmp_path):
        """
        Adversarial test 1: Name a file 'hoodie.png' but draw a plain T-shirt (no hood).
        Component detector MUST NOT report a hood!

        Adversarial test 2: Name a file 'tshirt.png' but draw a hoodie silhouette (with upper hood extension).
        Component detector MUST detect a hood!
        """
        # Case A: Plain T-shirt named hoodie.png
        tshirt_named_hoodie = str(tmp_path / "hoodie.png")
        img_a = Image.new("RGB", (256, 256), (255, 255, 255))
        draw_a = ImageDraw.Draw(img_a)
        draw_a.rectangle([60, 100, 196, 230], fill=(50, 50, 50))  # Torso only, no hood
        img_a.save(tshirt_named_hoodie)

        pipeline = ImageIngestionPipeline()
        obs_a = pipeline.ingest_image(tshirt_named_hoodie)
        processor = VisionProcessor()

        components_a = processor.detect_components(obs_a)
        has_hood_a = any(c.component_type == "hood" for c in components_a)
        assert not has_hood_a, "File named 'hoodie.png' with T-shirt pixels must NOT have a hood detected"

        # Case B: Hoodie silhouette named tshirt.png
        hoodie_named_tshirt = str(tmp_path / "tshirt.png")
        img_b = Image.new("RGB", (256, 256), (255, 255, 255))
        draw_b = ImageDraw.Draw(img_b)
        draw_b.ellipse([90, 10, 166, 90], fill=(50, 50, 50))  # Upper hood extension
        draw_b.rectangle([60, 90, 196, 230], fill=(50, 50, 50))  # Torso
        img_b.save(hoodie_named_tshirt)

        obs_b = pipeline.ingest_image(hoodie_named_tshirt)
        components_b = processor.detect_components(obs_b)
        has_hood_b = any(c.component_type == "hood" for c in components_b)
        assert has_hood_b, "File named 'tshirt.png' with hoodie pixels MUST have a hood detected"

    def test_dimensions_drive_different_landmark_coordinates(self, image_fixtures):
        """
        Adversarial test: Wide T-shirt vs Narrow/Long T-shirt.
        Landmark coordinates must genuinely change based on pixel boundaries.
        """
        pipeline = ImageIngestionPipeline()
        processor = VisionProcessor()

        obs_wide = pipeline.ingest_image(image_fixtures["yellow_tshirt_wide"])
        obs_long = pipeline.ingest_image(image_fixtures["purple_tshirt_long"])

        lm_wide = {lm.name: lm for lm in processor.detect_landmarks(obs_wide)}
        lm_long = {lm.name: lm for lm in processor.detect_landmarks(obs_long)}

        # Verify X shoulder span for wide vs long T-shirt
        wide_span = abs(lm_wide["right_shoulder"].position[0] - lm_wide["left_shoulder"].position[0])
        long_span = abs(lm_long["right_shoulder"].position[0] - lm_long["left_shoulder"].position[0])

        assert wide_span > long_span + 0.10, f"Wide T-shirt shoulder span ({wide_span:.3f}) must be significantly larger than long T-shirt ({long_span:.3f})"

        # Verify Y hem position for long T-shirt
        y_hem_long = lm_long["right_hem"].position[1]
        y_hem_wide = lm_wide["right_hem"].position[1]
        assert y_hem_long > y_hem_wide, f"Long T-shirt hem Y ({y_hem_long:.3f}) must extend lower than wide T-shirt hem Y ({y_hem_wide:.3f})"

    def test_file_byte_hashing_not_path_hashing(self, tmp_path):
        """
        Verify content_hash is computed over actual file bytes, NOT file path strings.
        Two files at different paths with identical bytes MUST produce identical hashes.
        Two files at different paths with different bytes MUST produce different hashes.
        """
        path1 = str(tmp_path / "file1.png")
        path2 = str(tmp_path / "subdir" / "file2.png")
        path3 = str(tmp_path / "file3.png")

        os.makedirs(os.path.dirname(path2), exist_ok=True)

        bio1 = io.BytesIO()
        Image.new("RGB", (16, 16), (255, 0, 0)).save(bio1, format="PNG")
        data_same = bio1.getvalue()

        bio2 = io.BytesIO()
        Image.new("RGB", (32, 32), (0, 255, 0)).save(bio2, format="PNG")
        data_diff = bio2.getvalue()

        with open(path1, "wb") as f:
            f.write(data_same)
        with open(path2, "wb") as f:
            f.write(data_same)
        with open(path3, "wb") as f:
            f.write(data_diff)

        decoder = ImageDecoder()
        d1 = decoder.decode_path(path1)
        d2 = decoder.decode_path(path2)
        d3 = decoder.decode_path(path3)

        assert d1.content_hash == d2.content_hash, "Identical file bytes at different paths must yield identical content hashes"
        assert d1.content_hash != d3.content_hash, "Different file bytes must yield different content hashes"
