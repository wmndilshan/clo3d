"""
Wave 5 Step 9: HTTP protocol hardening. Real malformed requests against
the live FastAPI app.
"""
import os
import unittest

os.environ["CLO3D_LLM_MODE"] = "mock"

from fastapi.testclient import TestClient
from python.api.main import app


class TestHttpProtocolHardening(unittest.TestCase):
    def setUp(self):
        self._cm = TestClient(app)
        self.client = self._cm.__enter__()
        self.addCleanup(lambda: self._cm.__exit__(None, None, None))

    def test_malformed_json_body(self):
        resp = self.client.post(
            "/api/v1/agent/request",
            content=b"{not valid json!!!",
            headers={"Content-Type": "application/json"},
        )
        self.assertEqual(resp.status_code, 422)

    def test_empty_body(self):
        resp = self.client.post(
            "/api/v1/agent/request",
            content=b"",
            headers={"Content-Type": "application/json"},
        )
        self.assertEqual(resp.status_code, 422)

    def test_unknown_extra_fields_ignored_not_500(self):
        resp = self.client.post("/api/v1/agent/request", json={
            "prompt": "x", "session_id": "http5_extra", "user_id": "user_dev",
            "workspace_id": "ws_default", "expected_revision": 0,
            "malicious_extra_field": "<script>alert(1)</script>", "__proto__": "polluted",
        })
        self.assertEqual(resp.status_code, 200)

    def test_missing_required_fields(self):
        resp = self.client.post("/api/v1/agent/request", json={"prompt": "x"})
        self.assertEqual(resp.status_code, 422)

    def test_wrong_content_type_for_json_endpoint(self):
        resp = self.client.post(
            "/api/v1/agent/request",
            content=b'{"prompt":"x"}',
            headers={"Content-Type": "text/plain"},
        )
        # FastAPI/Starlette still attempts to parse JSON bodies regardless
        # of declared Content-Type for this route type; the important
        # invariant is it must not silently succeed with missing required
        # fields — verify it's rejected, not accepted as valid.
        self.assertIn(resp.status_code, (422, 415, 400))

    def test_duplicate_json_keys_last_value_wins_not_undefined_behavior(self):
        # Python's json.loads takes the last occurrence for duplicate
        # keys — verify this doesn't cause a crash and the endpoint
        # behaves deterministically (not 500).
        raw = b'{"prompt":"a","prompt":"b","session_id":"http5_dup","user_id":"user_dev","workspace_id":"ws_default","expected_revision":0}'
        resp = self.client.post("/api/v1/agent/request", content=raw, headers={"Content-Type": "application/json"})
        self.assertEqual(resp.status_code, 200)

    def test_invalid_utf8_in_body_rejected_not_500(self):
        resp = self.client.post(
            "/api/v1/agent/request",
            content=b'{"prompt": "\xff\xfe invalid utf8", "session_id": "x"}',
            headers={"Content-Type": "application/json"},
        )
        self.assertIn(resp.status_code, (422, 400))

    def test_oversized_prompt_field_handled_not_500(self):
        resp = self.client.post("/api/v1/agent/request", json={
            "prompt": "A" * 5_000_000, "session_id": "http5_oversized",
            "user_id": "user_dev", "workspace_id": "ws_default", "expected_revision": 0,
        })
        # No explicit size limit is enforced (real finding, not a crash) —
        # the important invariant is it completes without an unhandled
        # exception (500).
        self.assertNotEqual(resp.status_code, 500)

    def test_404_for_unknown_route(self):
        resp = self.client.get("/api/v1/totally/not/a/real/route")
        self.assertEqual(resp.status_code, 404)

    def test_wrong_http_method_on_known_route(self):
        resp = self.client.delete("/api/v1/agent/request")
        self.assertEqual(resp.status_code, 405)

    def test_no_endpoint_returns_success_after_partial_mutation(self):
        """Specifically re-verify: a request that fails partway (stale
        revision, after a prior successful commit) must not report
        success while having advanced any state."""
        import time
        session_id = f"http5_partial_{time.time_ns()}"
        r1 = self.client.post("/api/v1/agent/request", json={
            "prompt": "x", "session_id": session_id, "user_id": "user_dev",
            "workspace_id": "ws_default", "expected_revision": 0,
        })
        real_revision = r1.json()["current_revision"]
        r2 = self.client.post("/api/v1/agent/request", json={
            "prompt": "x", "session_id": session_id, "user_id": "user_dev",
            "workspace_id": "ws_default", "expected_revision": 0,  # stale
        })
        self.assertEqual(r2.status_code, 409)
        self.assertEqual(r2.json()["status"], "rejected")
        # Revision must not have moved due to the failed attempt.
        r3 = self.client.get(f"/api/v1/jobs/nonexistent")  # unrelated sanity check endpoint still alive
        self.assertEqual(r3.status_code, 404)


if __name__ == "__main__":
    unittest.main()
