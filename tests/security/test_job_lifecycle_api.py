"""
Real end-to-end job lifecycle tests through the live FastAPI app
(Phase 27 Wave 3, P2-6). Not a unit-level JobManager test (that already
exists in python/tests/test_phase2.py) — this exercises the actual HTTP
endpoints: POST job -> receive job_id -> poll status -> cancel -> observe
CANCELLING/CANCELLED, and proves a cancelled job never later reports
COMPLETED, over real HTTP request/response cycles.
"""
import asyncio
import os
import unittest

os.environ["CLO3D_LLM_MODE"] = "mock"

from fastapi.testclient import TestClient
from python.api.main import app
from python.jobs.job_manager import global_job_manager, JobStatus
from python.artifacts.artifact_store import global_artifact_store


class TestJobLifecycleApi(unittest.TestCase):
    def setUp(self):
        # Entering TestClient as a context manager starts the ASGI
        # lifespan and keeps ONE persistent event loop for the test's
        # duration. Without this, each synchronous client.post()/get()
        # call runs on its own short-lived loop and a background
        # asyncio.create_task() started during one request (the
        # reconstruction job's worker) never gets scheduled again on a
        # later call — this was found empirically while writing this
        # test (the job got stuck in CANCELLING forever), not assumed.
        self._client_cm = TestClient(app)
        self.client = self._client_cm.__enter__()
        self.addCleanup(lambda: self._client_cm.__exit__(None, None, None))

    def test_01_get_unknown_job_returns_job_not_found_error_code(self):
        resp = self.client.get("/api/v1/jobs/job_does_not_exist")
        self.assertEqual(resp.status_code, 404)
        self.assertEqual(resp.json()["error_code"], "JOB_NOT_FOUND")

    def test_02_cancel_unknown_job_returns_job_not_found(self):
        resp = self.client.post("/api/v1/jobs/job_does_not_exist/cancel")
        self.assertEqual(resp.status_code, 404)
        self.assertEqual(resp.json()["error_code"], "JOB_NOT_FOUND")

    def test_03_reconstruction_job_full_http_lifecycle(self):
        # 1. Upload a real (synthetic but valid) PNG artifact via HTTP.
        png_bytes = self._make_minimal_png()
        upload_resp = self.client.post(
            "/api/v1/artifacts/upload",
            files={"file": ("test.png", png_bytes, "image/png")},
        )
        self.assertEqual(upload_resp.status_code, 200)
        artifact_id = upload_resp.json()["artifact_id"]

        # 2. Start reconstruction job via HTTP.
        start_resp = self.client.post("/api/v1/reconstruction/start", json={"artifact_id": artifact_id})
        self.assertEqual(start_resp.status_code, 200)
        job_id = start_resp.json()["job_id"]

        # 3. Poll until terminal (real work: the mock vision pipeline is
        # genuinely fast — Phase 27 Wave 4 removed the fake `sleep(0.1)`
        # delays this endpoint used to have between stages, so the job
        # may legitimately already be COMPLETED by the time we first
        # poll. That is the honest real behavior now, not a test bug.
        final_status = None
        for _ in range(20):
            status_resp = self.client.get(f"/api/v1/jobs/{job_id}")
            self.assertEqual(status_resp.status_code, 200)
            final_status = status_resp.json()["status"]
            if final_status in ("COMPLETED", "FAILED", "CANCELLED"):
                break
            asyncio.run(asyncio.sleep(0.02))
        self.assertEqual(final_status, "COMPLETED", "real mock-pipeline reconstruction must complete")

        # 4. A job already COMPLETED cannot be cancelled — real terminal-state rejection.
        cancel_resp = self.client.post(f"/api/v1/jobs/{job_id}/cancel")
        self.assertEqual(cancel_resp.status_code, 409)
        self.assertFalse(cancel_resp.json()["success"])

    def test_03b_reconstruction_job_cancellation_invariant_under_race(self):
        """
        Fires cancel immediately after start (racing the background task,
        which now yields cooperatively via real `await asyncio.sleep(0)`
        points between real pipeline stages — see python/api/main.py).
        Does not assert a specific timing outcome (the race is genuinely
        non-deterministic); asserts the actual invariant that matters: a
        job the cancel endpoint reports success=True for must end up
        CANCELLED, never COMPLETED, and vice versa.
        """
        png_bytes = self._make_minimal_png()
        upload_resp = self.client.post("/api/v1/artifacts/upload", files={"file": ("test.png", png_bytes, "image/png")})
        artifact_id = upload_resp.json()["artifact_id"]
        start_resp = self.client.post("/api/v1/reconstruction/start", json={"artifact_id": artifact_id})
        job_id = start_resp.json()["job_id"]

        cancel_resp = self.client.post(f"/api/v1/jobs/{job_id}/cancel")
        cancel_reported_success = cancel_resp.json().get("success", False)

        final_status = None
        for _ in range(20):
            status_resp = self.client.get(f"/api/v1/jobs/{job_id}")
            final_status = status_resp.json()["status"]
            if final_status in ("COMPLETED", "FAILED", "CANCELLED"):
                break
            asyncio.run(asyncio.sleep(0.02))

        if cancel_reported_success:
            self.assertEqual(final_status, "CANCELLED",
                              "cancel endpoint reported success=True but job did not end up CANCELLED")
        else:
            self.assertNotEqual(final_status, "CANCELLED",
                                 "cancel endpoint reported success=False (already terminal) but job ended up CANCELLED")

    def test_04_cancelling_an_already_completed_job_is_rejected(self):
        job = global_job_manager.create_job("test_tool")

        async def instant_work():
            return {"ok": True}

        asyncio.run(global_job_manager.execute_job(job.job_id, instant_work))
        self.assertEqual(global_job_manager.get_job(job.job_id).status, JobStatus.COMPLETED)

        resp = self.client.post(f"/api/v1/jobs/{job.job_id}/cancel")
        self.assertEqual(resp.status_code, 409)
        self.assertEqual(resp.json()["error_code"], "JOB_CANCELLED")
        self.assertFalse(resp.json()["success"])
        # The job must still show COMPLETED, not have been overwritten.
        self.assertEqual(global_job_manager.get_job(job.job_id).status, JobStatus.COMPLETED)

    @staticmethod
    def _make_minimal_png() -> bytes:
        import struct, zlib
        width, height = 64, 64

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


if __name__ == "__main__":
    unittest.main()
