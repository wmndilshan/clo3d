"""
Vision result and garment specification validators.
Raises structured errors — never silently passes bad data to the generator.
"""
from typing import List

from python.schemas.vision_schemas import (
    ClassificationResult,
    GarmentSpecification,
    GarmentType,
    ImageQuality,
    ImageQualityReport,
)

SUPPORTED_GARMENT_TYPES = {GarmentType.T_SHIRT, GarmentType.TOP}

# Physical sanity bounds (metres)
BOUNDS = {
    "body_width":     (0.25, 1.80),
    "body_length":    (0.30, 1.50),
    "shoulder_width": (0.20, 1.20),
    "neck_width":     (0.08, 0.50),
    "neck_depth":     (0.02, 0.30),
    "sleeve_length":  (0.03, 0.90),
    "sleeve_width":   (0.05, 0.60),
}


class ValidationError(Exception):
    """Structured vision validation failure."""
    def __init__(self, code: str, message: str):
        self.code = code
        self.message = message
        super().__init__(f"[{code}] {message}")


class VisionResultValidator:
    """Validates image quality before expensive inference."""

    LOW_QUALITY_THRESHOLD = ImageQuality.POOR

    def validate(self, quality: ImageQualityReport) -> None:
        if quality.quality == ImageQuality.POOR:
            raise ValidationError(
                "POOR_IMAGE_QUALITY",
                "Image quality is too low for reliable reconstruction. "
                f"Warnings: {quality.warnings}"
            )


class SpecificationValidator:
    """Validates a GarmentSpecification before handing it to the pattern generator."""

    CONFIDENCE_GATE_ERROR   = 0.30   # below this → hard error
    CONFIDENCE_GATE_WARNING = 0.55   # below this → warning, continue with caution

    def validate(self, spec: GarmentSpecification) -> List[str]:
        """
        Returns list of warning strings.
        Raises ValidationError on hard failures.
        """
        warnings: List[str] = list(spec.warnings)

        # 1. Supported garment type
        if spec.garment_type not in SUPPORTED_GARMENT_TYPES:
            raise ValidationError(
                "UNSUPPORTED_GARMENT_TYPE",
                f"Garment type '{spec.garment_type}' is not supported in Phase 4. "
                f"Supported: {[t.value for t in SUPPORTED_GARMENT_TYPES]}"
            )

        # 2. Type confidence gate
        if spec.type_confidence < self.CONFIDENCE_GATE_ERROR:
            raise ValidationError(
                "LOW_TYPE_CONFIDENCE",
                f"Garment type confidence {spec.type_confidence:.2f} is below minimum "
                f"threshold {self.CONFIDENCE_GATE_ERROR}. Cannot reconstruct reliably."
            )
        if spec.type_confidence < self.CONFIDENCE_GATE_WARNING:
            warnings.append(
                f"Low garment type confidence ({spec.type_confidence:.2f}). "
                "Reconstruction may be inaccurate."
            )

        # 3. Physical dimension sanity
        for param_name, (lo, hi) in BOUNDS.items():
            if param_name in spec.parameters:
                v = spec.parameters[param_name].value
                if v < lo or v > hi:
                    raise ValidationError(
                        "IMPOSSIBLE_DIMENSION",
                        f"Parameter '{param_name}' = {v:.3f}m is outside plausible "
                        f"range [{lo}, {hi}] m."
                    )
                conf = spec.parameters[param_name].confidence
                if conf < self.CONFIDENCE_GATE_WARNING:
                    warnings.append(
                        f"Low confidence on '{param_name}' ({conf:.2f}). "
                        "Consider overriding this value."
                    )

        return warnings
