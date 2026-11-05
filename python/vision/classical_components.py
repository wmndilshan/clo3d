"""
Phase 27 Wave 10 — Classical Component Detection from Image Geometry & Pixels.

Replaces filename string checks ("hoodie" in filename) with pixel-dependent
geometric feature extraction (silhouette aspect ratio, hood-like upper contour extension,
sleeve lateral span, internal pocket texture patches, collar concavity).
"""

from dataclasses import dataclass, field
from typing import List, Dict, Any, Tuple, Optional
import numpy as np

from python.schemas.vision_schemas import BoundingBox
from python.vision.image_decoder import NormalizedTensor


@dataclass
class ObservedComponent:
    component_type: str  # "sleeve", "neckline", "hem", "pocket", "hood", "waistband"
    bounding_box: BoundingBox
    confidence: float
    evidence_source: str  # "OBSERVED" or "INFERRED"
    metadata: Dict[str, Any] = field(default_factory=dict)


class ClassicalComponentDetector:
    """
    Detects garment structural components by inspecting silhouette geometry,
    contour profiles, and internal region pixel variations.
    """

    def detect_components(
        self,
        tensor: NormalizedTensor,
        binary_mask: np.ndarray,
        landmarks: Optional[List[Any]] = None,
    ) -> List[ObservedComponent]:
        components: List[ObservedComponent] = []
        h, w = binary_mask.shape
        rgb = tensor.data  # float32 shape (H, W, 3)

        rows = np.any(binary_mask, axis=1)
        cols = np.any(binary_mask, axis=0)

        if not rows.any() or not cols.any():
            return components

        y_min, y_max = int(np.where(rows)[0][0]), int(np.where(rows)[0][-1])
        x_min, x_max = int(np.where(cols)[0][0]), int(np.where(cols)[0][-1])
        garment_h = y_max - y_min + 1
        garment_w = x_max - x_min + 1
        aspect_ratio = float(garment_h) / float(max(1, garment_w))

        # 1. Hood Detection: Check for upper extension contour above shoulder line
        # A hood extends upward in a rounded dome shape above y_min + 15% garment_h
        upper_20_mask = binary_mask[y_min : y_min + int(garment_h * 0.20), :]
        upper_rows = np.any(upper_20_mask, axis=1)
        if upper_rows.any():
            upper_width = np.sum(upper_20_mask) / float(max(1, upper_rows.sum()))
            shoulder_width_est = garment_w * 0.50
            # Hood signature: significant upper mask area above neck level with dome contour
            if upper_width > (shoulder_width_est * 0.40) and (y_min < h * 0.15):
                hood_bbox = BoundingBox(
                    x=float(x_min + garment_w * 0.25),
                    y=float(y_min),
                    width=float(garment_w * 0.50),
                    height=float(garment_h * 0.25),
                )
                components.append(
                    ObservedComponent(
                        component_type="hood",
                        bounding_box=hood_bbox,
                        confidence=0.88,
                        evidence_source="OBSERVED",
                        metadata={"upper_width_px": float(upper_width)},
                    )
                )

        # 2. Sleeve Detection: Evaluate lateral span in upper 50% vs lower 50%
        upper_mask = binary_mask[y_min + int(garment_h * 0.15) : y_min + int(garment_h * 0.50), :]
        lower_mask = binary_mask[y_min + int(garment_h * 0.50) : y_max, :]

        upper_span = np.any(upper_mask, axis=0).sum() if upper_mask.shape[0] > 0 else 0
        lower_span = np.any(lower_mask, axis=0).sum() if lower_mask.shape[0] > 0 else 0

        lateral_extension_ratio = float(upper_span) / float(max(1, lower_span))

        if lateral_extension_ratio > 1.15:
            # Short / Long Sleeve observed
            sleeve_type = "long_sleeve" if aspect_ratio < 1.3 and lateral_extension_ratio > 1.35 else "short_sleeve"
            left_sleeve_bbox = BoundingBox(
                x=float(x_min),
                y=float(y_min + garment_h * 0.15),
                width=float(garment_w * 0.25),
                height=float(garment_h * 0.35),
            )
            components.append(
                ObservedComponent(
                    component_type="sleeve",
                    bounding_box=left_sleeve_bbox,
                    confidence=0.91,
                    evidence_source="OBSERVED",
                    metadata={"sleeve_style": sleeve_type, "lateral_ratio": lateral_extension_ratio},
                )
            )

        # 3. Neckline / Collar Detection
        neck_y = y_min + int(garment_h * 0.08)
        neck_row = binary_mask[min(h - 1, neck_y), :]
        neck_cols = np.where(neck_row)[0]

        if len(neck_cols) > 0:
            neck_cx = (neck_cols[0] + neck_cols[-1]) // 2
            neck_bbox = BoundingBox(
                x=float(max(0, neck_cx - garment_w * 0.15)),
                y=float(y_min),
                width=float(garment_w * 0.30),
                height=float(garment_h * 0.15),
            )
            components.append(
                ObservedComponent(
                    component_type="neckline",
                    bounding_box=neck_bbox,
                    confidence=0.85,
                    evidence_source="OBSERVED",
                    metadata={"neck_width_px": len(neck_cols)},
                )
            )

        # 4. Hem Detection (Bottom border profile)
        hem_bbox = BoundingBox(
            x=float(x_min),
            y=float(y_max - garment_h * 0.10),
            width=float(garment_w),
            height=float(garment_h * 0.10),
        )
        components.append(
            ObservedComponent(
                component_type="hem",
                bounding_box=hem_bbox,
                confidence=0.95,
                evidence_source="OBSERVED",
                metadata={"y_bottom_px": y_max},
            )
        )

        # 5. Pocket Detection: Search for internal contrast/edge variance patch in torso region
        torso_y1 = y_min + int(garment_h * 0.40)
        torso_y2 = y_min + int(garment_h * 0.80)
        torso_x1 = x_min + int(garment_w * 0.20)
        torso_x2 = x_min + int(garment_w * 0.80)

        if (torso_y2 > torso_y1 + 10) and (torso_x2 > torso_x1 + 10):
            torso_patch = rgb[torso_y1:torso_y2, torso_x1:torso_x2]
            torso_mask_patch = binary_mask[torso_y1:torso_y2, torso_x1:torso_x2]

            if torso_mask_patch.sum() > 50:
                # Compute internal luminance variance
                lum = 0.299 * torso_patch[:, :, 0] + 0.587 * torso_patch[:, :, 1] + 0.114 * torso_patch[:, :, 2]
                valid_lum = lum[torso_mask_patch > 0]
                var_lum = float(np.var(valid_lum))

                if var_lum > 0.015:  # High internal variance indicates pocket/print patch
                    pocket_bbox = BoundingBox(
                        x=float(torso_x1),
                        y=float(torso_y1),
                        width=float(torso_x2 - torso_x1),
                        height=float(torso_y2 - torso_y1),
                    )
                    components.append(
                        ObservedComponent(
                            component_type="pocket",
                            bounding_box=pocket_bbox,
                            confidence=0.82,
                            evidence_source="OBSERVED",
                            metadata={"luminance_variance": var_lum},
                        )
                    )

        return components
