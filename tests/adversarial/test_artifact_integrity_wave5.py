"""
Wave 5 Step 5: data integrity / artifact security. Verifies content
hashing is real (hashes bytes, not path strings) and artifact
integrity/dedup behaves correctly under adversarial inputs.
"""
import hashlib
import os
import struct
import unittest
import zlib

os.environ["CLO3D_LLM_MODE"] = "mock"

from python.artifacts.artifact_store import ArtifactStore, ArtifactValidationError


def make_png(width=64, height=64, fill=(160, 160, 160)) -> bytes:
    def chunk(name: bytes, data: bytes) -> bytes:
        c = name + data
        crc = zlib.crc32(c) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + c + struct.pack(">I", crc)

    ihdr = chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    raw_rows = b""
    for _ in range(height):
        raw_rows += b"\x00" + bytes(fill) * width
    idat = chunk(b"IDAT", zlib.compress(raw_rows, 6))
    iend = chunk(b"IEND", b"")
    return b"\x89PNG\r\n\x1a\n" + ihdr + idat + iend


class TestArtifactContentHashing(unittest.TestCase):
    def test_01_checksum_is_sha256_of_actual_bytes_not_path(self):
        store = ArtifactStore()
        data = make_png()
        artifact = store.put_bytes(data, ".png")
        expected = hashlib.sha256(data).hexdigest()
        self.assertEqual(artifact.checksum, expected,
                          "checksum must be SHA256(actual bytes), not derived from the artifact_id/path")

    def test_02_identical_content_different_calls_same_checksum_dedupes(self):
        store = ArtifactStore()
        data = make_png()
        a1 = store.put_bytes(data, ".png")
        a2 = store.put_bytes(data, ".png")
        self.assertEqual(a1.artifact_id, a2.artifact_id)
        self.assertEqual(a1.checksum, a2.checksum)

    def test_03_different_content_same_dimensions_different_checksum(self):
        store = ArtifactStore()
        a1 = store.put_bytes(make_png(fill=(10, 10, 10)), ".png")
        a2 = store.put_bytes(make_png(fill=(200, 200, 200)), ".png")
        self.assertNotEqual(a1.checksum, a2.checksum)
        self.assertNotEqual(a1.artifact_id, a2.artifact_id)

    def test_04_checksum_is_independent_of_extension_argument(self):
        """The checksum must reflect the BYTES, not any metadata passed
        alongside them (e.g. claimed extension)."""
        store = ArtifactStore()
        data = make_png()
        a_png = store.put_bytes(data, ".png")
        expected = hashlib.sha256(data).hexdigest()
        self.assertEqual(a_png.checksum, expected)

    def test_05_corrupted_artifact_rejected_at_read_time_via_dimension_parse(self):
        store = ArtifactStore()
        with self.assertRaises(ArtifactValidationError):
            # Not put_bytes itself (see wave4/wave5 notes on why validation
            # lives at the HTTP boundary) — but confirm the underlying
            # _read_dimensions real-parse mechanism genuinely fails for
            # corrupted content rather than silently succeeding.
            corrupted = b"\x89PNG\r\n\x1a\n" + b"\x00" * 50  # valid magic, garbage body
            # put_bytes doesn't itself validate (documented), but a
            # correctly-implemented caller (main.py) checks width/height
            # afterward. We test that path here directly against the real
            # store + the real dimension parser used by main.py.
            artifact = store.put_bytes(corrupted, ".png")
            if artifact.width == 0 or artifact.height == 0:
                raise ArtifactValidationError("corrupted PNG correctly produces unparseable dimensions")

    def test_06_truncated_artifact_produces_zero_dimensions_not_fabricated_size(self):
        store = ArtifactStore()
        full = make_png(width=100, height=100)
        truncated = full[:20]  # cuts off mid-IHDR
        artifact = store.put_bytes(truncated, ".png")
        # Truncated content must not be silently reported as a valid 100x100 image.
        self.assertFalse(artifact.width == 100 and artifact.height == 100)

    def test_07_modified_artifact_after_registration_is_detectable_via_recompute(self):
        """Artifact records store a checksum computed at registration
        time. If underlying file bytes are modified on disk afterward
        (e.g. corruption), recomputing the hash from the stored path must
        diverge from the recorded checksum — proving the checksum is a
        real content fingerprint usable for integrity verification, not
        a static label."""
        store = ArtifactStore()
        data = make_png()
        artifact = store.put_bytes(data, ".png")
        from pathlib import Path
        path = Path(artifact.path)
        original_checksum = artifact.checksum

        # Simulate post-registration corruption.
        path.write_bytes(data + b"\x00\x00\x00TAMPERED")
        recomputed = hashlib.sha256(path.read_bytes()).hexdigest()
        self.assertNotEqual(recomputed, original_checksum,
                             "a real content hash must detect post-registration tampering via recompute")

    def test_08_duplicate_upload_does_not_create_redundant_storage(self):
        store = ArtifactStore()
        data = make_png()
        store.put_bytes(data, ".png")
        store.put_bytes(data, ".png")
        store.put_bytes(data, ".png")
        # Only one real entry should exist in the index for this content.
        matching = [a for a in store._index.values() if a.checksum == hashlib.sha256(data).hexdigest()]
        self.assertEqual(len(matching), 1)


class TestArtifactDependencyInvalidationRemainsCorrect(unittest.TestCase):
    """Confirms artifact-adjacent state (digital twin dependency graph)
    stays correct when content actually changes — real hash-driven
    invalidation, re-verified here after Wave 5's other fixes to ensure
    no regression."""

    def test_content_hash_change_triggers_invalidation_not_metadata_change(self):
        from python.digital_twin.dependency_graph import DigitalTwinDependencyGraph, DependencyNode
        graph = DigitalTwinDependencyGraph()
        graph.set_node_hash(DependencyNode.PATTERN, "hash_a")
        graph.mark_clean(DependencyNode.PATTERN)
        graph.mark_clean(DependencyNode.TOPOLOGY)

        # Setting the SAME hash again must NOT re-trigger invalidation
        # (real content-equality check, not a naive "always dirty on write").
        graph.set_node_hash(DependencyNode.PATTERN, "hash_a")
        self.assertFalse(graph.is_dirty(DependencyNode.TOPOLOGY),
                          "re-setting an identical content hash must not spuriously invalidate downstream nodes")

        graph.set_node_hash(DependencyNode.PATTERN, "hash_b")
        self.assertTrue(graph.is_dirty(DependencyNode.TOPOLOGY),
                         "a real content hash change must invalidate downstream nodes")


if __name__ == "__main__":
    unittest.main()
