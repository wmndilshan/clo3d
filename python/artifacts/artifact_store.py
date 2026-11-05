"""
ImageArtifact + ArtifactStore

Manages the lifecycle of image blobs so that the LangGraph state only
carries lightweight artifact IDs — never raw image bytes.
"""
import hashlib
import os
import shutil
import time
import uuid
from pathlib import Path
from typing import Optional

from pydantic import BaseModel, Field


ARTIFACT_ROOT = Path(__file__).parent.parent.parent / "artifacts" / "images"
ARTIFACT_ROOT.mkdir(parents=True, exist_ok=True)

ALLOWED_MIME_TYPES = {"image/png", "image/jpeg", "image/webp"}
ALLOWED_EXTENSIONS = {".png", ".jpg", ".jpeg", ".webp"}
MAX_FILE_SIZE_BYTES = 20 * 1024 * 1024   # 20 MB hard ceiling


class ImageArtifact(BaseModel):
    artifact_id: str
    path: str             # absolute path inside artifact root
    mime_type: str
    width: int
    height: int
    file_size: int
    checksum: str         # sha256 of raw file bytes
    created_at: float = Field(default_factory=time.time)


class ArtifactValidationError(Exception):
    """Raised when an image fails safety / format validation."""


class ArtifactStore:
    """
    Local-disk artifact store.  Designed for future drop-in replacement
    with S3 or object-storage by swapping only this class.
    """

    def __init__(self, root: Path = ARTIFACT_ROOT):
        self.root = root
        self.root.mkdir(parents=True, exist_ok=True)
        self._index: dict[str, ImageArtifact] = {}

    def put(self, source_path: str) -> ImageArtifact:
        """Validate, copy into managed storage, return lightweight ImageArtifact."""
        src = Path(source_path)
        self._validate_path_safety(src)
        self._validate_extension(src)
        self._validate_file_size(src)

        raw = src.read_bytes()
        checksum = hashlib.sha256(raw).hexdigest()

        # Return cached artifact if we already have this exact file
        for artifact in self._index.values():
            if artifact.checksum == checksum:
                return artifact

        artifact_id = f"img_{uuid.uuid4().hex[:10]}"
        dest = self.root / f"{artifact_id}{src.suffix.lower()}"
        shutil.copy2(src, dest)

        w, h = self._read_dimensions(dest)

        artifact = ImageArtifact(
            artifact_id=artifact_id,
            path=str(dest),
            mime_type=self._mime_from_extension(src.suffix),
            width=w,
            height=h,
            file_size=dest.stat().st_size,
            checksum=checksum,
        )
        self._index[artifact_id] = artifact
        return artifact

    def put_bytes(self, data: bytes, extension: str = ".png") -> ImageArtifact:
        """Store raw bytes directly — useful for synthetic test images."""
        if not extension.startswith("."):
            extension = "." + extension
        if extension.lower() not in ALLOWED_EXTENSIONS:
            raise ArtifactValidationError(f"Extension not allowed: {extension}")
        if len(data) > MAX_FILE_SIZE_BYTES:
            raise ArtifactValidationError("Image exceeds maximum allowed size (20 MB)")
        if len(data) == 0:
            raise ArtifactValidationError("Image data is empty")

        checksum = hashlib.sha256(data).hexdigest()

        # Deduplication: return existing artifact if we've already stored this content
        for artifact in self._index.values():
            if artifact.checksum == checksum:
                return artifact

        artifact_id = f"img_{uuid.uuid4().hex[:10]}"
        dest = self.root / f"{artifact_id}{extension}"
        dest.write_bytes(data)

        w, h = self._read_dimensions(dest)
        # NOTE: w==h==0 means the content doesn't actually parse as the
        # claimed image format. This is NOT rejected here in put_bytes()
        # because several existing internal callers intentionally store
        # non-image placeholder bytes this way (most notably
        # python/vision/reference_renderer.py::OffscreenRenderer, a
        # documented P3-scoped mock renderer — see
        # audit/22_documentation_reality_audit.md finding 4). Rejecting
        # here would break that already-known, out-of-scope-this-wave
        # mock rather than fix it. Real untrusted external input arrives
        # through the HTTP upload endpoint, so THAT is where content
        # validation belongs — see require_valid_image_content() and its
        # use in python/api/main.py::upload_artifact (Phase 27 Wave 4).

        artifact = ImageArtifact(
            artifact_id=artifact_id,
            path=str(dest),
            mime_type=self._mime_from_extension(extension),
            width=w,
            height=h,
            file_size=len(data),
            checksum=checksum,
        )
        self._index[artifact_id] = artifact
        return artifact


    def get(self, artifact_id: str) -> Optional[ImageArtifact]:
        return self._index.get(artifact_id)

    def exists(self, artifact_id: str) -> bool:
        a = self._index.get(artifact_id)
        return a is not None and Path(a.path).exists()

    def delete(self, artifact_id: str) -> bool:
        a = self._index.pop(artifact_id, None)
        if a:
            p = Path(a.path)
            if p.exists():
                p.unlink()
            return True
        return False

    # ── Private Helpers ────────────────────────────────────────────────────────

    @staticmethod
    def _validate_path_safety(path: Path) -> None:
        # Reject any path traversal attempt
        resolved = path.resolve()
        if ".." in path.parts:
            raise ArtifactValidationError("Path traversal detected in artifact path")
        if not resolved.exists():
            raise ArtifactValidationError(f"Source file not found: {path}")

    @staticmethod
    def _validate_extension(path: Path) -> None:
        if path.suffix.lower() not in ALLOWED_EXTENSIONS:
            raise ArtifactValidationError(
                f"Unsupported image format '{path.suffix}'. Allowed: {ALLOWED_EXTENSIONS}"
            )

    @staticmethod
    def _validate_file_size(path: Path) -> None:
        size = path.stat().st_size
        if size == 0:
            raise ArtifactValidationError("Image file is empty")
        if size > MAX_FILE_SIZE_BYTES:
            raise ArtifactValidationError(
                f"Image size {size} bytes exceeds 20 MB limit"
            )

    @staticmethod
    def _mime_from_extension(ext: str) -> str:
        return {
            ".png":  "image/png",
            ".jpg":  "image/jpeg",
            ".jpeg": "image/jpeg",
            ".webp": "image/webp",
        }.get(ext.lower(), "application/octet-stream")

    @staticmethod
    def _read_dimensions(path: Path) -> tuple[int, int]:
        """
        Read image dimensions without requiring heavy dependencies.
        Parses PNG / JPEG headers directly for fast, dependency-free operation.
        Falls back to (0, 0) if format is not directly parseable.
        """
        raw = path.read_bytes()
        ext = path.suffix.lower()
        try:
            if ext == ".png":
                # PNG: width at bytes 16-19, height at 20-23 (big-endian)
                if raw[:8] == b'\x89PNG\r\n\x1a\n' and len(raw) >= 24:
                    import struct
                    w = struct.unpack(">I", raw[16:20])[0]
                    h = struct.unpack(">I", raw[20:24])[0]
                    return w, h
            elif ext in (".jpg", ".jpeg"):
                # JPEG: scan for SOF marker
                i = 2
                while i < len(raw) - 8:
                    if raw[i] == 0xFF and raw[i + 1] in (0xC0, 0xC2):
                        import struct
                        h = struct.unpack(">H", raw[i + 5:i + 7])[0]
                        w = struct.unpack(">H", raw[i + 7:i + 9])[0]
                        return w, h
                    length = struct.unpack(">H", raw[i + 2:i + 4])[0]
                    i += 2 + length
        except Exception:
            pass
        return 0, 0   # unknown dimensions — not fatal


# Singleton store used across the Python backend
global_artifact_store = ArtifactStore()
