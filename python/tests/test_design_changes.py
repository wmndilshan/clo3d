"""Changing a designed garment through the assistant (Phase 19): a planner names what changes; the rest of the design and the
approval step are not its business."""
import asyncio
import unittest

from python.agent.design_changes import expand, planner_view, scene_designs
from python.agent.langgraph_agent import LangGraphAgent
from python.agent.tool_registry import global_tool_registry
from python.jobs.job_manager import JobManager
from python.tests.test_garment_designer import Scripted
from python.workspace.workspace_model import ProjectMember, Workspace

_TROUSERS = {"type": "trousers", "inseam": 0.75, "waist_finish": "band", "closure": "zip_front", "edited": False}
_TOP = {"type": "top", "sleeve_left": "short", "sleeve_right": "short"}


class Recorder:
    binary_path = "scripted"

    def __init__(self):
        self.calls = []

    def is_available(self):
        return True

    async def execute_tool(self, name, params=None, **kw):
        self.calls.append((name, params))
        return {"success": True, "data": {}}


def _run(steps, scene, approved=False):
    ws = Workspace(workspace_id="ws_changes", name="Design")
    ws.add_member(ProjectMember(user_id="designer", username="designer", role="DESIGNER"))
    planner, engine = Scripted(steps), Recorder()
    agent = LangGraphAgent(workspace=ws, llm_provider=planner, engine_client=engine, job_manager=JobManager(), max_retries=0)
    out = asyncio.run(agent.run({"request_id": "r", "session_id": "changes", "user_id": "designer", "workspace_id": "ws_changes", "approved": approved,
                                 "user_prompt": "make the legs slimmer", "scene_revision": 1, "scene_snapshot": scene}))
    return out, engine


class TestDesignChanges(unittest.TestCase):
    def test_what_a_planner_sees(self):
        tools = list(global_tool_registry.list_tools())
        scene, shown = planner_view({"document_path": "a.json", "design": _TROUSERS}, {"": _TROUSERS}, tools)
        self.assertEqual(scene["design"]["leg_ease"], 0.50)   # the value in effect, though the design does not say it
        self.assertNotIn("edited", scene["design"])
        self.assertIn("change_garment", shown)
        self.assertNotIn("apply_garment_design_change", shown)   # for template documents
        scene, shown = planner_view({}, {}, tools)
        self.assertNotIn("change_garment", shown)
        self.assertIn("apply_garment_design_change", shown)

    def test_expand(self):
        steps = expand({"changes": {"leg_shape": "slim"}}, {"": _TROUSERS}, "a.json", "slimmer")
        self.assertEqual([s["tool"] for s in steps], ["preview_design_command", "apply_design_command"])
        design = steps[1]["params"]["commands"][0]["design"]
        self.assertEqual((design["leg_shape"], design["waist_finish"], design["closure"]), ("slim", "band", "zip_front"))   # nothing is lost
        both = {"g1": _TROUSERS, "g2": _TOP}
        cmd = expand({"garment": "g2", "changes": {"sleeve_left": "long"}}, both, None, "")[0]["params"]["commands"][0]
        self.assertEqual((cmd["op"], cmd["instance"], cmd["command"]["design"]["sleeve_right"]), ("garment_command", "g2", "short"))
        for params, designs in (({"changes": {"leg_shape": "slim"}}, {}), ({"changes": {"leg_shape": "slim"}}, both), ({"changes": {"neckline": "v"}}, {"": _TROUSERS})):
            with self.assertRaises(ValueError):
                expand(params, designs, None, "")

    def test_designs_come_from_the_open_document(self):
        doc = {"documentId": "d1", "garmentKind": "pattern", "pattern": {"design": _TOP}}
        self.assertEqual(scene_designs({}, doc), {"": _TOP})
        self.assertEqual(scene_designs({"document_id": "another"}, doc), {})
        self.assertEqual(scene_designs({"designs": {"g1": _TOP}}, doc), {"g1": _TOP})

    def test_needs_approval(self):
        step = [{"tool": "change_garment", "params": {"changes": {"leg_shape": "slim"}}}]
        scene = {"document_path": "a.clo3d.json", "design": _TROUSERS}
        out, engine = _run(step, scene)
        self.assertEqual([c[1].get("dry_run") for c in engine.calls], [True])   # the preview only
        self.assertEqual([r.get("error_code") for r in out["tool_results"]], [None, "APPROVAL_REQUIRED"])
        out, engine = _run(step, scene, approved=True)
        self.assertFalse(engine.calls[-1][1].get("dry_run"))

    def test_approval_applies_what_was_shown(self):
        def ask(ease):
            return [{"tool": "change_garment", "params": {"changes": {"waist_ease": ease}}}]
        def applied(engine):
            return engine.calls[-1][1]["commands"][0]["design"]["waist_ease"]
        scene = {"document_path": "b.clo3d.json", "document_id": "d", "document_revision": 3, "design": _TROUSERS}
        _run(ask(0.10), scene)
        self.assertEqual(applied(_run(ask(0.20), scene, approved=True)[1]), 0.10)   # the model answers differently the second time
        self.assertEqual(applied(_run(ask(0.20), scene, approved=True)[1]), 0.20)   # an approval is used once
        _run(ask(0.10), scene)
        self.assertEqual(applied(_run(ask(0.20), {**scene, "document_revision": 4}, approved=True)[1]), 0.20)   # the document changed since: planned anew

    def test_a_wrong_call_changes_nothing(self):
        for changes in ({}, {"neckline": "v"}, {"pockets": True}):
            out, engine = _run([{"tool": "change_garment", "params": {"changes": changes}}], {"design": _TROUSERS}, approved=True)
            self.assertEqual(engine.calls, [])
            self.assertEqual(out["tool_results"][0]["error_code"], "INVALID_ARGUMENTS")


if __name__ == "__main__":
    unittest.main()
