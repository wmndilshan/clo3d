"""
Phase 27 Wave 10 — Real Image Decoding & Pixel Normalization Infrastructure.

Provides:
1. ImageDecoder: Decodes PNG, JPEG, WEBP files or raw bytes using PIL. Computes SHA256 content hashes over raw file bytes (never file path strings).
2. PixelNormalizer: Deterministically converts uint8 RGB/RGBA arrays into normalized float32 RGB tensors [0.0, 1.0] with letterboxing aspect-ratio policies and explicit channel ordering.
"""

import os
import io
import hashlib
from dataclasses import dataclass, field
from typing import Tuple, Dict, Any, Optional, Union
import numpy as np
from PIL import Image, ImageOps

SUPPORTED_IMAGE_FORMATS = {"PNG", "JPEG", "JPG", "WEBP"}
MAX_FILE_SIZE_BYTES = 50 * 1024 * 1024  # 50 MB limit
MAX_DIMENSION_PX = 8192
MIN_DIMENSION_PX = 8


class ImageDecodeError(ValueError):
    """Raised when image decoding fails due to corruption, invalid format, or boundary limits."""
    pass


@dataclass
class DecodedImage:
    width: int
    height: int
    channels: int
    format_name: str
    file_bytes: bytes
    content_hash: str  # SHA256 of actual raw file_bytes
    pixel_array: np.ndarray  # uint8 array of shape (height, width, channels)
    source_path: str = ""


@dataclass
class NormalizedTensor:
    data: np.ndarray  # float32 array of shape (height, width, 3), range [0.0, 1.0]
    original_size: Tuple[int, int]
    target_size: Tuple[int, int]
    scale_factor: float
    pad_left: int
    pad_top: int
    pad_right: int
    pad_bottom: int


class ImageDecoder:
    """
    Decodes real PNG, JPEG, WEBP image files or raw binary bytes into NumPy arrays.
    Hashes actual raw FILE BYTES using SHA-256.
    """

    def __init__(self, max_file_size_bytes: int = MAX_FILE_SIZE_BYTES):
        self.max_file_size_bytes = max_file_size_bytes

    def decode_path(self, file_path: str) -> DecodedImage:
        if not os.path.exists(file_path):
            raise ImageDecodeError(f"File not found: {file_path}")

        file_size = os.path.getsize(file_path)
        if file_size == 0:
            raise ImageDecodeError(f"Zero-byte image file: {file_path}")
        if file_size > self.max_file_size_bytes:
            raise ImageDecodeError(f"File size {file_size} bytes exceeds maximum allowed limit {self.max_file_size_bytes}")

        try:
            with open(file_path, "rb") as f:
                raw_bytes = f.read()
        except Exception as e:
            raise ImageDecodeError(f"Failed to read image file '{file_path}': {e}")

        decoded = self.decode_bytes(raw_bytes, source_path=file_path)
        return decoded

    def decode_bytes(self, raw_bytes: bytes, source_path: str = "") -> DecodedImage:
        if not raw_bytes or len(raw_bytes) == 0:
            raise ImageDecodeError("Cannot decode empty or zero-byte input buffer")

        if len(raw_bytes) > self.max_file_size_bytes:
            raise ImageDecodeError(f"Buffer size {len(raw_bytes)} bytes exceeds limit {self.max_file_size_bytes}")

        content_hash = hashlib.sha256(raw_bytes).hexdigest()

        try:
            pil_img = Image.open(io.BytesIO(raw_bytes))
            pil_img.load()  # Force decode & header validation
        except Exception as e:
            raise ImageDecodeError(f"Corrupted or invalid image data: {e}")

        fmt = (pil_img.format or "UNKNOWN").upper()
        if fmt not in SUPPORTED_IMAGE_FORMATS and fmt != "UNKNOWN":
            raise ImageDecodeError(f"Unsupported image format '{fmt}'. Must be one of {SUPPORTED_IMAGE_FORMATS}")

        w, h = pil_img.size
        if w < MIN_DIMENSION_PX or h < MIN_DIMENSION_PX:
            raise ImageDecodeError(f"Image dimensions {w}x{h} below minimum required {MIN_DIMENSION_PX}x{MIN_DIMENSION_PX}")
        if w > MAX_DIMENSION_PX or h > MAX_DIMENSION_PX:
            raise ImageDecodeError(f"Image dimensions {w}x{h} exceed maximum allowed {MAX_DIMENSION_PX}x{MAX_DIMENSION_PX}")

        mode = pil_img.mode
        if mode in ("RGBA", "LA") or (mode == "P" and "transparency" in pil_img.info):
            pil_img = pil_img.convert("RGBA")
            channels = 4
        elif mode in ("RGB", "YCbCr", "HSV"):
            pil_img = pil_img.convert("RGB")
            channels = 3
        elif mode in ("L", "1"):
            pil_img = pil_img.convert("L")
            channels = 1
        else:
            pil_img = pil_img.convert("RGB")
            channels = 3

        pixel_array = np.array(pil_img, dtype=np.uint8)

        return DecodedImage(
            width=w,
            height=h,
            channels=channels,
            format_name=fmt,
            file_bytes=raw_bytes,
            content_hash=content_hash,
            pixel_array=pixel_array,
            source_path=source_path,
        )


class PixelNormalizer:
    """
    Normalizes uint8 image arrays into float32 RGB tensors in [0.0, 1.0].
    Handles RGBA alpha compositing, grayscale expansion, and aspect-ratio letterboxing.
    """

    def __init__(self, background_color: Tuple[float, float, float] = (1.0, 1.0, 1.0)):
        self.background_color = background_color

    def normalize(
        self,
        decoded: DecodedImage,
        target_size: Tuple[int, int] = (512, 512),
        keep_aspect_ratio: bool = True,
    ) -> NormalizedTensor:
        arr = decoded.pixel_array
        h_orig, w_orig = arr.shape[:2]
        target_w, target_h = target_size

        # 1. Channel Standardization -> uint8 RGB
        if decoded.channels == 4:
            # RGBA alpha blending over background_color
            alpha = arr[:, :, 3:4].astype(np.float32) / 255.0
            rgb = arr[:, :, :3].astype(np.float32)
            bg = np.array(self.background_color, dtype=np.float32) * 255.0
            rgb_blended = rgb * alpha + bg * (1.0 - alpha)
            rgb_uint8 = np.clip(rgb_blended, 0, 255).astype(np.uint8)
        elif decoded.channels == 1:
            # Grayscale -> 3-channel RGB
            rgb_uint8 = np.stack([arr] * 3, axis=-1)
        else:
            rgb_uint8 = arr[:, :, :3]

        pil_img = Image.fromarray(rgb_uint8, mode="RGB")

        # 2. Resizing & Letterboxing Policy
        if keep_aspect_ratio:
            scale = min(target_w / w_orig, target_h / h_orig)
            new_w = max(1, int(round(w_orig * scale)))
            new_h = max(1, int(round(h_orig * scale)))

            resized_pil = pil_img.resize((new_w, new_h), Image.Resampling.BILINEAR)

            bg_color_uint8 = tuple(int(round(c * 255)) for c in self.background_color)
            canvas = Image.new("RGB", (target_w, target_h), bg_color_uint8)

            pad_left = (target_w - new_w) // 2
            pad_top = (target_h - new_h) // 2
            pad_right = target_w - new_w - pad_left
            pad_bottom = target_h - new_h - pad_top

            canvas.paste(resized_pil, (pad_left, pad_top))
            final_array = np.array(canvas, dtype=np.float32) / 255.0
            scale_factor = scale
        else:
            resized_pil = pil_img.resize((target_w, target_h), Image.Resampling.BILINEAR)
            final_array = np.array(resized_pil, dtype=np.float32) / 255.0
            scale_factor = float(target_w) / float(w_orig)
            pad_left = pad_top = pad_right = pad_bottom = 0

        return NormalizedTensor(
            data=final_array,
            original_size=(w_orig, h_orig),
            target_size=(target_w, target_h),
            scale_factor=scale_factor,
            pad_left=pad_left,
            pad_top=pad_top,
            pad_right=pad_right,
            pad_bottom=pad_bottom,
        )
