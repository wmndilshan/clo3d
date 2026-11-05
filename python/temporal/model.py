"""
Temporal Observation Model & Data Structures for Phase 26 Real-World 4D Garment Digital Twin.
Defines frame-level and sequence-level containers for video ingestion, landmark tracking, body pose, and garment observations.
"""

from dataclasses import dataclass, field
from typing import Dict, List, Any, Optional, Tuple
import hashlib
import json
import uuid
import numpy as np


@dataclass
class TemporalLandmarkTrack:
    """Tracked 2D/3D landmark over a sequence of frames with confidence decay and visibility."""
    landmark_id: str
    label: str  # e.g., 'left_shoulder', 'hem_center', 'collar_left', 'waist_right'
    frame_index: int
    point_2d: Tuple[float, float]  # normalized [0..1]
    point_3d: Optional[Tuple[float, float, float]] = None  # camera or world coordinates (meters)
    confidence: float = 1.0
    visible: bool = True
    occluded: bool = False
    tracked_feature_type: str = "seam"  # "body_joint", "seam", "hem", "sleeve_end", "collar", "wrinkle"


@dataclass
class TemporalBodyObservation:
    """Body pose, skeleton joint rotations, and root translation observed at a specific frame."""
    frame_id: int
    timestamp: float
    joint_rotations: Dict[str, List[float]] = field(default_factory=dict)
    root_translation: List[float] = field(default_factory=lambda: [0.0, 0.0, 0.0])
    body_shape_params: Dict[str, float] = field(default_factory=dict)  # height, bust, waist, hip
    pose_name: str = "T-Pose"  # e.g., "T-Pose", "walking", "sitting", "arm_raise", "turning"
    confidence: float = 1.0


@dataclass
class TemporalGarmentObservation:
    """Garment silhouette, mask, feature points, and optical flow estimated at a specific frame."""
    frame_id: int
    timestamp: float
    mask_rle: Optional[str] = None  # Run-length encoded binary mask or silhouette
    silhouette_bounding_box: Tuple[float, float, float, float] = (0.0, 0.0, 1.0, 1.0)
    landmarks: List[TemporalLandmarkTrack] = field(default_factory=list)
    optical_flow_magnitude: float = 0.0
    detected_fabric_class: Optional[str] = None
    wrinkle_field_density: float = 0.0


@dataclass
class FrameObservation:
    """Single-frame container combining camera, body, and garment observations with content hashes."""
    frame_id: int
    timestamp: float
    camera_params: Dict[str, Any] = field(default_factory=lambda: {
        "fov": 60.0,
        "position": [0.0, 1.0, 3.0],
        "rotation": [0.0, 0.0, 0.0],
        "resolution": [1920, 1080]
    })
    garment_obs: TemporalGarmentObservation = field(default_factory=lambda: TemporalGarmentObservation(0, 0.0))
    body_obs: TemporalBodyObservation = field(default_factory=lambda: TemporalBodyObservation(0, 0.0))
    content_hash: str = ""
    perceptual_hash: str = ""

    def compute_hashes(self, frame_pixels: Optional[np.ndarray] = None):
        """Compute content hash and perceptual hash for frame deduplication."""
        meta_str = f"{self.frame_id}_{self.timestamp}_{self.camera_params['position']}"
        self.content_hash = hashlib.sha256(meta_str.encode('utf-8')).hexdigest()[:16]
        
        if frame_pixels is not None:
            # Perceptual hash from coarse image average
            coarse = np.mean(frame_pixels.reshape(-1, 3), axis=0) if frame_pixels.ndim == 3 else np.mean(frame_pixels)
            self.perceptual_hash = hashlib.md5(coarse.tobytes()).hexdigest()[:16]
        else:
            self.perceptual_hash = hashlib.md5(meta_str.encode('utf-8')).hexdigest()[:16]


@dataclass
class TemporalSequence:
    """Full multi-frame video or multi-view sequence representation."""
    sequence_id: str = field(default_factory=lambda: f"seq_{str(uuid.uuid4())[:8]}")
    fps: float = 30.0
    total_frames: int = 0
    duration_seconds: float = 0.0
    frames: List[FrameObservation] = field(default_factory=list)
    sequence_hash: str = ""
    view_angle: str = "front"  # "front", "back", "side", "multi_view"
    metadata: Dict[str, Any] = field(default_factory=dict)

    def update_sequence_hash(self):
        """Compute cryptographic hash representing entire frame sequence."""
        hashes = [f.content_hash for f in self.frames]
        combined = f"{self.sequence_id}_{self.fps}_{''.join(hashes)}"
        self.sequence_hash = hashlib.sha256(combined.encode('utf-8')).hexdigest()[:16]
        self.total_frames = len(self.frames)
        self.duration_seconds = self.total_frames / self.fps if self.fps > 0 else 0.0

    def get_frame(self, frame_id: int) -> Optional[FrameObservation]:
        """Retrieve frame observation by zero-based frame index."""
        for f in self.frames:
            if f.frame_id == frame_id:
                return f
        return None
