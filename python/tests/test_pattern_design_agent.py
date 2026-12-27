"""
Agent operation of editable pattern documents through the unified design commands (2026-12-04).

The agent tools call the C++ engine's document_apply_command, i.e. the same applyDesignCommand the desktop pattern
workspace calls. Schema tests always run; the end-to-end test runs against the real clo3d_engine_cli (CLO3D_ENGINE_BIN
or the default build) and is skipped, with the reason, when that binary lacks the design-command operations.
"""
import asyncio
import json
import os
import tempfile
import unittest
from pathlib import Path
from typing import Any, Dict, List, Optional

from python.agent.langgraph_agent import LangGraphAgent
from python.agent.tool_registry import DESIGN_COMMAND_OPS, ENGINE_OPERATION, global_tool_registry
from python.cad.engine_client import EngineClient
from python.design.document_store import global_document_store
from python.jobs.job_manager import JobManager, JobStatus
from python.providers.llm_provider import LLMProvider, MockLLMProvider
from python.schemas.tool_schemas import ToolPermission
from python.workspace.workspace_model import ProjectMember, Workspace


class Scripted(LLMProvider):
    def __init__(self, steps: List[Dict[str, Any]]):
        self.steps = steps

    async def generate_plan(self, prompt, scene_snapshot, available_tools=None):
        return self.steps


def _ws() -> Workspace:
    ws = Workspace(workspace_id="ws_pattern", name="Pattern workspace")
    ws.add_member(ProjectMember(user_id="designer", username="designer", role="DESIGNER"))
    ws.add_member(ProjectMember(user_id="viewer", username="viewer", role="VIEWER"))
    return ws


async def _turn(engine, jm, steps, user="designer", approved=False, sid="pattern_sess") -> Dict[str, Any]:
    # Each script stands for its own request: an approval with the same words applies the plan that was shown, not a new one.
    agent = LangGraphAgent(workspace=_ws(), llm_provider=Scripted(steps), engine_client=engine, job_manager=jm, max_retries=0)
    return await agent.run({"request_id": f"req_{sid}", "session_id": sid, "user_id": user, "workspace_id": "ws_pattern",
                            "approved": approved, "user_prompt": f"pattern: {json.dumps(steps)}", "scene_revision": 1, "scene_snapshot": {}})


def _engine() -> Optional[EngineClient]:
    c = EngineClient()
    if not c.is_available():
        return None
    out = asyncio.run(c.execute_tool("engine_capabilities", {}, timeout_s=60.0))
    if not out.get("success") or "document_apply_command" not in out.get("data", {}).get("operations", []):
        return None
    return c


class TestPatternToolSchemas(unittest.TestCase):
    def test_registration(self):
        for name, cat, approval in (("inspect_garment_pattern", ToolPermission.READ_ONLY, False),
                                    ("preview_design_command", ToolPermission.READ_ONLY, False),
                                    ("apply_design_command", ToolPermission.MUTATING, True)):
            td = global_tool_registry.get(name)
            self.assertIsNotNone(td)
            self.assertEqual(td.category, cat)
            self.assertEqual(td.requires_approval, approval)
            self.assertIn(name, ENGINE_OPERATION)
        self.assertEqual(ENGINE_OPERATION["apply_design_command"], "document_apply_command")

    def test_invalid_commands_rejected_before_engine(self):
        for params in ({"commands": []}, {"commands": [{"op": "explode"}]}, {"commands": [{"piece": 1}]}, {"commands": ["x"]}):
            ok, _, err = global_tool_registry.validate_args("apply_design_command", params)
            self.assertFalse(ok, params)
        ok, _, _ = global_tool_registry.validate_args("create_garment_document", {"garment_kind": "pattern", "template": "ballgown"})
        self.assertFalse(ok)
        ok, v, _ = global_tool_registry.validate_args("preview_design_command", {"commands": [{"op": "add_notch", "piece": 1, "edge": 2, "t": 0.5}]})
        self.assertTrue(ok)
        self.assertIn("set_scene", DESIGN_COMMAND_OPS)

    def test_mock_routes(self):
        p = asyncio.run(MockLLMProvider().generate_plan("Create a new skirt pattern", {}))
        self.assertEqual(p, [{"tool": "create_garment_document", "params": {"garment_kind": "pattern", "template": "aline_skirt"}}])
        p = asyncio.run(MockLLMProvider().generate_plan("Inspect the pattern", {}))
        self.assertEqual(p[0]["tool"], "inspect_garment_pattern")


class TestPatternAgentE2E(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.engine = _engine()

    def setUp(self):
        os.environ["CLO3D_LLM_MODE"] = "mock"
        if self.engine is None:
            self.skipTest("clo3d_engine_cli with document_apply_command not found (set CLO3D_ENGINE_BIN)")

    def test_create_edit_fabric_save_reopen_undo_fit(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = str(Path(tmp) / "skirt.clo3d.json")

            async def go():
                jm = JobManager()
                eng = self.engine
                # 1. Create from the template (sized from the SMPL body by the engine).
                r = (await _turn(eng, jm, [{"tool": "create_garment_document", "params": {"garment_kind": "pattern", "template": "aline_skirt",
                                                                                         "name": "Agent skirt", "save_path": path}}]))["tool_results"][0]
                self.assertTrue(r["success"] and r["engine_executed"], r)
                doc = r["data"]["document"]
                self.assertEqual((doc["garmentKind"], doc["schemaVersion"], doc["revision"]), ("pattern", 4, 1))  # schema 4 since phase 12
                self.assertEqual(len(doc["pattern"]["pieces"]), 2)
                front = doc["pattern"]["pieces"][0]
                hem = front["edges"][1]["id"]
                # 2. Inspect.
                r = (await _turn(eng, jm, [{"tool": "inspect_garment_pattern", "params": {}}]))["tool_results"][0]
                self.assertTrue(r["success"], r)
                view = r["data"]["pattern_view"]
                self.assertEqual(len(view["seams"]), 2)
                self.assertFalse([i for i in view["issues"] if i["severity"] == "error"])
                # 3. Preview: nothing changes.
                notch = {"op": "add_notch", "piece": front["id"], "edge": hem, "t": 0.5}
                r = (await _turn(eng, jm, [{"tool": "preview_design_command", "params": {"commands": [notch]}}]))["tool_results"][0]
                self.assertTrue(r["success"] and r["data"]["dry_run"], r)
                self.assertEqual(r["data"]["after_revision"], 1)
                self.assertEqual(global_document_store.get("ws_pattern", "pattern_sess").document["revision"], 1)
                # 4. Apply without approval: refused before the engine.
                r = (await _turn(eng, jm, [{"tool": "apply_design_command", "params": {"commands": [notch]}}]))["tool_results"][0]
                self.assertFalse(r["success"])
                self.assertEqual(r["error_code"], "APPROVAL_REQUIRED")
                # 5. A viewer may not apply even with approval.
                r = (await _turn(eng, jm, [{"tool": "apply_design_command", "params": {"commands": [notch]}}], user="viewer", approved=True))["tool_results"][0]
                self.assertEqual(r["error_code"], "FORBIDDEN")
                # 6. Approved: geometry + a new fabric assigned to the back, atomically, saved.
                cmds = [notch,
                        {"op": "create_fabric", "name": "Agent denim", "physicalPreset": "denim", "color": [0.12, 0.18, 0.4]},
                        {"op": "assign_fabric", "piece": doc["pattern"]["pieces"][1]["id"], "fabric": "fabric_2"},
                        {"op": "set_scene", "camera": "three_quarter"}]
                r = (await _turn(eng, jm, [{"tool": "apply_design_command", "params": {"commands": cmds, "save": True, "reason": "agent test"}}],
                                 approved=True))["tool_results"][0]
                self.assertTrue(r["success"], r)
                self.assertEqual((r["data"]["before_revision"], r["data"]["after_revision"]), (1, 5))
                self.assertTrue(r["data"]["saved_to_disk"])
                self.assertNotEqual(r["data"]["after_fingerprint"], "")
                saved = json.loads(Path(path).read_text(encoding="utf-8"))
                self.assertEqual(saved["revision"], 5)
                self.assertEqual(saved["pattern"]["pieces"][1]["fabricId"], "fabric_2")
                self.assertEqual([f["physical"]["provenanceStatus"] for f in saved["fabrics"]], ["ESTIMATED", "ESTIMATED"])
                # 7. An invalid edit (bow-tie outline) is rejected; the document is unchanged.
                bad = {"op": "move_vertex", "piece": front["id"], "vertex": front["vertices"][1]["id"],
                       "to": [front["vertices"][2]["p"][0] + 0.3, front["vertices"][2]["p"][1] + 0.4]}
                r = (await _turn(eng, jm, [{"tool": "apply_design_command", "params": {"commands": [bad]}}], approved=True))["tool_results"][0]
                self.assertFalse(r["success"])
                self.assertEqual(r["error_code"], "INVALID_PATTERN")
                self.assertEqual(global_document_store.get("ws_pattern", "pattern_sess").document["revision"], 5)
                # 8. Reopen from disk in a new session: identical pattern.
                r = (await _turn(eng, jm, [{"tool": "open_garment_document", "params": {"path": path}}], sid="reopen"))["tool_results"][0]
                self.assertTrue(r["success"], r)
                self.assertEqual(r["data"]["document"]["pattern"], saved["pattern"])
                # 9. Undo (session snapshot) -> revision 1; compare shows the pattern and fabric changes.
                r = (await _turn(eng, jm, [{"tool": "compare_garment_revisions", "params": {}}]))["tool_results"][0]
                self.assertTrue(r["success"], r)
                self.assertTrue({"pattern", "fabrics", "scene"} <= {d["param"] for d in r["data"]["parameter_diffs"]})
                r = (await _turn(eng, jm, [{"tool": "undo_garment_document_change", "params": {}}]))["tool_results"][0]
                self.assertTrue(r["success"], r)
                self.assertEqual(r["data"]["restored_revision"], 1)
                # 10. Fit the (re-applied) document on the avatar through the engine job path.
                r = (await _turn(eng, jm, [{"tool": "apply_design_command", "params": {"commands": [notch]}}], approved=True))["tool_results"][0]
                self.assertTrue(r["success"], r)
                r = (await _turn(eng, jm, [{"tool": "fit_garment_on_avatar", "params": {"use_active_document": True}}]))["tool_results"][0]
                self.assertTrue(r["dispatched_to_job"], r)
                job = None
                for _ in range(2400):
                    job = jm.get_job(r["job_id"])
                    if job.status in (JobStatus.COMPLETED, JobStatus.FAILED, JobStatus.CANCELLED):
                        break
                    await asyncio.sleep(0.05)
                self.assertEqual(job.status, JobStatus.COMPLETED, job.error)
                fit = job.result["data"]["fit"]
                self.assertTrue(fit["finite"])
                self.assertLess(fit["seam_gap_max_mm"], 4.0)
                self.assertEqual(job.result["data"]["garment"], "pattern")
                self.assertIn("not a registered garment", job.result["data"]["garment_status"])

            asyncio.run(go())


class TestRenderJob(unittest.TestCase):
    def setUp(self):
        os.environ["CLO3D_LLM_MODE"] = "mock"

    def test_schema_and_safety(self):
        from python.design.render_job import safe_output_name
        self.assertEqual(safe_output_name("../../etc/x"), "x.png")
        self.assertEqual(safe_output_name("a b.png"), "a_b.png")
        for bad in ({"output_name": "../x.png"}, {"frames": 0}, {"frames": 500}):
            ok, _, _ = global_tool_registry.validate_args("render_garment_document", bad)
            self.assertFalse(ok, bad)
        self.assertEqual(global_tool_registry.get("render_garment_document").category, ToolPermission.LONG_RUNNING)

    def test_render_refused_without_saved_document(self):
        async def go():
            jm = JobManager()
            r = (await _turn(None, jm, [{"tool": "render_garment_document", "params": {}}], sid="render_nodoc"))["tool_results"][0]
            self.assertFalse(r["success"])
            self.assertIn(r["error_code"], ("MISSING_SAVE_PATH", "RENDERER_UNAVAILABLE"))
            self.assertEqual(jm.jobs, {})
        asyncio.run(go())

    def test_real_render(self):
        from python.design.render_job import desktop_binary
        engine = _engine()
        if engine is None or not desktop_binary():
            self.skipTest("clo3d_engine_cli with design commands and clo3d_desktop (CLO3D_DESKTOP_BIN) are required")
        with tempfile.TemporaryDirectory() as tmp:
            path = str(Path(tmp) / "render_skirt.clo3d.json")
            os.environ["CLO3D_RENDER_DIR"] = tmp

            async def go():
                jm = JobManager()
                r = (await _turn(engine, jm, [{"tool": "create_garment_document", "params": {"garment_kind": "pattern", "template": "aline_skirt",
                                                                                           "save_path": path}}], sid="render_sess"))["tool_results"][0]
                self.assertTrue(r["success"], r)
                r = (await _turn(engine, jm, [{"tool": "apply_design_command", "params": {"commands": [
                    {"op": "set_scene", "camera": "three_quarter", "background": [0.95, 0.95, 0.95]}], "save": True}}],
                    approved=True, sid="render_sess"))["tool_results"][0]
                self.assertTrue(r["success"], r)
                r = (await _turn(engine, jm, [{"tool": "render_garment_document", "params": {"output_name": "skirt.png", "frames": 3}}],
                                 sid="render_sess"))["tool_results"][0]
                self.assertTrue(r["dispatched_to_job"], r)
                job = None
                for _ in range(6000):
                    job = jm.get_job(r["job_id"])
                    if job.status in (JobStatus.COMPLETED, JobStatus.FAILED, JobStatus.CANCELLED):
                        break
                    await asyncio.sleep(0.05)
                self.assertEqual(job.status, JobStatus.COMPLETED, job.error)
                img = job.result["data"]["image"]
                self.assertGreater(img["width"], 100)
                self.assertTrue(Path(job.result["data"]["render_path"]).is_file())
                self.assertIn("fitted=1", job.result["data"]["fit"])
            asyncio.run(go())
            os.environ.pop("CLO3D_RENDER_DIR", None)


if __name__ == "__main__":
    unittest.main()
