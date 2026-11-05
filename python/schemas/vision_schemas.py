from enum import Enum
from typing import Dict, List, Optional, Any
from pydantic import BaseModel, Field, field_validator
import time


# ─── Enumerations ────────────────────────────────────────────────────────────

from python.ontology.garment_ontology import GarmentType

class MaterialCategory(str, Enum):
    COTTON    = "COTTON"
    DENIM     = "DENIM"
    SILK      = "SILK"
    WOOL      = "WOOL"
    POLYESTER = "POLYESTER"
    UNKNOWN   = "UNKNOWN"

class ParameterSource(str, Enum):
    OBSERVED      = "OBSERVED"
    AI_ESTIMATE   = "AI_ESTIMATE"
    USER_OVERRIDE = "USER_OVERRIDE"
    DEFAULT       = "DEFAULT"
    OPTIMIZED     = "OPTIMIZED"

class LandmarkType(str, Enum):
    NECK_CENTER     = "NECK_CENTER"
    LEFT_SHOULDER   = "LEFT_SHOULDER"
    RIGHT_SHOULDER  = "RIGHT_SHOULDER"
    LEFT_ARMHOLE    = "LEFT_ARMHOLE"
    RIGHT_ARMHOLE   = "RIGHT_ARMHOLE"
    LEFT_SLEEVE_END  = "LEFT_SLEEVE_END"
    RIGHT_SLEEVE_END = "RIGHT_SLEEVE_END"
    LEFT_HEM        = "LEFT_HEM"
    RIGHT_HEM       = "RIGHT_HEM"
    BODY_CENTER     = "BODY_CENTER"

class ImageQuality(str, Enum):
    EXCELLENT = "EXCELLENT"
    GOOD      = "GOOD"
    FAIR      = "FAIR"
    POOR      = "POOR"


# ─── Core Vision Primitives ───────────────────────────────────────────────────

class BoundingBox(BaseModel):
    x: float
    y: float
    width: float
    height: float

    @property
    def center_x(self) -> float: return self.x + self.width / 2
    @property
    def center_y(self) -> float: return self.y + self.height / 2


class GarmentLandmark(BaseModel):
    id: str
    type: LandmarkType
    x: float          # normalised [0, 1] relative to image width
    y: float          # normalised [0, 1] relative to image height
    confidence: float
    provenance: str = "OBSERVED"


class SegmentationResult(BaseModel):
    mask_path: Optional[str] = None         # path to saved mask image (PNG)
    bounding_box: BoundingBox
    confidence: float
    image_width: int
    image_height: int
    garment_pixel_count: int = 0
    binary_mask: Optional[Any] = None
    foreground_ratio: float = 0.35
    connected_components_count: int = 1


class ClassificationResult(BaseModel):
    garment_type: GarmentType
    confidence: float
    candidates: List[Dict[str, Any]] = Field(default_factory=list)


class ImageQualityReport(BaseModel):
    quality: ImageQuality
    resolution_ok: bool
    blur_score: float       # 0 = very blurry, 1 = sharp
    contrast_score: float   # 0 = flat, 1 = high contrast
    occlusion_estimate: float  # 0 = fully visible, 1 = mostly hidden
    warnings: List[str] = Field(default_factory=list)


# ─── Parameter Estimation ─────────────────────────────────────────────────────

class ScaleReference(BaseModel):
    """Optional user-provided physical scale anchor."""
    type: str  # "ruler", "person_height", "known_measurement"
    value_meters: float
    confidence: float = 1.0


class EstimatedParameter(BaseModel):
    value: float
    unit: str = "m"
    confidence: float
    source: ParameterSource = ParameterSource.AI_ESTIMATE


class MaterialEstimate(BaseModel):
    category: MaterialCategory
    confidence: float
    simulation_preset: str  # maps to Phase 3 FabricMaterial preset name


# ─── Garment Specification V2 ──────────────────────────────────────────────────

class GarmentSpecification(BaseModel):
    """
    The bridge between AI perception and deterministic pattern generators.
    Upgraded for Phase 5 to support multiple garment families, components, and multi-view observations.
    """
    garment_type: GarmentType
    type_confidence: float
    garment_family: Optional[str] = None

    parameters: Dict[str, EstimatedParameter] = Field(default_factory=dict)
    material: MaterialEstimate

    landmarks: List[GarmentLandmark] = Field(default_factory=list)
    segmentation: Optional[SegmentationResult] = None

    # Phase 5 Additions
    components: Dict[str, Any] = Field(default_factory=dict)
    construction_graph: Optional[Dict[str, Any]] = None
    multiview_observations: Dict[str, Any] = Field(default_factory=dict)
    provenance: Dict[str, Any] = Field(default_factory=dict)

    source_artifact_id: str = ""
    model_name: str = "mock_v2"
    model_version: str = "2.0.0"
    pipeline_version: str = "5.0.0"
    created_at: float = Field(default_factory=time.time)

    warnings: List[str] = Field(default_factory=list)

    def get_parameter(self, name: str, default_m: float) -> float:
        if name in self.parameters:
            return self.parameters[name].value
        return default_m

    def has_low_confidence_params(self, threshold: float = 0.5) -> List[str]:
        return [k for k, v in self.parameters.items() if v.confidence < threshold]


# ─── Reconstruction Quality ───────────────────────────────────────────────────

class ReconstructionQuality(BaseModel):
    silhouette_iou: float     # [0, 1]; intersection over union
    landmark_error: float     # normalised mean landmark distance
    parameter_confidence: float   # mean confidence across parameters
    overall_score: float      # weighted composite
    iteration: int = 0
    warnings: List[str] = Field(default_factory=list)

    @classmethod
    def compute(cls, silhouette_iou: float, landmark_error: float,
                param_confidence: float, iteration: int = 0) -> "ReconstructionQuality":
        overall = 0.5 * silhouette_iou + 0.3 * (1.0 - landmark_error) + 0.2 * param_confidence
        return cls(
            silhouette_iou=silhouette_iou,
            landmark_error=landmark_error,
            parameter_confidence=param_confidence,
            overall_score=overall,
            iteration=iteration,
        )
