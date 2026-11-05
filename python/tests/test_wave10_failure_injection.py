"""
Phase 27 Wave 10 — Failure Injection & Security Isolation Tests.

Validates that missing, corrupted, zero-byte, oversized, or unauthorized
image inputs fail cleanly with structured errors without creating fake observations.
"""

import os
import pytest
from PIL import Image

from python.vision.image_decoder import ImageDecoder, ImageDecodeError, MAX_FILE_SIZE_BYTES
from python.multimodal.observation import ImageIngestionPipeline


class TestWave10FailureInjection:

    def test_missing_image_file(self):
        decoder = ImageDecoder()
        with pytest.raises(ImageDecodeError, match="File not found"):
            decoder.decode_path("non_existent_file_xyz_12345.png")

    def test_zero_byte_file(self, tmp_path):
        zero_file = str(tmp_path / "zero.png")
        with open(zero_file, "wb") as f:
            f.write(b"")

        decoder = ImageDecoder()
        with pytest.raises(ImageDecodeError, match="Zero-byte image file"):
            decoder.decode_path(zero_file)

    def test_corrupted_image_file(self, tmp_path):
        corrupt_file = str(tmp_path / "corrupt.png")
        with open(corrupt_file, "wb") as f:
            f.write(b"\x89PNG\r\n\x1a\nINVALID_GARBAGE_HEADER_DATA_STREAM")

        decoder = ImageDecoder()
        with pytest.raises(ImageDecodeError, match="Corrupted or invalid image data"):
            decoder.decode_path(corrupt_file)

    def test_unsupported_format(self, tmp_path):
        unsupported_file = str(tmp_path / "script.py")
        with open(unsupported_file, "wb") as f:
            f.write(b"print('hello world')\n")

        pipeline = ImageIngestionPipeline()
        with pytest.raises(ImageDecodeError):
            pipeline.ingest_image(unsupported_file)

    def test_empty_buffer(self):
        decoder = ImageDecoder()
        with pytest.raises(ImageDecodeError, match="Cannot decode empty or zero-byte input buffer"):
            decoder.decode_bytes(b"")

    def test_oversized_file(self, tmp_path):
        oversized_file = str(tmp_path / "huge.png")
        decoder = ImageDecoder(max_file_size_bytes=100)  # Set tiny limit

        # Write 500 bytes to exceed 100 byte limit
        with open(oversized_file, "wb") as f:
            f.write(b"X" * 500)

        with pytest.raises(ImageDecodeError, match="exceeds maximum allowed limit"):
            decoder.decode_path(oversized_file)

    def test_grayscale_and_rgba_handling(self, tmp_path):
        """Verify grayscale (1-channel) and RGBA (4-channel) images decode cleanly into RGB/RGBA NumPy arrays."""
        gray_path = str(tmp_path / "gray.png")
        rgba_path = str(tmp_path / "rgba.png")

        Image.new("L", (64, 64), 128).save(gray_path)
        Image.new("RGBA", (64, 64), (255, 0, 0, 128)).save(rgba_path)

        decoder = ImageDecoder()
        d_gray = decoder.decode_path(gray_path)
        d_rgba = decoder.decode_path(rgba_path)

        assert d_gray.channels == 1
        assert d_gray.pixel_array.shape == (64, 64)

        assert d_rgba.channels == 4
        assert d_rgba.pixel_array.shape == (64, 64, 4)
