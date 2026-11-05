"""
Wave 5 Step 13: closes a real gap found by the static deception scan —
4 live routes (GET /api/v1/artifacts/{id}, POST /api/v1/vision/analyze,
GET /api/v1/reconstruction/{job_id}, WS /ws/session) had ZERO test
coverage via an actual HTTP/WebSocket call anywhere in the repository
(confirmed by grep across tests/ and python/tests/ before writing this
file — python/tests/test_phase4.py exercises the underlying vision
classes directly, never through TestClient).
"""
import os
import struct
import time
import unittest
import zlib

os.environ["CLO3D_LLM_MODE"] = "mock"

from fastapi.testclient import TestClient
from python.api.main import app


def make_png(width=64, height=64) -> bytes:
    def chunk(name: bytes, data: bytes) -> bytes:
        c = name + data
        crc = zlib.crc32(c) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + c + struct.pack(">I", crc)

    ihdr = chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    raw_rows = b""
    for _ in range(height):
        raw_rows += b"\x00" + bytes([160, 160, 160]) * width
    idat = chunk(b"IDAT", zlib.compress(raw_rows, 6))
    iend = chunk(b"IEND", b"")
    return b"\x89PNG\r\n\x1a\n" + ihdr + idat + iend


class TestPreviouslyUntestedRoutes(unittest.TestCase):
    def setUp(self):
        self._cm = TestClient(app)
        self.client = self._cm.__enter__()
        self.addCleanup(lambda: self._cm.__exit__(None, None, None))

    def test_get_artifact_by_id_real_round_trip(self):
        upload = self.client.post("/api/v1/artifacts/upload", files={"file": ("t.png", make_png(), "image/png")})
        self.assertEqual(upload.status_code, 200)
        artifact_id = upload.json()["artifact_id"]

        resp = self.client.get(f"/api/v1/artifacts/{artifact_id}")
        self.assertEqual(resp.status_code, 200)
        self.assertEqual(resp.json()["artifact_id"], artifact_id)

    def test_get_artifact_unknown_id_404(self):
        resp = self.client.get("/api/v1/artifacts/img_does_not_exist")
        self.assertEqual(resp.status_code, 404)

    def test_vision_analyze_real_http_round_trip(self):
        upload = self.client.post("/api/v1/artifacts/upload", files={"file": ("t.png", make_png(), "image/png")})
        artifact_id = upload.json()["artifact_id"]

        resp = self.client.post("/api/v1/vision/analyze", json={"artifact_id": artifact_id})
        self.assertEqual(resp.status_code, 200)
        self.assertIn("garment_type", resp.json())

    def test_vision_analyze_missing_artifact_404(self):
        resp = self.client.post("/api/v1/vision/analyze", json={"artifact_id": "art_missing"})
        self.assertEqual(resp.status_code, 404)

    def test_get_reconstruction_status_real_round_trip(self):
        upload = self.client.post("/api/v1/artifacts/upload", files={"file": ("t.png", make_png(), "image/png")})
        artifact_id = upload.json()["artifact_id"]
        start = self.client.post("/api/v1/reconstruction/start", json={"artifact_id": artifact_id})
        job_id = start.json()["job_id"]

        resp = self.client.get(f"/api/v1/reconstruction/{job_id}")
        self.assertEqual(resp.status_code, 200)
        self.assertIn(resp.json()["status"], ["QUEUED", "RUNNING", "COMPLETED"])

    def test_get_reconstruction_status_unknown_job_404(self):
        resp = self.client.get("/api/v1/reconstruction/job_does_not_exist")
        self.assertEqual(resp.status_code, 404)

    def test_websocket_session_real_connect_and_echo(self):
        with self.client.websocket_connect("/ws/session") as ws:
            ws.send_text('{"hello": "world"}')
            data = ws.receive_json()
            self.assertEqual(data["event"], "ack")

    def test_websocket_session_receives_real_broadcast_event(self):
        """Proves broadcast() actually delivers to a connected WebSocket
        client, not just that the endpoint accepts a connection."""
        with self.client.websocket_connect("/ws/session") as ws:
            upload = self.client.post("/api/v1/artifacts/upload", files={"file": ("t.png", make_png(), "image/png")})
            self.assertEqual(upload.status_code, 200)
            event = ws.receive_json()
            self.assertEqual(event["event"], "artifact.uploaded")
            self.assertEqual(event["artifact_id"], upload.json()["artifact_id"])


if __name__ == "__main__":
    unittest.main()
