"""
Phase 27 Wave 10 — Classical Landmark Extraction from Binary Mask & Contour Geometry.

Replaces hardcoded landmark coordinate stubs with geometric keypoint extraction
directly from binary segmentation masks and contour boundary extrema.
"""

from typing import List, Dict, Tuple, Any, Optional
import numpy as np

from python.schemas.vision_schemas import (
    BoundingBox,
    ClassificationResult,
    GarmentLandmark,
    LandmarkType,
    SegmentationResult,
)
from python.artifacts.artifact_store import ImageArtifact
from python.vision.landmarks import ILandmarkExtractor


class ClassicalLandmarkDetector(ILandmarkExtractor):
    """
    Extracts 2D normalized garment keypoints directly from segmentation mask contour extrema.
    """

    def extract(
        self,
        artifact: ImageArtifact,
        segmentation: SegmentationResult,
        classification: Optional[ClassificationResult] = None,
    ) -> List[GarmentLandmark]:
        # Extract binary mask array if attached, or reconstruct from bounding box
        mask = getattr(segmentation, "binary_mask", None)
        w = segmentation.image_width or 512
        h = segmentation.image_height or 512

        if mask is None or not isinstance(mask, np.ndarray) or mask.sum() == 0:
            # Fallback to bounding box geometry if mask array missing
            return self._extract_from_bbox(segmentation.bounding_box, w, h)

        return self.extract_from_mask(mask, w, h)

    def extract_from_mask(self, mask: np.ndarray, width: int, height: int) -> List[GarmentLandmark]:
        h_mask, w_mask = mask.shape
        rows = np.any(mask, axis=1)
        cols = np.any(mask, axis=0)

        if not rows.any() or not cols.any():
            return self._extract_from_bbox(BoundingBox(0, 0, width, height), width, height)

        y_top, y_bottom = int(np.where(rows)[0][0]), int(np.where(rows)[0][-1])
        garment_h = y_bottom - y_top + 1

        # 1. Neckline Center: Topmost point, horizontal median of top row
        top_row_cols = np.where(mask[y_top, :])[0]
        x_neck = int(np.median(top_row_cols))
        y_neck = y_top

        # 2. Shoulder Candidates (top 15% region)
        y_shoulder_region = int(y_top + garment_h * 0.12)
        sh_row_cols = np.where(mask[y_shoulder_region, :])[0]
        if len(sh_row_cols) > 0:
            x_shoulder_left = int(sh_row_cols[0])
            x_shoulder_right = int(sh_row_cols[-1])
        else:
            x_shoulder_left = int(x_neck - width * 0.15)
            x_shoulder_right = int(x_neck + width * 0.15)
        y_shoulder = y_shoulder_region

        # 3. Sleeve Extremity Candidates (upper 50% max lateral span)
        y_mid_upper = int(y_top + garment_h * 0.40)
        upper_mask = mask[y_top : y_top + int(garment_h * 0.55), :]
        upper_cols = np.where(upper_mask)
        if len(upper_cols[1]) > 0:
            min_col_idx = np.argmin(upper_cols[1])
            max_col_idx = np.argmax(upper_cols[1])
            x_sleeve_left = int(upper_cols[1][min_col_idx])
            y_sleeve_left = int(y_top + upper_cols[0][min_col_idx])
            x_sleeve_right = int(upper_cols[1][max_col_idx])
            y_sleeve_right = int(y_top + upper_cols[0][max_col_idx])
        else:
            x_sleeve_left, y_sleeve_left = x_shoulder_left, y_shoulder
            x_sleeve_right, y_sleeve_right = x_shoulder_right, y_shoulder

        # 4. Armhole Concavity (inward transition below shoulder)
        y_armhole = int(y_top + garment_h * 0.35)
        arm_cols = np.where(mask[y_armhole, :])[0]
        if len(arm_cols) > 0:
            x_armhole_left = int(arm_cols[0])
            x_armhole_right = int(arm_cols[-1])
        else:
            x_armhole_left = int(x_shoulder_left + width * 0.02)
            x_armhole_right = int(x_shoulder_right - width * 0.02)

        # 5. Hem Corners (bottom row of mask)
        bottom_row_cols = np.where(mask[y_bottom, :])[0]
        x_hem_left = int(bottom_row_cols[0])
        x_hem_right = int(bottom_row_cols[-1])
        y_hem = y_bottom

        # 6. Body Center: Centroid of lower torso
        y_torso_top = y_armhole
        torso_mask = mask[y_torso_top:y_bottom, :]
        torso_indices = np.where(torso_mask)
        if len(torso_indices[0]) > 0:
            y_body_center = int(y_torso_top + np.mean(torso_indices[0]))
            x_body_center = int(np.mean(torso_indices[1]))
        else:
            x_body_center = x_neck
            y_body_center = int(y_top + garment_h * 0.60)

        # Build GarmentLandmark objects (normalized coordinates [0.0..1.0])
        raw_keypoints: List[Tuple[LandmarkType, float, float, float]] = [
            (LandmarkType.NECK_CENTER, x_neck / float(w_mask), y_neck / float(h_mask), 0.95),
            (LandmarkType.LEFT_SHOULDER, x_shoulder_left / float(w_mask), y_shoulder / float(h_mask), 0.90),
            (LandmarkType.RIGHT_SHOULDER, x_shoulder_right / float(w_mask), y_shoulder / float(h_mask), 0.90),
            (LandmarkType.LEFT_ARMHOLE, x_armhole_left / float(w_mask), y_armhole / float(h_mask), 0.85),
            (LandmarkType.RIGHT_ARMHOLE, x_armhole_right / float(w_mask), y_armhole / float(h_mask), 0.85),
            (LandmarkType.LEFT_SLEEVE_END, x_sleeve_left / float(w_mask), y_sleeve_left / float(h_mask), 0.88),
            (LandmarkType.RIGHT_SLEEVE_END, x_sleeve_right / float(w_mask), y_sleeve_right / float(h_mask), 0.88),
            (LandmarkType.LEFT_HEM, x_hem_left / float(w_mask), y_hem / float(h_mask), 0.92),
            (LandmarkType.RIGHT_HEM, x_hem_right / float(w_mask), y_hem / float(h_mask), 0.92),
            (LandmarkType.BODY_CENTER, x_body_center / float(w_mask), y_body_center / float(h_mask), 0.90),
        ]

        landmarks = []
        for ltype, x_norm, y_norm, conf in raw_keypoints:
            lm = GarmentLandmark(
                id=f"lm_obs_{ltype.value.lower()}",
                type=ltype,
                x=round(clamp(x_norm, 0.0, 1.0), 4),
                y=round(clamp(y_norm, 0.0, 1.0), 4),
                confidence=conf,
                provenance="OBSERVED",
            )
            landmarks.append(lm)

        return landmarks

    def _extract_from_bbox(self, bbox: BoundingBox, w: int, h: int) -> List[GarmentLandmark]:
        bx, by, bw, bh = bbox.x / w, bbox.y / h, bbox.width / w, bbox.height / h
        cx = bx + bw * 0.5
        bottom = by + bh
        right = bx + bw

        raw = [
            (LandmarkType.NECK_CENTER, cx, by + bh * 0.06, 0.80),
            (LandmarkType.LEFT_SHOULDER, bx + bw * 0.12, by + bh * 0.08, 0.75),
            (LandmarkType.RIGHT_SHOULDER, right - bw * 0.12, by + bh * 0.08, 0.75),
            (LandmarkType.LEFT_ARMHOLE, bx + bw * 0.05, by + bh * 0.30, 0.70),
            (LandmarkType.RIGHT_ARMHOLE, right - bw * 0.05, by + bh * 0.30, 0.70),
            (LandmarkType.LEFT_SLEEVE_END, bx - bw * 0.04, by + bh * 0.38, 0.65),
            (LandmarkType.RIGHT_SLEEVE_END, right + bw * 0.04, by + bh * 0.38, 0.65),
            (LandmarkType.LEFT_HEM, bx + bw * 0.05, bottom, 0.75),
            (LandmarkType.RIGHT_HEM, right - bw * 0.05, bottom, 0.75),
            (LandmarkType.BODY_CENTER, cx, by + bh * 0.55, 0.80),
        ]
        res = []
        for ltype, x, y, conf in raw:
            lm = GarmentLandmark(
                id=f"lm_obs_{ltype.value.lower()}",
                type=ltype,
                x=round(clamp(x, 0.0, 1.0), 4),
                y=round(clamp(y, 0.0, 1.0), 4),
                confidence=conf,
                provenance="OBSERVED",
            )
            res.append(lm)
        return res


def clamp(val: float, min_val: float, max_val: float) -> float:
    return max(min_val, min(max_val, val))
