"""
Real end-to-end test of generic LONG_RUNNING tool -> JobManager dispatch
(Phase 27 Wave 4, Phase 2). Proves LONG_RUNNING tools do NOT execute
synchronously inline — they must be dispatched into JobManager with a
real, observable job_id, correct workspace/user context, and real
cooperative cancellation, all reachable only through the live HTTP API
(not a unit-level shortcut).
"""
import asyncio
import os
import time
import unittest

os.environ["CLO3D_LLM_MODE"] = "mock"

from fastapi.testclient import TestClient
from python.api.main import app
from python.jobs.job_manager import global_job_manager, JobStatus


class TestLongRunningJobDispatch(unittest.TestCase):
    def setUp(self):
        self._client_cm = TestClient(app)
        self.client = self._client_cm.__enter__()
        self.addCleanup(lambda: self._client_cm.__exit__(None, None, None))

    def _req(self, **overrides):
        body = {
            "prompt": "simulate the garment",
            "session_id": f"lr_test_{time.time_ns()}",
            "user_id": "user_dev",
            "workspace_id": "ws_default",
            "expected_revision": 0,
        }
        body.update(overrides)
        return body

    def test_01_authorized_long_running_tool_creates_a_real_job_not_synchronous_execution(self):
        resp = self.client.post("/api/v1/agent/request", json=self._req())
        self.assertEqual(resp.status_code, 200)
        body = resp.json()

        by_tool = {r["tool"]: r for r in body["tool_results"]}
        self.assertIn("simulate_garment", by_tool)
        sim_result = by_tool["simulate_garment"]

        # The critical assertion: this must NOT look like a synchronous
        # "engine_executed" result — it must be a real job dispatch.
        self.assertTrue(sim_result.get("dispatched_to_job"))
        self.assertIn("job_id", sim_result)
        job_id = sim_result["job_id"]

        # The job must be real and independently queryable via HTTP,
        # scoped to the correct workspace.
        job_resp = self.client.get(f"/api/v1/jobs/{job_id}", params={"workspace_id": "ws_default"})
        self.assertEqual(job_resp.status_code, 200)
        job_data = job_resp.json()
        self.assertEqual(job_data["tool_name"], "simulate_garment")
        self.assertEqual(job_data["workspace_id"], "ws_default")
        self.assertEqual(job_data["user_id"], "user_dev")
        self.assertIn(job_data["status"], ["QUEUED", "RUNNING"])

    def test_02_unauthorized_user_creates_no_job(self):
        jobs_before = len(global_job_manager.jobs)
        resp = self.client.post("/api/v1/agent/request", json=self._req(
            session_id=f"lr_unauth_{time.time_ns()}", user_id="user_totally_unknown"))
        self.assertEqual(resp.status_code, 403)
        jobs_after = len(global_job_manager.jobs)
        self.assertEqual(jobs_before, jobs_after, "an unauthorized request must not create any job")

    def test_03_viewer_role_cannot_dispatch_long_running_tool(self):
        jobs_before = len(global_job_manager.jobs)
        resp = self.client.post("/api/v1/agent/request", json=self._req(
            session_id=f"lr_viewer_{time.time_ns()}", user_id="user_viewer"))
        self.assertEqual(resp.status_code, 200)
        body = resp.json()
        by_tool = {r["tool"]: r for r in body["tool_results"]}
        self.assertFalse(by_tool["simulate_garment"]["success"])
        self.assertEqual(by_tool["simulate_garment"]["error_code"], "FORBIDDEN")
        jobs_after = len(global_job_manager.jobs)
        self.assertEqual(jobs_before, jobs_after, "a FORBIDDEN tool step must not create any job")

    def test_04_stale_revision_creates_no_job(self):
        session_id = f"lr_stale_{time.time_ns()}"
        # First request establishes revision 0 -> 1.
        r1 = self.client.post("/api/v1/agent/request", json=self._req(session_id=session_id, expected_revision=0))
        self.assertEqual(r1.status_code, 200)

        jobs_before = len(global_job_manager.jobs)
        # Stale replay.
        r2 = self.client.post("/api/v1/agent/request", json=self._req(session_id=session_id, expected_revision=0))
        self.assertEqual(r2.status_code, 409)
        jobs_after = len(global_job_manager.jobs)
        self.assertEqual(jobs_before, jobs_after, "a stale-revision-rejected request must not create any job")

    def test_05_long_running_job_cancellation_propagates_over_real_http(self):
        resp = self.client.post("/api/v1/agent/request", json=self._req(session_id=f"lr_cancel_{time.time_ns()}"))
        by_tool = {r["tool"]: r for r in resp.json()["tool_results"]}
        job_id = by_tool["simulate_garment"]["job_id"]

        cancel_resp = self.client.post(f"/api/v1/jobs/{job_id}/cancel", params={"workspace_id": "ws_default"})
        self.assertEqual(cancel_resp.status_code, 200)
        self.assertEqual(cancel_resp.json()["status"], "CANCELLING")

        asyncio.run(asyncio.sleep(0.3))

        final = self.client.get(f"/api/v1/jobs/{job_id}", params={"workspace_id": "ws_default"})
        self.assertEqual(final.json()["status"], "CANCELLED")

        # Progress must never have been fabricated: real job.progress
        # value must be 0.0 the whole time (indeterminate — no total_units
        # was ever reported), never a fake incrementing percentage.
        self.assertEqual(final.json()["progress"], 0.0)

    def test_06_job_cannot_cross_workspace_boundary(self):
        resp = self.client.post("/api/v1/agent/request", json=self._req(session_id=f"lr_boundary_{time.time_ns()}"))
        by_tool = {r["tool"]: r for r in resp.json()["tool_results"]}
        job_id = by_tool["simulate_garment"]["job_id"]

        # Register a second workspace with a different member so we have a
        # genuinely different, valid workspace_id to attempt cross-access with.
        from python.workspace.workspace_model import Workspace, ProjectMember
        from python.api.session_store import global_workspace_registry
        other_ws = Workspace("ws_other_boundary_test", "Other Workspace")
        other_ws.add_member(ProjectMember("user_dev", "Dev", "DESIGNER"))
        global_workspace_registry.register(other_ws)

        cross_resp = self.client.get(f"/api/v1/jobs/{job_id}", params={"workspace_id": "ws_other_boundary_test"})
        self.assertEqual(cross_resp.status_code, 403)
        self.assertEqual(cross_resp.json()["error_code"], "AUTHORIZATION_ERROR")

        cross_cancel = self.client.post(f"/api/v1/jobs/{job_id}/cancel", params={"workspace_id": "ws_other_boundary_test"})
        self.assertEqual(cross_cancel.status_code, 403)


if __name__ == "__main__":
    unittest.main()
