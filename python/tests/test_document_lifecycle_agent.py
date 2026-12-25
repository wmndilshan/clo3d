"""
Document lifecycle safeguards of the agent / API session document (Phase 14; PHASE_14_IMPLEMENTATION_REPORT.md).

The engine is replaced by a stand-in that returns documents immediately or holds a call at a known point, so every
interleaving is exact (no sleeps, no engine binary). The agent, tool registry, store and endpoints are the real ones.
"""
import asyncio
import unittest
import uuid
from typing import Any, Dict, List, Optional
from unittest import mock

from fastapi.testclient import TestClient

from python.agent.langgraph_agent import LangGraphAgent
from python.api.main import app
from python.design.document_store import DocumentConflictError, DocumentStore, global_document_store
from python.jobs.job_manager import JobManager
from python.providers.llm_provider import LLMProvider
from python.workspace.workspace_model import ProjectMember, Workspace

WS = "ws_lifecycle"


def _doc(name: str, revision: int = 1) -> Dict[str, Any]:
    return {"documentId": f"id-{name}", "name": name, "garmentKind": "jeans", "revision": revision, "metadata": {}}


class HoldingEngine:
    """Answers document operations; with `hold`, a call waits there until `release` is set."""

    def __init__(self, hold: bool = False):
        self.calls: List[str] = []
        self.hold = hold
        self.arrived = asyncio.Event()
        self.release = asyncio.Event()

    def is_available(self) -> bool:
        return True

    async def execute_tool(self, name: str, params: Dict[str, Any], **_: Any) -> Dict[str, Any]:
        self.calls.append(name)
        if self.hold:
            self.arrived.set()
            await self.release.wait()
        if name == "document_create":
            data = {"document": _doc(params.get("name") or "created"), "saved_path": params.get("save_path", "")}
        elif name == "document_load":
            data = {"document": _doc("opened")}
        elif name == "document_save":
            data = {"document": params["document"]}
        elif name == "document_apply_command":
            data = {"document": {**params["document"], "revision": params["document"]["revision"] + 1}}
        else:
            data = {"document": params.get("document")}
        return {"success": True, "data": data}


class Plan(LLMProvider):
    def __init__(self, steps: List[Dict[str, Any]]):
        self._steps = steps

    async def generate_plan(self, prompt: str, scene_snapshot: Dict[str, Any],
                            available_tools: Optional[List[str]] = None) -> List[Dict[str, Any]]:
        return self._steps


async def _turn(engine: HoldingEngine, sid: str, tool: str, params: Dict[str, Any], approved: bool = False) -> Dict[str, Any]:
    ws = Workspace(workspace_id=WS, name="Lifecycle")
    ws.add_member(ProjectMember(user_id="user_designer", username="designer", role="DESIGNER"))
    agent = LangGraphAgent(workspace=ws, llm_provider=Plan([{"tool": tool, "params": params}]), engine_client=engine,
                           job_manager=JobManager())
    out = await agent.run({"request_id": f"r_{sid}", "session_id": sid, "user_id": "user_designer", "workspace_id": WS,
                           "approved": approved, "user_prompt": "test", "scene_revision": 1, "scene_snapshot": {}})
    return out["tool_results"][0]


async def _arrived(engine: HoldingEngine, task: "asyncio.Task") -> None:
    """Until the held call is reached; a turn that ends without reaching the engine fails the test instead of hanging."""
    arrived = asyncio.ensure_future(engine.arrived.wait())
    await asyncio.wait({arrived, task}, return_when=asyncio.FIRST_COMPLETED)
    if not engine.arrived.is_set():
        arrived.cancel()
        raise AssertionError(f"the engine was not called: {task.result()}")


def _dirty_session() -> str:
    """A session document with one saved-worthy edit and an undo step."""
    sid = f"s_{uuid.uuid4().hex[:8]}"
    global_document_store.set_document(WS, sid, _doc("mine", 1), push_undo=False, dirty=False)
    global_document_store.set_document(WS, sid, _doc("mine", 2), push_undo=True, dirty=True)
    return sid


REPLACEMENTS = [("create_garment_document", {"garment_kind": "jeans", "name": "other"}), ("open_garment_document", {"path": "other.clo3d.json"})]


class TestAgentReplacementGuard(unittest.TestCase):
    def test_dirty_document_is_not_replaced_without_an_approved_decision(self):
        async def run():
            for tool, params in REPLACEMENTS:
                with self.subTest(tool=tool):
                    sid = _dirty_session()
                    before = global_document_store.get(WS, sid)
                    eng = HoldingEngine()
                    for approved in (False, True):   # approval alone does not mean "discard"
                        r = await _turn(eng, sid, tool, params, approved=approved)
                        self.assertFalse(r["success"])
                        self.assertEqual(r["error_code"], "UNSAVED_CHANGES")
                    r = await _turn(eng, sid, tool, {**params, "discard_unsaved": True})   # the planner cannot decide it alone
                    self.assertEqual(r["error_code"], "APPROVAL_REQUIRED")
                    self.assertEqual(eng.calls, [])
                    self.assertEqual(global_document_store.get(WS, sid), before)
                    r = await _turn(eng, sid, tool, {**params, "discard_unsaved": True}, approved=True)
                    self.assertTrue(r["success"], r)
                    self.assertNotEqual(global_document_store.get_document(WS, sid)["name"], "mine")
        asyncio.run(run())

    def test_clean_document_is_replaced_without_a_question(self):
        async def run():
            for tool, params in REPLACEMENTS:
                sid = f"s_{uuid.uuid4().hex[:8]}"
                global_document_store.set_document(WS, sid, _doc("saved"), push_undo=False, dirty=False)
                self.assertTrue((await _turn(HoldingEngine(), sid, tool, params))["success"])
        asyncio.run(run())

    def test_edit_during_a_replacement_wins(self):
        async def run():
            for tool, params in REPLACEMENTS:
                with self.subTest(tool=tool):
                    sid = f"s_{uuid.uuid4().hex[:8]}"
                    global_document_store.set_document(WS, sid, _doc("mine", 1), push_undo=False, dirty=False)
                    eng = HoldingEngine(hold=True)
                    task = asyncio.create_task(_turn(eng, sid, tool, params))
                    await _arrived(eng, task)
                    global_document_store.set_document(WS, sid, _doc("mine", 2), dirty=True)
                    eng.release.set()
                    r = await task
                    self.assertEqual(r["error_code"], "DOCUMENT_CHANGED")
                    st = global_document_store.get(WS, sid)
                    self.assertEqual((st.document["name"], st.document["revision"], st.dirty), ("mine", 2, True))
        asyncio.run(run())

    def test_edit_during_a_save_stays_unsaved(self):
        async def run():
            sid = _dirty_session()
            eng = HoldingEngine(hold=True)
            task = asyncio.create_task(_turn(eng, sid, "save_garment_document", {"path": "x.clo3d.json"}, approved=True))
            await _arrived(eng, task)
            global_document_store.set_document(WS, sid, _doc("mine", 3), dirty=True)
            eng.release.set()
            r = await task
            self.assertTrue(r["success"], r)
            self.assertTrue(r["data"]["newer_changes_unsaved"])
            self.assertTrue(global_document_store.get(WS, sid).dirty)
        asyncio.run(run())

    def test_result_computed_from_an_older_state_is_not_applied(self):
        async def run():
            sid = _dirty_session()
            eng = HoldingEngine(hold=True)
            task = asyncio.create_task(_turn(eng, sid, "apply_design_command",
                                             {"commands": [{"op": "set_scene", "camera": "front"}]}, approved=True))
            await _arrived(eng, task)
            global_document_store.set_document(WS, sid, _doc("mine", 7), dirty=True)
            eng.release.set()
            self.assertEqual((await task)["error_code"], "DOCUMENT_CHANGED")
            self.assertEqual(global_document_store.get_document(WS, sid)["revision"], 7)
        asyncio.run(run())


class TestDocumentEndpointsGuard(unittest.TestCase):
    def test_create_and_open_refuse_unsaved_changes(self):
        for path, body in (("create", {"garment_kind": "jeans"}), ("open", {"path": "other.clo3d.json"})):
            with self.subTest(endpoint=path), mock.patch("python.api.main.global_engine_client", HoldingEngine()):
                sid = f"api_{uuid.uuid4().hex[:8]}"
                global_document_store.set_document("ws_default", sid, _doc("mine", 2), dirty=True)
                body = {**body, "session_id": sid}
                r = TestClient(app).post(f"/api/v1/documents/{path}", json=body)
                self.assertEqual(r.status_code, 409)
                self.assertIn("UNSAVED_CHANGES", r.text)
                self.assertEqual(global_document_store.get_document("ws_default", sid)["name"], "mine")
                r = TestClient(app).post(f"/api/v1/documents/{path}", json={**body, "discard_unsaved": True})
                self.assertEqual(r.status_code, 200, r.text)


class TestStoreVersions(unittest.TestCase):
    def test_every_state_change_is_a_new_version_and_stale_ones_are_refused(self):
        s = DocumentStore()
        s.set_document("w", "s", _doc("a", 1))
        v = s.version("w", "s")
        s.set_document("w", "s", _doc("a", 2), expected_version=v)
        for call in (lambda: s.set_document("w", "s", _doc("b"), expected_version=v), lambda: s.undo("w", "s", expected_version=v)):
            with self.assertRaises(DocumentConflictError):
                call()
        self.assertEqual(s.get_document("w", "s")["revision"], 2)
        self.assertTrue(s.mark_saved("w", "s", "p", expected_version=v).dirty)
        self.assertFalse(s.mark_saved("w", "s", "p", expected_version=s.version("w", "s")).dirty)
        s.undo("w", "s")
        s.redo("w", "s")
        self.assertEqual(s.version("w", "s"), 4)


if __name__ == "__main__":
    unittest.main()
