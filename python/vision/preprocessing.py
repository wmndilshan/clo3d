"""Image preprocessing — load, validate, and normalise images for the vision pipeline."""
import struct
from pathlib import Path
from typing import Optional

from python.artifacts.artifact_store import (
    ArtifactStore,
    ArtifactValidationError,
    global_artifact_store,
    ALLOWED_EXTENSIONS,
    MAX_FILE_SIZE_BYTES,
)
from python.schemas.vision_schemas import ImageQuality, ImageQualityReport


class ImagePreprocessor:
    """
    Stage 1 of the vision pipeline.
    Validates, measures quality, and returns a ready-to-use ImageArtifact.
    Does NOT decode full pixel arrays — keeps memory usage low.
    """

    MIN_DIMENSION_PX = 64
    MAX_DIMENSION_PX = 8192

    def __init__(self, store: ArtifactStore = global_artifact_store):
        self._store = store

    def load_from_path(self, path: str) -> "PreprocessedImage":
        """Load a file-system image into the artifact store and assess quality."""
        artifact = self._store.put(path)
        quality = self._assess_quality(artifact.width, artifact.height, artifact.file_size)
        return PreprocessedImage(artifact_id=artifact.artifact_id,
                                 artifact=artifact,
                                 quality_report=quality)

    def load_from_bytes(self, data: bytes, extension: str = ".png") -> "PreprocessedImage":
        """Load raw bytes (e.g., from HTTP upload) into the artifact store."""
        artifact = self._store.put_bytes(data, extension)
        quality = self._assess_quality(artifact.width, artifact.height, artifact.file_size)
        return PreprocessedImage(artifact_id=artifact.artifact_id,
                                 artifact=artifact,
                                 quality_report=quality)

    def _assess_quality(self, width: int, height: int, file_size: int) -> ImageQualityReport:
        warnings = []

        resolution_ok = (
            width >= self.MIN_DIMENSION_PX
            and height >= self.MIN_DIMENSION_PX
            and width <= self.MAX_DIMENSION_PX
            and height <= self.MAX_DIMENSION_PX
        )
        if not resolution_ok:
            warnings.append(f"Image dimensions {width}x{height} outside recommended range.")

        # Heuristic: estimate sharpness from file size vs pixel count
        pixel_count = max(width * height, 1)
        bpp = (file_size * 8) / pixel_count
        blur_score = min(bpp / 24.0, 1.0)   # JPEG high-quality ≈ 24 bpp equivalent
        contrast_score = 0.7                  # Default estimate; real CV would compute this

        if blur_score < 0.2:
            warnings.append("Image may be blurry or heavily compressed.")

        if width < 200 or height < 200:
            quality = ImageQuality.POOR
        elif width < 400 or height < 400:
            quality = ImageQuality.FAIR
        elif blur_score < 0.3:
            quality = ImageQuality.FAIR
        else:
            quality = ImageQuality.GOOD

        return ImageQualityReport(
            quality=quality,
            resolution_ok=resolution_ok,
            blur_score=round(blur_score, 3),
            contrast_score=contrast_score,
            occlusion_estimate=0.0,
            warnings=warnings,
        )


class PreprocessedImage:
    """Lightweight container linking an ArtifactStore entry to its quality report."""

    def __init__(self, artifact_id: str, artifact, quality_report: ImageQualityReport):
        self.artifact_id = artifact_id
        self.artifact = artifact
        self.quality_report = quality_report

    @property
    def is_usable(self) -> bool:
        return self.quality_report.resolution_ok and self.quality_report.quality != ImageQuality.POOR
