"""
Wave 5 Step 4: audit log tamper testing. Determines EXACTLY what
"append-only"/"immutable" means for this implementation — not assumed,
verified.
"""
import dataclasses
import os
import time
import unittest

os.environ["CLO3D_LLM_MODE"] = "mock"

from fastapi.testclient import TestClient
from python.api.main import app
from python.api.audit_log import AuditLog, AuditRecord, global_audit_log


class TestAuditLogTamperResistance(unittest.TestCase):
    def test_01_audit_record_is_a_frozen_dataclass_direct_mutation_raises(self):
        log = AuditLog()
        record = log.append(request_id="r1", user_id="u", workspace_id="w",
                             operation="op", resource="res", old_revision=0,
                             new_revision=1, result="SUCCESS")
        with self.assertRaises(dataclasses.FrozenInstanceError):
            record.result = "TAMPERED"

    def test_02_all_returns_a_copy_mutating_it_does_not_affect_internal_state(self):
        log = AuditLog()
        log.append(request_id="r1", user_id="u", workspace_id="w", operation="op",
                    resource="res", old_revision=0, new_revision=1, result="SUCCESS")
        records = log.all()
        records.clear()  # attacker tries to wipe history via the returned list
        records.append("forged_entry")  # or inject a fake one
        self.assertEqual(len(log.all()), 1, "mutating the returned list must not affect internal storage")
        self.assertEqual(log.all()[0].result, "SUCCESS")

    def test_03_no_public_class_method_can_update_or_delete_a_record(self):
        public_methods = [m for m in dir(AuditLog) if not m.startswith("_")]
        self.assertEqual(set(public_methods), {"append", "all", "for_workspace", "for_request"},
                          "AuditLog must expose no update/delete/clear method")

    def test_04_no_http_route_exists_to_mutate_or_delete_audit_records(self):
        """Enumerate every route in the live app and confirm none targets
        /api/v1/audit with a mutating verb."""
        audit_routes = [r for r in app.routes if getattr(r, "path", "").startswith("/api/v1/audit")]
        self.assertEqual(len(audit_routes), 1, "expected exactly one audit route")
        methods = audit_routes[0].methods
        mutating = methods & {"POST", "PUT", "PATCH", "DELETE"}
        self.assertEqual(mutating, set(), f"audit route must not accept mutating verbs, found: {methods}")

    def test_05_HONEST_LIMITATION_direct_module_access_can_bypass_append(self):
        """This is NOT a vulnerability exploitable through any public
        interface (HTTP API or AuditLog's own public methods) — it
        documents, honestly, the actual boundary of the 'append-only'
        guarantee: Python does not enforce private attributes, so code
        already running IN-PROCESS with a direct reference to the
        AuditLog instance (e.g. another module doing
        `from python.api.audit_log import global_audit_log;
        global_audit_log._records.clear()`) is not prevented by anything
        in this implementation. Recorded per Wave 5 Step 4's explicit
        instruction: 'do NOT call it immutable unless the implementation
        actually enforces that property' — application-level append-only
        is enforced against the PUBLIC surface; it is not
        process-isolation-enforced, and there is no cryptographic
        chaining. This is the honest, precise scope of the guarantee."""
        log = AuditLog()
        log.append(request_id="r1", user_id="u", workspace_id="w", operation="op",
                    resource="res", old_revision=0, new_revision=1, result="SUCCESS")
        # Demonstrating the actual boundary: in-process code with a direct
        # reference CAN reach the private list. This is expected Python
        # behavior, not a bug — but it means "immutable" must be qualified
        # as "immutable through the public API and AuditLog's own public
        # methods", not "cryptographically or process-isolation immutable".
        log._records.clear()
        self.assertEqual(len(log.all()), 0)

    def test_06_get_audit_endpoint_over_real_http_reflects_real_records_not_fabricated(self):
        with TestClient(app) as client:
            resp1 = client.post("/api/v1/agent/request", json={
                "prompt": "x", "session_id": f"audit5_{time.time_ns()}",
                "user_id": "user_dev", "workspace_id": "ws_default", "expected_revision": 0,
            })
            self.assertEqual(resp1.status_code, 200)
            audit_resp = client.get("/api/v1/audit", params={"workspace_id": "ws_default"})
            self.assertEqual(audit_resp.status_code, 200)
            records = audit_resp.json()["records"]
            self.assertTrue(any(r["operation"] == "agent.request" for r in records))


if __name__ == "__main__":
    unittest.main()
