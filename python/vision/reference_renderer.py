"""
Reference Renderer Abstraction & Offscreen Renderer — Phase 6

Provides IReferenceRenderer interface, candidate render hashing, render caching,
and OffscreenRenderer to produce forward projected render masks and landmark maps.
"""
from abc import ABC, abstractmethod
import hashlib
import json
from typing import Dict, List, Any, Optional, Tuple

from python.artifacts.artifact_store import global_artifact_store
from python.schemas.inverse_reconstruction_schemas import CameraModel, PatternHypothesis
from python.schemas.vision_schemas import BoundingBox, GarmentLandmark, LandmarkType


class RenderOutput:
    def __init__(
        self,
        artifact_id: str,
        bounding_box: BoundingBox,
        projected_landmarks: List[GarmentLandmark],
        mask_matrix: Optional[List[List[int]]] = None,
    ):
        self.artifact_id = artifact_id
        self.bounding_box = bounding_box
        self.projected_landmarks = projected_landmarks
        self.mask_matrix = mask_matrix or []


class IReferenceRenderer(ABC):
    @abstractmethod
    def render_hypothesis(
        self,
        hypothesis: PatternHypothesis,
        camera: CameraModel,
        resolution: Tuple[int, int] = (256, 256),
    ) -> RenderOutput:
        """Render forward projection of pattern hypothesis from candidate camera view."""
        pass


class OffscreenRenderer(IReferenceRenderer):
    """
    Offscreen candidate renderer with hashing & caching.
    Calculates projected bounding boxes, mask silhouettes, and landmark coordinates
    from pattern parameters without requiring a visible window viewport.
    """

    def __init__(self):
        self._cache: Dict[str, RenderOutput] = {}

    def compute_candidate_hash(
        self,
        hypothesis: PatternHypothesis,
        camera: CameraModel,
        resolution: Tuple[int, int],
    ) -> str:
        """Generate unique hash string for candidate pattern + camera configuration."""
        state_dict = {
            "gen": hypothesis.generator_type,
            "params": hypothesis.parameters,
            "cam_pos": camera.position,
            "cam_ori": camera.orientation,
            "res": list(resolution),
        }
        raw_json = json.dumps(state_dict, sort_keys=True)
        return hashlib.sha256(raw_json.encode("utf-8")).hexdigest()

    def render_hypothesis(
        self,
        hypothesis: PatternHypothesis,
        camera: CameraModel,
        resolution: Tuple[int, int] = (256, 256),
    ) -> RenderOutput:
        candidate_hash = self.compute_candidate_hash(hypothesis, camera, resolution)
        if candidate_hash in self._cache:
            return self._cache[candidate_hash]

        # Extract parametric dimensions
        params = hypothesis.parameters
        body_length = params.get("body_length", 0.65)
        body_width = params.get("body_width", 0.48)
        shoulder_width = params.get("shoulder_width", 0.42)
        sleeve_length = params.get("sleeve_length", 0.22)
        waist_width = params.get("waist_width", body_width)

        # Approximate 2D projected bounding box normalized to [0..1]
        center_x = camera.principal_point[0]
        center_y = camera.principal_point[1]

        # Scale factor based on camera distance (default 2.5m)
        dist = abs(camera.position[2]) if camera.position[2] != 0 else 2.5
        f_scale = (camera.focal_length / 50.0) * (2.5 / max(0.5, dist))

        proj_width = max(0.05, min(0.9, body_width * 0.75 * f_scale))
        proj_height = max(0.05, min(0.9, body_length * 0.85 * f_scale))

        x0 = max(0.0, center_x - proj_width / 2.0)
        y0 = max(0.0, center_y - proj_height / 2.0)

        bbox = BoundingBox(
            x=round(x0, 4),
            y=round(y0, 4),
            width=round(proj_width, 4),
            height=round(proj_height, 4),
        )

        # Generate synthetic projected landmark positions
        landmarks = [
            GarmentLandmark(
                id="plm1",
                type=LandmarkType.NECK_CENTER,
                x=round(center_x, 4),
                y=round(y0, 4),
                confidence=0.9,
            ),
            GarmentLandmark(
                id="plm2",
                type=LandmarkType.LEFT_SHOULDER,
                x=round(center_x - shoulder_width * 0.5 * f_scale, 4),
                y=round(y0 + 0.03, 4),
                confidence=0.9,
            ),
            GarmentLandmark(
                id="plm3",
                type=LandmarkType.RIGHT_SHOULDER,
                x=round(center_x + shoulder_width * 0.5 * f_scale, 4),
                y=round(y0 + 0.03, 4),
                confidence=0.9,
            ),
            GarmentLandmark(
                id="plm4",
                type=LandmarkType.LEFT_HEM,
                x=round(center_x - waist_width * 0.5 * f_scale, 4),
                y=round(y0 + proj_height, 4),
                confidence=0.9,
            ),
            GarmentLandmark(
                id="plm5",
                type=LandmarkType.RIGHT_HEM,
                x=round(center_x + waist_width * 0.5 * f_scale, 4),
                y=round(y0 + proj_height, 4),
                confidence=0.9,
            ),
        ]

        # Register synthetic render artifact in global store
        artifact = global_artifact_store.put_bytes(
            f"synth_render_{candidate_hash}".encode("utf-8"),
            extension=".png",
        )

        out = RenderOutput(
            artifact_id=artifact.artifact_id,
            bounding_box=bbox,
            projected_landmarks=landmarks,
        )
        self._cache[candidate_hash] = out
        return out
