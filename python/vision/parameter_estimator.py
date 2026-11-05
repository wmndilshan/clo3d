"""
Parameter estimation — converts normalised landmark positions into physical
GarmentParameters (metres) with per-parameter confidence values.

All outputs are tagged with ParameterSource.AI_ESTIMATE.
User overrides can later change source to USER_OVERRIDE at confidence=1.0.
"""
from typing import Dict, List, Optional

from python.schemas.vision_schemas import (
    EstimatedParameter,
    GarmentLandmark,
    LandmarkType,
    MaterialCategory,
    MaterialEstimate,
    ParameterSource,
    ScaleReference,
    SegmentationResult,
)

# Default T-shirt physical proportions used when landmarks are missing
_TSHIRT_DEFAULTS_M: Dict[str, float] = {
    "body_width":     0.52,
    "body_length":    0.70,
    "shoulder_width": 0.44,
    "neck_width":     0.18,
    "neck_depth":     0.08,
    "sleeve_length":  0.25,
    "sleeve_width":   0.20,
}

# Typical garment height in metres (approx human torso)
_REFERENCE_HEIGHT_M = 0.70


class GarmentParameterEstimator:
    """
    Converts landmark positions + optional scale reference into a dictionary
    of EstimatedParameter values ready for GarmentSpecification.

    Design principle: normalised pixel ratios → physical metres.
    Scale calibration is applied when a ScaleReference is provided;
    otherwise falls back to default proportional estimates.
    """

    def estimate(
        self,
        landmarks: List[GarmentLandmark],
        segmentation: SegmentationResult,
        scale_ref: Optional[ScaleReference] = None,
    ) -> Dict[str, EstimatedParameter]:

        lm: Dict[LandmarkType, GarmentLandmark] = {lm.type: lm for lm in landmarks}

        # Bounding box normalised dimensions
        bbox = segmentation.bounding_box
        iw = max(segmentation.image_width, 1)
        ih = max(segmentation.image_height, 1)
        bbox_h_norm = bbox.height / ih
        bbox_w_norm = bbox.width  / iw

        # Physical scale factor (metres per normalised unit)
        if scale_ref is not None:
            # If user says garment height is N cm, calibrate
            scale_m_per_norm = scale_ref.value_meters / max(bbox_h_norm, 0.01)
            scale_confidence_boost = 0.15 * scale_ref.confidence
        else:
            scale_m_per_norm = _REFERENCE_HEIGHT_M / max(bbox_h_norm, 0.01)
            scale_confidence_boost = 0.0

        def _lm_dist_h(a_type: LandmarkType, b_type: LandmarkType) -> Optional[float]:
            if a_type in lm and b_type in lm:
                return abs(lm[a_type].y - lm[b_type].y)
            return None

        def _lm_dist_w(a_type: LandmarkType, b_type: LandmarkType) -> Optional[float]:
            if a_type in lm and b_type in lm:
                return abs(lm[a_type].x - lm[b_type].x)
            return None

        def _lm_conf(a_type: LandmarkType, b_type: LandmarkType) -> float:
            ca = lm[a_type].confidence if a_type in lm else 0.0
            cb = lm[b_type].confidence if b_type in lm else 0.0
            return min(ca, cb)

        params: Dict[str, EstimatedParameter] = {}

        # ── body_length ───────────────────────────────────────────────────────
        bl_norm = _lm_dist_h(LandmarkType.NECK_CENTER, LandmarkType.LEFT_HEM)
        if bl_norm is not None:
            bl_conf = _lm_conf(LandmarkType.NECK_CENTER, LandmarkType.LEFT_HEM) + scale_confidence_boost
            params["body_length"] = EstimatedParameter(
                value=round(bl_norm * scale_m_per_norm, 3),
                confidence=min(bl_conf, 0.99),
                source=ParameterSource.AI_ESTIMATE,
            )
        else:
            params["body_length"] = EstimatedParameter(
                value=_TSHIRT_DEFAULTS_M["body_length"],
                confidence=0.40,
                source=ParameterSource.DEFAULT,
            )

        # ── body_width ─────────────────────────────────────────────────────────
        bw_norm = _lm_dist_w(LandmarkType.LEFT_HEM, LandmarkType.RIGHT_HEM)
        if bw_norm is not None:
            bw_conf = _lm_conf(LandmarkType.LEFT_HEM, LandmarkType.RIGHT_HEM) + scale_confidence_boost
            params["body_width"] = EstimatedParameter(
                value=round(bw_norm * scale_m_per_norm, 3),
                confidence=min(bw_conf, 0.99),
                source=ParameterSource.AI_ESTIMATE,
            )
        else:
            params["body_width"] = EstimatedParameter(
                value=_TSHIRT_DEFAULTS_M["body_width"],
                confidence=0.40,
                source=ParameterSource.DEFAULT,
            )

        # ── shoulder_width ─────────────────────────────────────────────────────
        sw_norm = _lm_dist_w(LandmarkType.LEFT_SHOULDER, LandmarkType.RIGHT_SHOULDER)
        if sw_norm is not None:
            sw_conf = _lm_conf(LandmarkType.LEFT_SHOULDER, LandmarkType.RIGHT_SHOULDER) + scale_confidence_boost
            params["shoulder_width"] = EstimatedParameter(
                value=round(sw_norm * scale_m_per_norm, 3),
                confidence=min(sw_conf, 0.99),
                source=ParameterSource.AI_ESTIMATE,
            )
        else:
            params["shoulder_width"] = EstimatedParameter(
                value=_TSHIRT_DEFAULTS_M["shoulder_width"],
                confidence=0.38,
                source=ParameterSource.DEFAULT,
            )

        # ── sleeve_length ──────────────────────────────────────────────────────
        # Sleeve runs horizontally from shoulder → sleeve end; use x-distance
        sl_norm_left  = _lm_dist_w(LandmarkType.LEFT_SHOULDER,  LandmarkType.LEFT_SLEEVE_END)
        sl_norm_right = _lm_dist_w(LandmarkType.RIGHT_SHOULDER, LandmarkType.RIGHT_SLEEVE_END)
        sl_conf_raw   = max(
            _lm_conf(LandmarkType.LEFT_SHOULDER,  LandmarkType.LEFT_SLEEVE_END),
            _lm_conf(LandmarkType.RIGHT_SHOULDER, LandmarkType.RIGHT_SLEEVE_END),
        )
        if sl_norm_left is not None or sl_norm_right is not None:
            sl_norm = (
                sl_norm_left if sl_norm_left is not None else sl_norm_right
            ) if sl_norm_right is None else (
                sl_norm_right if sl_norm_left is None else
                (sl_norm_left + sl_norm_right) / 2.0
            )
            params["sleeve_length"] = EstimatedParameter(
                value=round(sl_norm * scale_m_per_norm, 3),
                confidence=min(sl_conf_raw + scale_confidence_boost, 0.99),
                source=ParameterSource.AI_ESTIMATE,
            )
        else:
            params["sleeve_length"] = EstimatedParameter(
                value=_TSHIRT_DEFAULTS_M["sleeve_length"],
                confidence=0.35,
                source=ParameterSource.DEFAULT,
            )

        # ── neck_width ──────────────────────────────────────────────────────────
        nw_norm = _lm_dist_w(LandmarkType.LEFT_SHOULDER, LandmarkType.RIGHT_SHOULDER)
        # Neck is about 40% of shoulder width for typical T-shirts
        params["neck_width"] = EstimatedParameter(
            value=round(params["shoulder_width"].value * 0.41, 3),
            confidence=min(params["shoulder_width"].confidence * 0.85, 0.99),
            source=ParameterSource.AI_ESTIMATE,
        )

        # ── neck_depth ──────────────────────────────────────────────────────────
        # Approximate from body length ratio
        params["neck_depth"] = EstimatedParameter(
            value=round(params["body_length"].value * 0.11, 3),
            confidence=min(params["body_length"].confidence * 0.75, 0.99),
            source=ParameterSource.AI_ESTIMATE,
        )

        # ── sleeve_width ────────────────────────────────────────────────────────
        params["sleeve_width"] = EstimatedParameter(
            value=_TSHIRT_DEFAULTS_M["sleeve_width"],
            confidence=0.40,
            source=ParameterSource.DEFAULT,
        )

        return params

    @staticmethod
    def estimate_material(artifact_path: str) -> MaterialEstimate:
        """
        Preliminary material classifier — returns conservative estimate.
        A real model would analyse colour/texture to distinguish denim from cotton etc.
        """
        return MaterialEstimate(
            category=MaterialCategory.COTTON,
            confidence=0.55,
            simulation_preset="cotton",
        )
