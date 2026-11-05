"""
Garment classification — determines garment type from image + optional mask.
Interface is model-agnostic.
"""
from abc import ABC, abstractmethod
from typing import List, Dict, Any

from python.artifacts.artifact_store import ImageArtifact
from python.schemas.vision_schemas import (
    ClassificationResult,
    GarmentType,
    SegmentationResult,
)


class IGarmentClassifier(ABC):
    @abstractmethod
    def classify(
        self,
        artifact: ImageArtifact,
        segmentation: SegmentationResult,
    ) -> ClassificationResult:
        """Return garment classification for the segmented region."""



class MockGarmentClassifier(IGarmentClassifier):
    """
    Mock garment classifier supporting multi-garment classification & construction feature detection.
    """

    def classify(
        self,
        artifact: ImageArtifact,
        segmentation: SegmentationResult,
    ) -> ClassificationResult:
        bbox = segmentation.bounding_box
        aspect = bbox.height / max(bbox.width, 1)
        path_lower = (artifact.path or "").lower()
        if ("t_shirt" in path_lower or "tshirt" in path_lower):
            gtype = GarmentType.T_SHIRT
            conf = 0.95
        elif "shirt" in path_lower:
            gtype = GarmentType.SHIRT
            conf = 0.92
        elif "pants" in path_lower or "trousers" in path_lower:
            gtype = GarmentType.PANTS
            conf = 0.94
        elif "skirt" in path_lower:
            gtype = GarmentType.SKIRT
            conf = 0.91
        elif "dress" in path_lower:
            gtype = GarmentType.DRESS
            conf = 0.95
        elif "hoodie" in path_lower or "sweatshirt" in path_lower:
            gtype = GarmentType.HOODIE
            conf = 0.93
        elif aspect > 2.2:
            gtype = GarmentType.DRESS
            conf = 0.78
        elif aspect > 1.4:
            gtype = GarmentType.T_SHIRT
            conf = 0.85
        else:
            gtype = GarmentType.T_SHIRT
            conf = 0.95

        return ClassificationResult(
            garment_type=gtype,
            confidence=conf,
            candidates=[
                {"type": gtype, "confidence": conf},
                {"type": GarmentType.T_SHIRT, "confidence": max(0.05, 1.0 - conf)},
            ],
        )

    def detect_construction_features(
        self,
        artifact: ImageArtifact,
        garment_type: GarmentType,
    ) -> Dict[str, float]:
        """Detect presence of construction components (e.g. collar, buttons, pockets, hood)."""
        features = {
            "has_collar": 0.0,
            "has_buttons": 0.0,
            "has_pockets": 0.0,
            "has_hood": 0.0,
            "has_waistband": 0.0,
        }
        if garment_type in [GarmentType.SHIRT]:
            features["has_collar"] = 0.95
            features["has_buttons"] = 0.92
        elif garment_type in [GarmentType.PANTS, GarmentType.SKIRT]:
            features["has_waistband"] = 0.98
            features["has_pockets"] = 0.75
        elif garment_type == GarmentType.HOODIE:
            features["has_hood"] = 0.99
            features["has_pockets"] = 0.88
        return features
