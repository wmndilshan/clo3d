"""
Landmark extraction — detects semantic garment keypoints.
All landmark coordinates are normalised [0, 1] relative to image dimensions.
"""
from abc import ABC, abstractmethod
from typing import List
import uuid

from python.artifacts.artifact_store import ImageArtifact
from python.schemas.vision_schemas import (
    BoundingBox,
    ClassificationResult,
    GarmentLandmark,
    GarmentType,
    LandmarkType,
    SegmentationResult,
)


class ILandmarkExtractor(ABC):
    @abstractmethod
    def extract(
        self,
        artifact: ImageArtifact,
        segmentation: SegmentationResult,
        classification: ClassificationResult,
    ) -> List[GarmentLandmark]:
        """Return normalised garment landmarks."""


class MockLandmarkExtractor(ILandmarkExtractor):
    """
    Derives plausible T-shirt landmarks geometrically from the bounding box.
    Deterministic — same artifact always produces same landmarks.
    """

    def extract(
        self,
        artifact: ImageArtifact,
        segmentation: SegmentationResult,
        classification: ClassificationResult,
    ) -> List[GarmentLandmark]:
        bbox = segmentation.bounding_box
        iw = segmentation.image_width or 1
        ih = segmentation.image_height or 1

        # Normalise bounding box corners
        bx  = bbox.x / iw
        by  = bbox.y / ih
        bw  = bbox.width / iw
        bh  = bbox.height / ih

        cx = bx + bw * 0.5   # horizontal centre
        right = bx + bw
        bottom = by + bh

        # Anatomically-derived relative positions for T-shirts
        landmarks: list[tuple[LandmarkType, float, float, float]] = [
            (LandmarkType.NECK_CENTER,     cx,                by + bh * 0.06, 0.92),
            (LandmarkType.LEFT_SHOULDER,   bx + bw * 0.12,   by + bh * 0.08, 0.88),
            (LandmarkType.RIGHT_SHOULDER,  right - bw * 0.12, by + bh * 0.08, 0.88),
            (LandmarkType.LEFT_ARMHOLE,    bx + bw * 0.05,   by + bh * 0.30, 0.82),
            (LandmarkType.RIGHT_ARMHOLE,   right - bw * 0.05, by + bh * 0.30, 0.82),
            (LandmarkType.LEFT_SLEEVE_END, bx - bw * 0.06,   by + bh * 0.38, 0.65),
            (LandmarkType.RIGHT_SLEEVE_END,right + bw * 0.06, by + bh * 0.38, 0.65),
            (LandmarkType.LEFT_HEM,        bx + bw * 0.05,   bottom,          0.87),
            (LandmarkType.RIGHT_HEM,       right - bw * 0.05, bottom,          0.87),
            (LandmarkType.BODY_CENTER,     cx,                by + bh * 0.55, 0.90),
        ]

        return [
            GarmentLandmark(
                id=f"lm_{ltype.value.lower()}",
                type=ltype,
                x=round(x, 4),
                y=round(y, 4),
                confidence=conf,
            )
            for ltype, x, y, conf in landmarks
        ]
