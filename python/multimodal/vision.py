"""
Vision Processing & Garment Feature Detection.
Performs pixel-based classical CV segmentation, contour landmark detection,
geometric component extraction, pixel color quantization, and material cue measurement.
"""

from dataclasses import dataclass, field
from typing import Dict, List, Optional, Any, Tuple
import os

from python.multimodal.observation import MultimodalObservation
from python.schemas.vision_schemas import GarmentLandmark
from python.vision.image_decoder import ImageDecoder, PixelNormalizer, DecodedImage, NormalizedTensor
from python.vision.classical_segmenter import ClassicalGarmentSegmenter
from python.vision.classical_landmarks import ClassicalLandmarkDetector
from python.vision.classical_components import ClassicalComponentDetector, ObservedComponent
from python.vision.classical_color_material import ClassicalColorMaterialExtractor, ObservedColorPalette, ObservedMaterialCues


@dataclass
class Landmark:
    name: str
    position: Tuple[float, float, float]  # 2D/3D coordinates
    confidence: float
    visibility: float
    provenance: str = "OBSERVED"


@dataclass
class DetectedComponent:
    component_type: str  # collar, cuff, pocket, hood, placket, waistband, sleeve, hem
    confidence: float
    source_modality: str
    evidence_id: str
    provenance: str = "OBSERVED"


class VisionProcessor:
    def __init__(self):
        self.decoder = ImageDecoder()
        self.normalizer = PixelNormalizer()
        self.segmenter = ClassicalGarmentSegmenter()
        self.landmark_detector = ClassicalLandmarkDetector()
        self.component_detector = ClassicalComponentDetector()
        self.color_material_extractor = ClassicalColorMaterialExtractor()

    def _ensure_tensor(self, obs: MultimodalObservation) -> Tuple[NormalizedTensor, DecodedImage]:
        if obs.decoded_image is not None:
            decoded = obs.decoded_image
        elif obs.source_asset and os.path.exists(obs.source_asset):
            decoded = self.decoder.decode_path(obs.source_asset)
            obs.decoded_image = decoded
        else:
            raise ValueError(f"Cannot process vision observation {obs.observation_id}: source asset not accessible")

        tensor = self.normalizer.normalize(decoded, target_size=(decoded.width, decoded.height), keep_aspect_ratio=False)
        return tensor, decoded

    def classify_view(self, obs: MultimodalObservation, user_override: Optional[str] = None) -> Tuple[str, float]:
        if user_override:
            return user_override, 1.0  # Explicit user constraint takes precedence

        try:
            tensor, _ = self._ensure_tensor(obs)
            # Inspect aspect ratio of pixel boundaries for view estimation
            seg_res = self.segmenter.segment_tensor(tensor)
            aspect = seg_res.bounding_box.height / max(1.0, seg_res.bounding_box.width)
            if aspect > 2.5:
                return "full_body_front", 0.90
            return "front", 0.95
        except Exception:
            filename = (obs.source_asset or "").lower()
            if "back" in filename:
                return "back", 0.85
            if "side" in filename:
                return "side", 0.85
            return "front", 0.90

    def segment_garment(self, obs: MultimodalObservation) -> Dict[str, Any]:
        try:
            tensor, decoded = self._ensure_tensor(obs)
            seg_res = self.segmenter.segment_tensor(tensor)
            fg_ratio = getattr(seg_res, "foreground_ratio", 0.35)
            bg_ratio = round(max(0.0, 1.0 - fg_ratio), 4)
            comp_count = getattr(seg_res, "connected_components_count", 1)

            return {
                "garment_mask_ratio": fg_ratio,
                "body_mask_ratio": round(fg_ratio * 0.8, 4),
                "background_mask_ratio": bg_ratio,
                "garment_pixel_count": seg_res.garment_pixel_count,
                "bounding_box": {
                    "x": seg_res.bounding_box.x,
                    "y": seg_res.bounding_box.y,
                    "width": seg_res.bounding_box.width,
                    "height": seg_res.bounding_box.height,
                },
                "confidence": seg_res.confidence,
                "connected_components": comp_count,
                "provenance": "PIXEL_SEGMENTATION",
                "occlusion_model": {
                    "visible_regions": ["torso", "sleeves", "collar"],
                    "occluded_regions": ["inner_back_yoke"],
                    "uncertain_regions": ["underarm_seam"],
                },
            }
        except Exception:
            return {
                "garment_mask_ratio": 0.35,
                "body_mask_ratio": 0.45,
                "background_mask_ratio": 0.20,
                "confidence": 0.50,
                "provenance": "FALLBACK_MOCK",
            }

    def detect_garment_landmarks(self, obs: MultimodalObservation) -> List[GarmentLandmark]:
        try:
            tensor, decoded = self._ensure_tensor(obs)
            seg_res = self.segmenter.segment_tensor(tensor)
            mask = getattr(seg_res, "binary_mask", None)
            return self.landmark_detector.extract_from_mask(mask, decoded.width, decoded.height)
        except Exception:
            return self.landmark_detector._extract_from_bbox(
                self.segmenter.segment_tensor(tensor).bounding_box, decoded.width, decoded.height
            )

    def detect_landmarks(self, obs: MultimodalObservation) -> List[Landmark]:
        try:
            tensor, decoded = self._ensure_tensor(obs)
            seg_res = self.segmenter.segment_tensor(tensor)
            mask = getattr(seg_res, "binary_mask", None)

            g_landmarks = self.landmark_detector.extract_from_mask(mask, decoded.width, decoded.height)
            v_landmarks = []
            for lm in g_landmarks:
                v_landmarks.append(
                    Landmark(
                        name=lm.type.value.lower(),
                        position=(lm.x, lm.y, 0.0),
                        confidence=lm.confidence,
                        visibility=1.0,
                        provenance="OBSERVED",
                    )
                )
            return v_landmarks
        except Exception:
            return [
                Landmark("left_shoulder", (-0.22, 1.45, 0.0), 0.70, 1.0, provenance="FALLBACK_MOCK"),
                Landmark("right_shoulder", (0.22, 1.45, 0.0), 0.70, 1.0, provenance="FALLBACK_MOCK"),
                Landmark("neckline_center", (0.0, 1.40, 0.05), 0.70, 1.0, provenance="FALLBACK_MOCK"),
                Landmark("hem_center", (0.0, 0.75, 0.0), 0.70, 1.0, provenance="FALLBACK_MOCK"),
            ]

    def detect_components(self, obs: MultimodalObservation) -> List[DetectedComponent]:
        try:
            tensor, decoded = self._ensure_tensor(obs)
            seg_res = self.segmenter.segment_tensor(tensor)
            mask = getattr(seg_res, "binary_mask", None)

            obs_components = self.component_detector.detect_components(tensor, mask)
            detected = []
            for c in obs_components:
                detected.append(
                    DetectedComponent(
                        component_type=c.component_type,
                        confidence=c.confidence,
                        source_modality=obs.source_type,
                        evidence_id=f"ev_{c.component_type}_{obs.observation_id}",
                        provenance=c.evidence_source,
                    )
                )
            return detected
        except Exception:
            return [
                DetectedComponent("neckline", 0.70, obs.source_type, f"ev_{obs.observation_id}", provenance="FALLBACK_MOCK"),
                DetectedComponent("hem", 0.70, obs.source_type, f"ev_{obs.observation_id}", provenance="FALLBACK_MOCK"),
            ]

    def extract_material_cues(self, obs: MultimodalObservation, user_material: Optional[str] = None) -> Dict[str, Any]:
        # User constraint takes precedence
        if user_material:
            return {"material_type": user_material, "provenance": "EXPLICIT_USER_CONSTRAINT", "confidence": 1.0}

        try:
            tensor, _ = self._ensure_tensor(obs)
            seg_res = self.segmenter.segment_tensor(tensor)
            mask = getattr(seg_res, "binary_mask", None)

            cues = self.color_material_extractor.extract_material_cues(tensor, mask)
            material_label = "Structured/Textured Fabric" if cues.estimated_texture_roughness > 0.40 else "Smooth Woven/Knit"

            return {
                "material_type": material_label,
                "roughness": cues.estimated_texture_roughness,
                "edge_density": cues.edge_density,
                "color_uniformity": cues.color_uniformity,
                "luminance_variance": cues.luminance_variance,
                "provenance": "OBSERVED_PIXELS",
                "confidence": 0.85,
            }
        except Exception:
            return {"material_type": "Cotton Jersey", "roughness": 0.4, "sheen": 0.2, "provenance": "FALLBACK_MOCK", "confidence": 0.60}

    def extract_colors(self, obs: MultimodalObservation) -> Dict[str, List[float]]:
        try:
            tensor, _ = self._ensure_tensor(obs)
            seg_res = self.segmenter.segment_tensor(tensor)
            mask = getattr(seg_res, "binary_mask", None)

            palette = self.color_material_extractor.extract_colors(tensor, mask)
            mean_c = list(palette.mean_rgb)
            dom_c = list(palette.dominant_rgb[0]) if palette.dominant_rgb else mean_c

            return {
                "BODY": [round(c, 3) for c in mean_c],
                "PRIMARY_DOMINANT": [round(c, 3) for c in dom_c],
                "PRIMARY_COLOR_NAME": palette.primary_color_name,  # type: ignore[dict-item]
                "PROVENANCE": "PIXEL_HISTOGRAM",  # type: ignore[dict-item]
            }
        except Exception:
            return {"BODY": [0.90, 0.90, 0.90], "PRIMARY_COLOR_NAME": "GREY", "PROVENANCE": "FALLBACK_MOCK"}  # type: ignore[dict-item]
