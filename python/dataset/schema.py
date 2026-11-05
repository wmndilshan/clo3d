"""
Real-World Garment Dataset Schemas.
Provides schemas for real garment samples, observations, camera uncertainty,
landmarks, visible seams, and license metadata.
"""
import hashlib
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Any, Tuple


@dataclass
class CameraMetadata:
    camera_id: str = "camera_default"
    focal_length_mm: float = 50.0
    sensor_size_mm: Tuple[float, float] = (36.0, 24.0)
    is_estimated: bool = True
    uncertainty_deg: float = 2.5


@dataclass
class RealGarmentObservation:
    silhouette_mask_path: Optional[str] = None
    garment_landmarks: Dict[str, Tuple[float, float]] = field(default_factory=dict)
    body_landmarks: Dict[str, Tuple[float, float]] = field(default_factory=dict)
    visible_seams: List[str] = field(default_factory=list)
    occlusion_flags: Dict[str, str] = field(default_factory=dict)
    confidence: float = 0.95


@dataclass
class RealGarmentSample:
    sample_id: str
    image_paths: List[str]
    garment_type: str
    garment_family: str
    camera_metadata: CameraMetadata = field(default_factory=CameraMetadata)
    body_metadata: Dict[str, Any] = field(default_factory=dict)
    observation: RealGarmentObservation = field(default_factory=RealGarmentObservation)
    source_type: str = "REAL_ANNOTATED"
    license_metadata: Dict[str, str] = field(default_factory=lambda: {
        "license": "CC-BY-4.0",
        "attribution": "Real-World Garment Corpus v1.0"
    })
    image_hash: str = ""

    def __post_init__(self):
        if not self.image_hash and self.image_paths:
            hasher = hashlib.sha256()
            for path in self.image_paths:
                hasher.update(path.encode('utf-8'))
            self.image_hash = hasher.hexdigest()
