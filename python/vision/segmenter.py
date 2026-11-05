"""
Garment segmentation — isolates the garment region from the image.
Interface is model-agnostic; swap implementations without touching the pipeline.
"""
from abc import ABC, abstractmethod
from pathlib import Path
from typing import Optional

from python.artifacts.artifact_store import ImageArtifact
from python.schemas.vision_schemas import BoundingBox, SegmentationResult


class IGarmentSegmenter(ABC):
    @abstractmethod
    def segment(self, artifact: ImageArtifact) -> SegmentationResult:
        """Return a segmentation result for the garment in the image."""


class MockGarmentSegmenter(IGarmentSegmenter):
    """
    Deterministic mock for CI/CD and local development without GPU.
    Assumes the garment occupies the central 70% of the image.
    """

    def segment(self, artifact: ImageArtifact) -> SegmentationResult:
        w, h = artifact.width or 512, artifact.height or 512
        margin_x = w * 0.15
        margin_y = h * 0.05
        bbox = BoundingBox(
            x=margin_x,
            y=margin_y,
            width=w - 2 * margin_x,
            height=h - 2 * margin_y,
        )
        garment_pixels = int(bbox.width * bbox.height * 0.85)
        return SegmentationResult(
            mask_path=None,   # No real mask in mock
            bounding_box=bbox,
            confidence=0.91,
            image_width=w,
            image_height=h,
            garment_pixel_count=garment_pixels,
        )


class OpenCVGarmentSegmenter(IGarmentSegmenter):
    """
    Real segmentation using OpenCV GrabCut.
    Requires: pip install opencv-python
    Falls back to MockGarmentSegmenter if OpenCV is unavailable.
    """

    def segment(self, artifact: ImageArtifact) -> SegmentationResult:
        try:
            import cv2
            import numpy as np

            img = cv2.imread(artifact.path)
            if img is None:
                raise RuntimeError(f"cv2 could not load: {artifact.path}")

            h, w = img.shape[:2]
            margin = 5
            rect = (margin, margin, w - 2 * margin, h - 2 * margin)

            mask = np.zeros((h, w), np.uint8)
            bg_model = np.zeros((1, 65), np.float64)
            fg_model = np.zeros((1, 65), np.float64)
            cv2.grabCut(img, mask, rect, bg_model, fg_model, 5, cv2.GC_INIT_WITH_RECT)

            fg_mask = np.where((mask == 2) | (mask == 0), 0, 1).astype(np.uint8)
            rows = np.any(fg_mask, axis=1)
            cols = np.any(fg_mask, axis=0)
            if rows.any() and cols.any():
                y_min, y_max = np.where(rows)[0][[0, -1]]
                x_min, x_max = np.where(cols)[0][[0, -1]]
            else:
                x_min, y_min, x_max, y_max = 0, 0, w, h

            bbox = BoundingBox(x=float(x_min), y=float(y_min),
                               width=float(x_max - x_min),
                               height=float(y_max - y_min))
            garment_pixels = int(fg_mask.sum())

            return SegmentationResult(
                mask_path=None,
                bounding_box=bbox,
                confidence=0.75,
                image_width=w,
                image_height=h,
                garment_pixel_count=garment_pixels,
            )
        except ImportError:
            return MockGarmentSegmenter().segment(artifact)
