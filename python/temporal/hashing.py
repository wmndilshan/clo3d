"""
Temporal Frame Hashing Module for Phase 26.
Provides content hashing, perceptual image hashing, and sequence-level hashing to prevent redundant frame processing.
"""

import hashlib
import numpy as np
from typing import List, Tuple, Dict, Any, Optional


def compute_content_hash(raw_bytes: bytes) -> str:
    """Compute SHA-256 content hash of frame data."""
    return hashlib.sha256(raw_bytes).hexdigest()[:16]


def compute_perceptual_hash(image_array: np.ndarray, hash_size: int = 8) -> str:
    """
    Compute a difference-hash (dHash) perceptual hash for image array.
    Supports 2D grayscale or 3D RGB arrays.
    """
    if image_array is None or image_array.size == 0:
        return "0" * 16

    # Convert to grayscale if 3D
    if image_array.ndim == 3:
        gray = np.mean(image_array, axis=2).astype(np.float32)
    else:
        gray = image_array.astype(np.float32)

    # Downsample to (hash_size, hash_size + 1) via block averaging
    h, w = gray.shape
    row_sub = np.array_split(gray, hash_size, axis=0)
    resized_blocks = []
    for r_block in row_sub:
        col_sub = np.array_split(r_block, hash_size + 1, axis=1)
        row_vals = [np.mean(c_block) for c_block in col_sub]
        resized_blocks.append(row_vals)

    resized = np.array(resized_blocks)
    
    # Compute horizontal difference bit array
    diff = resized[:, 1:] > resized[:, :-1]
    
    # Pack bits into hexadecimal string
    flat_diff = diff.flatten()
    hex_str = ""
    for i in range(0, len(flat_diff), 4):
        chunk = flat_diff[i:i+4]
        val = sum(b << (3 - j) for j, b in enumerate(chunk))
        hex_str += hex(val)[2:]

    return hex_str[:16]


def compute_sequence_hash(frame_hashes: List[str], fps: float, camera_meta: Dict[str, Any]) -> str:
    """Compute deterministic hash for an entire video sequence."""
    combined = f"fps:{fps}_cam:{sorted(camera_meta.items())}_frames:{'-'.join(frame_hashes)}"
    return hashlib.sha256(combined.encode('utf-8')).hexdigest()[:16]


class TemporalFrameHasher:
    """Helper manager to track processed frames and prevent duplicate computation."""

    def __init__(self, hamming_threshold: int = 2):
        self.seen_content_hashes: set = set()
        self.seen_perceptual_hashes: List[Tuple[str, int]] = []  # (hash, frame_id)
        self.hamming_threshold = hamming_threshold

    def is_duplicate_content(self, content_hash: str) -> bool:
        if content_hash in self.seen_content_hashes:
            return True
        self.seen_content_hashes.add(content_hash)
        return False

    def is_perceptually_similar(self, phash: str) -> bool:
        """Check if phash is within Hamming distance threshold of any previously seen frame."""
        for prev_hash, _ in self.seen_perceptual_hashes:
            dist = sum(c1 != c2 for c1, c2 in zip(phash, prev_hash))
            if dist <= self.hamming_threshold:
                return True
        return False

    def register_frame(self, frame_id: int, phash: str):
        self.seen_perceptual_hashes.append((phash, frame_id))
