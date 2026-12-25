"""
End-to-end tests for Persistent Garment Documents, governed AI agent tools,
human approval boundaries, undo/compare, and FastAPI persistence endpoints (Phase 10).
"""
import asyncio
import json
import os
import tempfile
import unittest
from pathlib import Path
from typing import Any, Dict, List, Optional

from fastapi.testclient import TestClient

from python.agent.langgraph_agent import LangGraphAgent
from python.agent.tool_registry import ENGINE_OPERATION, global_tool_registry
from python.api.main import app
from python.api.session_store import global_session_store
from python.cad.engine_client import EngineClient
from python.design.document_store import global_document_store
from python.jobs.job_manager import JobManager, JobStatus
from python.providers.llm_provider import LLMProvider, MockLLMProvider
from python.schemas.tool_schemas import ToolPermission
from python.workspace.workspace_model import ProjectMember, Workspace


class ScriptedProvider(LLMProvider):
    def __init__(self, steps: List[Dict[str, Any]]):
        self._steps = steps

    async def generate_plan(
        self, prompt: str, scene_snapshot: Dict[str, Any], available_tools: Optional[List[str]] = None
    ) -> List[Dict[str, Any]]:
        return self._steps


def _workspace() -> Workspace:
    ws = Workspace(workspace_id="ws_doc_test", name="Doc Test Workspace")
    ws.add_member(ProjectMember(user_id="user_admin", username="admin", role="OWNER"))
    ws.add_member(ProjectMember(user_id="user_designer", username="designer", role="DESIGNER"))
    ws.add_member(ProjectMember(user_id="user_viewer", username="viewer", role="VIEWER"))
    return ws


async def _run_agent(
    agent: LangGraphAgent,
    user_id: str,
    prompt: str = "test",
    session_id: str = "sess_doc",
    approved: bool = False,
    scene_snapshot: Optional[Dict[str, Any]] = None,
) -> Dict[str, Any]:
    return await agent.run({
        "request_id": f"req_{session_id}",
        "session_id": session_id,
        "user_id": user_id,
        "workspace_id": agent.workspace.workspace_id,
        "approved": approved,
        "user_prompt": prompt,
        "scene_revision": 1,
        "scene_snapshot": scene_snapshot or {},
    })


async def _wait_terminal(jm: JobManager, job_id: str, timeout_s: float = 120.0):
    deadline = asyncio.get_running_loop().time() + timeout_s
    while asyncio.get_running_loop().time() < deadline:
        j = jm.get_job(job_id)
        if j and j.status in (JobStatus.COMPLETED, JobStatus.FAILED, JobStatus.CANCELLED):
            return j
        await asyncio.sleep(0.05)
    raise AssertionError(f"job {job_id} did not finish within {timeout_s}s")


class TestGarmentDocumentSchemasAndPermissions(unittest.TestCase):
    def test_document_tools_registered_with_engine_bridge(self):
        expected = {
            "create_garment_document": (ToolPermission.MUTATING, False),
            "open_garment_document": (ToolPermission.MUTATING, False),
            "inspect_garment_document": (ToolPermission.READ_ONLY, False),
            "preview_garment_design_change": (ToolPermission.READ_ONLY, False),
            "apply_garment_design_change": (ToolPermission.MUTATING, True),
            "save_garment_document": (ToolPermission.MUTATING, True),
            "undo_garment_document_change": (ToolPermission.MUTATING, False),
            "compare_garment_revisions": (ToolPermission.READ_ONLY, False),
        }
        for name, (cat, req_app) in expected.items():
            td = global_tool_registry.get(name)
            self.assertIsNotNone(td, name)
            self.assertEqual(td.category, cat)
            self.assertTrue(td.has_engine_bridge and td.requires_engine)
            self.assertEqual(td.requires_approval, req_app)
            self.assertIn(name, ENGINE_OPERATION)

    def test_schema_validation_rejects_malformed_inputs(self):
        bad = [
            ("create_garment_document", {"garment_kind": "tuxedo"}),
            ("open_garment_document", {"path": ""}),
            ("preview_garment_design_change", {"param": "", "value": 0.1}),
            ("apply_garment_design_change", {"param": "waistEase"}),
        ]
        for tool, params in bad:
            ok, _, err = global_tool_registry.validate_args(tool, params)
            self.assertFalse(ok, (tool, params))
            self.assertIn("Malformed arguments", err)

    def test_mock_planner_routes_document_workflows(self):
        async def go():
            m = MockLLMProvider()
            p1 = await m.generate_plan("Create new garment document for boxer_briefs", {})
            self.assertEqual(p1[0]["tool"], "create_garment_document")
            self.assertEqual(p1[0]["params"]["garment_kind"], "boxer_briefs")

            p2 = await m.generate_plan("Preview waistDrop to 0.05", {"has_document": True})
            self.assertEqual(p2, [{"tool": "preview_garment_design_change", "params": {"param": "waistDrop", "value": 0.05}}])

            p3 = await m.generate_plan("Apply waistDrop to 0.05", {"has_document": True})
            self.assertEqual([s["tool"] for s in p3], ["preview_garment_design_change", "apply_garment_design_change"])

            p4 = await m.generate_plan("Compare document revisions", {"has_document": True})
            self.assertEqual(p4[0]["tool"], "compare_garment_revisions")

            p5 = await m.generate_plan("Undo garment change", {"has_document": True})
            self.assertEqual(p5[0]["tool"], "undo_garment_document_change")
        asyncio.run(go())


class TestGarmentDocumentEngineE2E(unittest.TestCase):
    def setUp(self):
        os.environ["CLO3D_LLM_MODE"] = "mock"
        self.engine = EngineClient()
        if not self.engine.is_available():
            self.skipTest("clo3d_engine_cli binary is not built")

    def test_create_preview_approval_apply_fit_compare_undo_save_reopen(self):
        with tempfile.TemporaryDirectory() as tmp:
            doc_path = str(Path(tmp) / "boxer_briefs_design.clo3d.json")
            sid = "e2e_doc_sess"

            async def go():
                jm = JobManager()
                ws = _workspace()

                # 1. Create document
                a_create = LangGraphAgent(
                    workspace=ws,
                    llm_provider=ScriptedProvider([{"tool": "create_garment_document",
                                                    "params": {"garment_kind": "boxer_briefs", "name": "BB Engineering Doc"}}]),
                    engine_client=self.engine,
                    job_manager=jm,
                    max_retries=0,
                )
                r1 = (await _run_agent(a_create, "user_designer", session_id=sid))["tool_results"][0]
                self.assertTrue(r1["success"] and r1["engine_executed"], r1)
                doc1 = r1["data"]["document"]
                self.assertEqual(doc1["revision"], 1)
                self.assertEqual(doc1["construction"]["fingerprint"], "40462b5dfd4e413a")
                self.assertEqual(doc1["material"]["provenanceStatus"], "ESTIMATED")
                self.assertFalse(doc1["material"]["calibrated"])
                self.assertAlmostEqual(doc1["simulation"]["collisionOffsetM"], 0.008, places=6)

                # 2. VIEWER can inspect, cannot mutate
                a_view = LangGraphAgent(
                    workspace=ws,
                    llm_provider=ScriptedProvider([{"tool": "inspect_garment_document", "params": {"include_parameters": True}}]),
                    engine_client=self.engine,
                    max_retries=0,
                )
                rv = (await _run_agent(a_view, "user_viewer", session_id=sid))["tool_results"][0]
                self.assertTrue(rv["success"] and rv["engine_executed"])
                self.assertGreater(len(rv["data"]["parameters"]), 10)

                a_view_mut = LangGraphAgent(
                    workspace=ws,
                    llm_provider=ScriptedProvider([{"tool": "create_garment_document", "params": {"garment_kind": "briefs"}}]),
                    engine_client=self.engine,
                    max_retries=0,
                )
                rvm = (await _run_agent(a_view_mut, "user_viewer", session_id=sid))["tool_results"][0]
                self.assertFalse(rvm["success"])
                self.assertEqual(rvm["error_code"], "FORBIDDEN")

                # 3. Preview change + reject out-of-range without clamping + require approval before apply
                a_oob = LangGraphAgent(
                    workspace=ws,
                    llm_provider=ScriptedProvider([{"tool": "preview_garment_design_change",
                                                    "params": {"param": "waistEase", "value": 0.99}}]),
                    engine_client=self.engine,
                    max_retries=0,
                )
                roob = (await _run_agent(a_oob, "user_designer", session_id=sid))["tool_results"][0]
                self.assertFalse(roob["success"])
                self.assertEqual(roob["error_code"], "OUT_OF_RANGE")

                # Protected 8mm collisionOffsetM cannot be altered
                a_col = LangGraphAgent(
                    workspace=ws,
                    llm_provider=ScriptedProvider([{"tool": "preview_garment_design_change",
                                                    "params": {"param": "collisionOffsetM", "value": 0.002}}]),
                    engine_client=self.engine,
                    max_retries=0,
                )
                rcol = (await _run_agent(a_col, "user_designer", session_id=sid))["tool_results"][0]
                self.assertFalse(rcol["success"])
                self.assertEqual(rcol["error_code"], "OUT_OF_RANGE")

                # Unapproved preview+apply -> preview passes, apply blocked by APPROVAL_REQUIRED
                a_change = LangGraphAgent(
                    workspace=ws,
                    llm_provider=ScriptedProvider([
                        {"tool": "preview_garment_design_change", "params": {"param": "inseam", "value": 0.16}},
                        {"tool": "apply_garment_design_change", "params": {"param": "inseam", "value": 0.16}},
                    ]),
                    engine_client=self.engine,
                    max_retries=0,
                )
                res_unapproved = await _run_agent(a_change, "user_designer", session_id=sid, approved=False)
                self.assertTrue(res_unapproved["tool_results"][0]["success"])
                self.assertTrue(res_unapproved["tool_results"][0]["data"]["dry_run"])
                self.assertFalse(res_unapproved["tool_results"][1]["success"])
                self.assertEqual(res_unapproved["tool_results"][1]["error_code"], "APPROVAL_REQUIRED")
                self.assertEqual(global_document_store.get_document(ws.workspace_id, sid)["revision"], 1)

                # Approved apply -> mutates to revision 2 + rebuilds deterministic geometry
                res_approved = await _run_agent(a_change, "user_designer", session_id=sid, approved=True)
                app_res = res_approved["tool_results"][1]
                self.assertTrue(app_res["success"] and app_res["engine_executed"], app_res)
                self.assertEqual(app_res["data"]["before_revision"], 1)
                self.assertEqual(app_res["data"]["after_revision"], 2)
                self.assertNotEqual(app_res["data"]["after_fingerprint"], "40462b5dfd4e413a")

                # 4. Run real C++ fit job on active session document
                a_fit = LangGraphAgent(
                    workspace=ws,
                    llm_provider=ScriptedProvider([{"tool": "fit_garment_on_avatar", "params": {"use_active_document": True}}]),
                    engine_client=self.engine,
                    job_manager=jm,
                    max_retries=0,
                )
                rfit = (await _run_agent(a_fit, "user_designer", session_id=sid))["tool_results"][0]
                self.assertTrue(rfit["success"] and rfit["dispatched_to_job"])
                job = await _wait_terminal(jm, rfit["job_id"])
                self.assertEqual(job.status, JobStatus.COMPLETED)
                self.assertTrue(job.result["engine_executed"])
                self.assertEqual(job.result["data"]["document_revision"], 2)
                fit_data = job.result["data"]["fit"]
                self.assertTrue(fit_data["finite"])
                self.assertEqual(fit_data["penetrating"], 0)
                self.assertLess(fit_data["seam_gap_max_mm"], 4.0)
                self.assertEqual(fit_data["fingerprint"], app_res["data"]["after_fingerprint"])
                self.assertIsInstance(fit_data["fit_check_pass"], bool)

                # 5. Compare revisions (rev 1 in undo_stack vs current rev 2)
                a_cmp = LangGraphAgent(
                    workspace=ws,
                    llm_provider=ScriptedProvider([{"tool": "compare_garment_revisions", "params": {}}]),
                    engine_client=self.engine,
                    max_retries=0,
                )
                rcmp = (await _run_agent(a_cmp, "user_designer", session_id=sid))["tool_results"][0]
                self.assertTrue(rcmp["success"])
                self.assertEqual(rcmp["data"]["before_revision"], 1)
                self.assertEqual(rcmp["data"]["after_revision"], 2)
                self.assertTrue(any(d["param"] == "inseam" for d in rcmp["data"]["parameter_diffs"]))

                # 6. Undo back to revision 1
                a_undo = LangGraphAgent(
                    workspace=ws,
                    llm_provider=ScriptedProvider([{"tool": "undo_garment_document_change", "params": {}}]),
                    engine_client=self.engine,
                    max_retries=0,
                )
                rundo = (await _run_agent(a_undo, "user_designer", session_id=sid))["tool_results"][0]
                self.assertTrue(rundo["success"])
                self.assertEqual(rundo["data"]["restored_revision"], 1)
                self.assertEqual(global_document_store.get_document(ws.workspace_id, sid)["construction"]["fingerprint"],
                                 "40462b5dfd4e413a")

                # 7. Re-apply edit, test save approval boundary, then save & reopen cleanly
                await _run_agent(a_change, "user_designer", session_id=sid, approved=True)
                a_save = LangGraphAgent(
                    workspace=ws,
                    llm_provider=ScriptedProvider([{"tool": "save_garment_document", "params": {"path": doc_path}}]),
                    engine_client=self.engine,
                    max_retries=0,
                )
                rs_no = (await _run_agent(a_save, "user_designer", session_id=sid, approved=False))["tool_results"][0]
                self.assertFalse(rs_no["success"])
                self.assertEqual(rs_no["error_code"], "APPROVAL_REQUIRED")

                rs_yes = (await _run_agent(a_save, "user_designer", session_id=sid, approved=True))["tool_results"][0]
                self.assertTrue(rs_yes["success"])
                self.assertTrue(Path(doc_path).is_file())
                tmp_leftovers = [f for f in Path(tmp).iterdir() if ".tmp." in f.name]
                self.assertEqual(tmp_leftovers, [])

                a_open = LangGraphAgent(
                    workspace=ws,
                    llm_provider=ScriptedProvider([{"tool": "open_garment_document", "params": {"path": doc_path}}]),
                    engine_client=self.engine,
                    max_retries=0,
                )
                ro = (await _run_agent(a_open, "user_designer", session_id=sid + "_reopen"))["tool_results"][0]
                self.assertTrue(ro["success"])
                self.assertEqual(ro["data"]["document"]["documentId"], doc1["documentId"])
                self.assertEqual(ro["data"]["document"]["revision"], 2)
                self.assertAlmostEqual(ro["data"]["document"]["style"]["inseam"], 0.16, places=5)

                # 8. Legacy ProjectFile schemaVersion 1 migration
                v1_path = str(Path(tmp) / "legacy.clo3d")
                Path(v1_path).write_text(json.dumps({"schemaVersion": 1, "name": "Legacy Tee"}), encoding="utf-8")
                a_v1 = LangGraphAgent(
                    workspace=ws,
                    llm_provider=ScriptedProvider([{"tool": "open_garment_document", "params": {"path": v1_path}}]),
                    engine_client=self.engine,
                    max_retries=0,
                )
                rv1 = (await _run_agent(a_v1, "user_designer", session_id=sid + "_v1"))["tool_results"][0]
                self.assertTrue(rv1["success"])
                self.assertTrue(rv1["data"]["migrated_from_v1"])
                self.assertEqual(rv1["data"]["document"]["schemaVersion"], 4)  # v1 migrates to the current schema (4 since phase 12)
                self.assertEqual(rv1["data"]["document"]["garmentKind"], "setin_tee")

            asyncio.run(go())


class TestGarmentDocumentFastAPIE2E(unittest.TestCase):
    def setUp(self):
        os.environ["CLO3D_LLM_MODE"] = "mock"
        if not EngineClient().is_available():
            self.skipTest("clo3d_engine_cli binary is not built")

    def test_fastapi_document_lifecycle_and_audit(self):
        client = TestClient(app)
        sess = "http_doc_e2e_sess"
        with tempfile.TemporaryDirectory() as tmp:
            doc_path = str(Path(tmp) / "http_briefs.clo3d.json")

            # Create document
            r = client.post("/api/v1/documents/create", json={
                "garment_kind": "briefs",
                "name": "HTTP Test Briefs",
                "workspace_id": "ws_default",
                "session_id": sess,
                "user_id": "user_admin",
            })
            self.assertEqual(r.status_code, 200, r.text)
            doc_id = r.json()["document"]["documentId"]

            # Inspect active endpoint
            r_act = client.get(f"/api/v1/documents/active?workspace_id=ws_default&session_id={sess}&user_id=user_admin")
            self.assertEqual(r_act.status_code, 200)
            self.assertEqual(r_act.json()["summary"]["document_id"], doc_id)

            # Agent request: unapproved parameter change blocked by APPROVAL_REQUIRED
            rev = global_session_store.current_revision(sess) or 0
            r_un = client.post("/api/v1/agent/request", json={
                "prompt": "Apply waistDrop to 0.06",
                "session_id": sess,
                "user_id": "user_admin",
                "workspace_id": "ws_default",
                "expected_revision": rev,
                "approved": False,
            })
            self.assertEqual(r_un.status_code, 200, r_un.text)
            tr_un = r_un.json()["tool_results"]
            self.assertEqual(tr_un[1]["error_code"], "APPROVAL_REQUIRED")

            # Approved change succeeds
            rev = r_un.json()["current_revision"]
            r_ok = client.post("/api/v1/agent/request", json={
                "prompt": "Apply waistDrop to 0.06",
                "session_id": sess,
                "user_id": "user_admin",
                "workspace_id": "ws_default",
                "expected_revision": rev,
                "approved": True,
            })
            self.assertEqual(r_ok.status_code, 200, r_ok.text)
            self.assertTrue(r_ok.json()["tool_results"][1]["success"])

            # Save requires approval (409 when false, 200 when true)
            r_sv_no = client.post("/api/v1/documents/save", json={
                "path": doc_path, "workspace_id": "ws_default", "session_id": sess, "user_id": "user_admin", "approved": False
            })
            self.assertEqual(r_sv_no.status_code, 409)

            r_sv_ok = client.post("/api/v1/documents/save", json={
                "path": doc_path, "workspace_id": "ws_default", "session_id": sess, "user_id": "user_admin", "approved": True
            })
            self.assertEqual(r_sv_ok.status_code, 200, r_sv_ok.text)
            self.assertTrue(Path(doc_path).is_file())

            # Revisions & undo & open
            r_rev = client.get(f"/api/v1/documents/revisions?workspace_id=ws_default&session_id={sess}&user_id=user_admin")
            self.assertEqual(r_rev.status_code, 200)
            self.assertEqual(r_rev.json()["revision"], 2)

            r_undo = client.post("/api/v1/documents/undo", json={
                "save": False, "workspace_id": "ws_default", "session_id": sess, "user_id": "user_admin"
            })
            self.assertEqual(r_undo.status_code, 200)
            self.assertEqual(r_undo.json()["restored_document"]["revision"], 1)

            r_open = client.post("/api/v1/documents/open", json={
                "path": doc_path, "workspace_id": "ws_default", "session_id": sess + "_open", "user_id": "user_admin"
            })
            self.assertEqual(r_open.status_code, 200)
            self.assertEqual(r_open.json()["document"]["documentId"], doc_id)
            self.assertEqual(r_open.json()["document"]["revision"], 2)


if __name__ == "__main__":
    unittest.main()
