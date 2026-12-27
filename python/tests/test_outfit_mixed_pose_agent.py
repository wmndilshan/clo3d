"""
Agent operation of mixed-pose outfits (phase 13; docs/engineering/PHASE_13_IMPLEMENTATION_REPORT.md).

Tee + jeans through the agent, end to end, on the real clo3d_engine_cli (no Python simulation):
  create (engine plan: outfit pose trouser_fit) -> explain the build (pose composition, the tee's arrangement transfer,
  per-garment settings, warnings) -> preview / approval-gated apply of an arrangement change -> fit as an engine job with
  progress (outfit report: per-garment measurements, stretch distributions and hotspots kept apart from the combined
  system, no gate, typed failure / warning / observation lists) -> cancellation of a running fit job -> compare and undo
  -> typed refusal of an unbuildable outfit -> render through the desktop renderer when it is available.
Schema tests always run; the end-to-end test is skipped, with the reason, when the engine lacks document_outfit_plan.
"""
import asyncio
import json
import os
import tempfile
import time
import unittest
from unittest import mock
from pathlib import Path
from typing import Any, Dict, List, Optional

from python.agent.langgraph_agent import LangGraphAgent
from python.agent.tool_registry import ENGINE_OPERATION, global_tool_registry
from python.cad.engine_client import EngineClient
from python.design.document_store import global_document_store
from python.jobs.job_manager import JobManager, JobStatus
from python.providers.llm_provider import LLMProvider, MockLLMProvider
from python.schemas.tool_permissions import permission_for
from python.schemas.tool_schemas import ToolPermission
from python.workspace.workspace_model import ProjectMember, Workspace


class Scripted(LLMProvider):
    def __init__(self, steps: List[Dict[str, Any]]):
        self.steps = steps

    async def generate_plan(self, prompt, scene_snapshot, available_tools=None):
        return self.steps


def _ws() -> Workspace:
    ws = Workspace(workspace_id="ws_mixed", name="Mixed pose workspace")
    ws.add_member(ProjectMember(user_id="designer", username="designer", role="DESIGNER"))
    return ws


async def _turn(engine, jm, steps, approved=False, sid="mixed_sess") -> Dict[str, Any]:
    # Each script stands for its own request: an approval with the same words applies the plan that was shown, not a new one.
    agent = LangGraphAgent(workspace=_ws(), llm_provider=Scripted(steps), engine_client=engine, job_manager=jm, max_retries=0)
    out = await agent.run({"request_id": f"req_{sid}_{time.time_ns()}", "session_id": sid, "user_id": "designer", "workspace_id": "ws_mixed",
                           "approved": approved, "user_prompt": f"outfit: {json.dumps(steps)}", "scene_revision": 1, "scene_snapshot": {}})
    return out["tool_results"][0]


def _engine() -> Optional[EngineClient]:
    c = EngineClient()
    if not c.is_available():
        return None
    out = asyncio.run(c.execute_tool("engine_capabilities", {}, timeout_s=60.0))
    if not out.get("success") or "document_outfit_plan" not in out.get("data", {}).get("operations", []):
        return None
    return c


async def _wait(jm: JobManager, job_id: str, polls: int = 12000):
    job = None
    for _ in range(polls):
        job = jm.get_job(job_id)
        if job.status in (JobStatus.COMPLETED, JobStatus.FAILED, JobStatus.CANCELLED):
            break
        await asyncio.sleep(0.05)
    return job


class TestMixedPoseToolSchemas(unittest.TestCase):
    def test_registration(self):
        td = global_tool_registry.get("explain_outfit_build")
        self.assertIsNotNone(td)
        self.assertEqual(td.category, ToolPermission.READ_ONLY)
        self.assertFalse(td.requires_approval)
        self.assertFalse(td.side_effects)
        self.assertEqual(ENGINE_OPERATION["explain_outfit_build"], "document_outfit_plan")
        self.assertEqual(permission_for("explain_outfit_build"), ToolPermission.READ_ONLY)

    def test_mock_routes(self):
        p = asyncio.run(MockLLMProvider().generate_plan("Create a new outfit with jeans and a tee", {}))
        self.assertEqual(p[0]["tool"], "create_garment_document")
        self.assertEqual([g["style"] for g in p[0]["params"]["garments"]], ["jeans", "fitted_tee"])
        p = asyncio.run(MockLLMProvider().generate_plan("Explain the outfit pose", {}))
        self.assertEqual(p[0]["tool"], "explain_outfit_build")


class TestMixedPoseAgentE2E(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.engine = _engine()

    def setUp(self):
        os.environ["CLO3D_LLM_MODE"] = "mock"
        if self.engine is None:
            self.skipTest("clo3d_engine_cli with document_outfit_plan not found (set CLO3D_ENGINE_BIN)")

    def test_tee_jeans_workflow(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = str(Path(tmp) / "tee_jeans.clo3d.json")

            async def go():
                jm = JobManager()
                eng = self.engine
                timings: Dict[str, float] = {}
                # 1. Create: jeans (layer 0, trouser_fit) + tee (layer 1, bind). The engine plans it in trouser_fit.
                t0 = time.perf_counter()
                r = await _turn(eng, jm, [{"tool": "create_garment_document", "params": {
                    "garment_kind": "outfit", "name": "Tee and jeans", "save_path": path,
                    "garments": [{"style": "jeans", "name": "Jeans"}, {"style": "fitted_tee", "name": "Tee"}]}}])
                timings["create"] = time.perf_counter() - t0
                self.assertTrue(r["success"], r)
                self.assertEqual(r["data"]["construction_plan"]["fitPose"], "trouser_fit")
                # 2. Explain the build: pose composition, transfer, settings.
                t0 = time.perf_counter()
                r = await _turn(eng, jm, [{"tool": "explain_outfit_build", "params": {}}])
                timings["explain"] = time.perf_counter() - t0
                self.assertTrue(r["success"] and r["engine_executed"], r)
                self.assertTrue(r["data"]["buildable"])
                plan = r["data"]["plan"]
                self.assertEqual(plan["outfitPose"]["name"], "trouser_fit")
                self.assertEqual(sorted(plan["outfitPose"]["rotated_joints"]), ["L_Hip", "R_Hip"])
                g = {x["instanceId"]: x for x in plan["garments"]}
                self.assertEqual((g["g1"]["preferredFitPose"], g["g1"]["poseTransfer"]["applied"]), ("trouser_fit", False))
                self.assertEqual((g["g2"]["preferredFitPose"], g["g2"]["poseTransfer"]["applied"]), ("bind", True))
                self.assertGreater(g["g2"]["poseTransfer"]["moved_over_1mm"], 0)
                self.assertIn("L_Hip", g["g2"]["poseTransfer"]["joints"])
                # Settings: each garment's own fabric friction is kept (per particle); integration is the outfit's.
                self.assertAlmostEqual(g["g1"]["settings"]["in_outfit"]["friction"], g["g1"]["settings"]["own"]["friction"], places=6)
                self.assertAlmostEqual(g["g2"]["settings"]["in_outfit"]["friction"], g["g2"]["settings"]["own"]["friction"], places=6)
                self.assertNotEqual(g["g1"]["settings"]["own"]["friction"], g["g2"]["settings"]["own"]["friction"])   # denim vs jersey
                self.assertTrue(plan["solver"]["per_particle_friction"])
                doc = global_document_store.get("ws_mixed", "mixed_sess").document
                self.assertEqual(plan["solver"]["substeps"], doc["simulation"]["substeps"])
                self.assertTrue(any("prefers the bind pose" in w for w in plan["warnings"]))
                # 3. Arrange: preview (dry run, unchanged), refused without approval, applied with approval.
                cmds = [{"op": "set_garment_placement", "instance": "g2", "dz": 0.005}]
                r = await _turn(eng, jm, [{"tool": "preview_design_command", "params": {"commands": cmds}}])
                self.assertTrue(r["success"] and r["data"]["dry_run"], r)
                self.assertEqual(r["data"]["construction_plan"]["fitPose"], "trouser_fit")
                self.assertEqual(global_document_store.get("ws_mixed", "mixed_sess").document["revision"], 1)
                r = await _turn(eng, jm, [{"tool": "apply_design_command", "params": {"commands": cmds}}])
                self.assertEqual(r["error_code"], "APPROVAL_REQUIRED")
                r = await _turn(eng, jm, [{"tool": "apply_design_command", "params": {"commands": cmds, "save": True}}], approved=True)
                self.assertTrue(r["success"], r)
                self.assertEqual(json.loads(Path(path).read_text(encoding="utf-8"))["revision"], 2)
                # 4. Fit as an engine job: progress, then the outfit report.
                t0 = time.perf_counter()
                r = await _turn(eng, jm, [{"tool": "fit_garment_on_avatar", "params": {"use_active_document": True}}])
                self.assertTrue(r["dispatched_to_job"], r)
                job = await _wait(jm, r["job_id"])
                timings["fit_job"] = time.perf_counter() - t0
                self.assertEqual(job.status, JobStatus.COMPLETED, job.error)
                data = job.result["data"]
                self.assertTrue(data["fit"]["finite"])
                self.assertIsNone(data["fit"]["fit_check_pass"])
                rep = data["outfit_report"]
                self.assertIsNone(rep["acceptance"]["gate"])
                self.assertEqual(rep["outfit_pose"]["name"], "trouser_fit")
                rg = {x["instanceId"]: x for x in rep["garments"]}
                self.assertEqual(set(rg), {"g1", "g2"})
                self.assertTrue(rg["g2"]["poseTransfer"]["applied"])
                self.assertAlmostEqual(rg["g2"]["placement"]["dz"], 0.005, places=6)
                for gid in ("g1", "g2"):
                    st = rg[gid]["measurements"]["stretch"]
                    self.assertGreater(st["strain"]["count"], 0)
                    self.assertLessEqual(st["strain"]["p95"], st["strain"]["max"])
                    self.assertGreaterEqual(len(st["most_stretched_edges"]), 1)
                    self.assertIn("panel", st["most_stretched_edges"][0])
                self.assertIn("inner_stage_fit", rg["g1"])
                self.assertNotIn("stretch", rep["combined_system"])            # no pooled stretch
                for key in ("warnings", "verified_failures", "observations", "not_measured"):
                    self.assertIsInstance(rep[key], list)
                self.assertEqual(rep["verified_failures"], [])                 # finite and seams closed in this fit
                self.assertTrue(all(k in data["timing_ms"] for k in ("plan", "assemble", "final_fit", "measure_and_analysis")))
                # 5. Cancellation: a running fit job is cancelled and its engine process stopped.
                r = await _turn(eng, jm, [{"tool": "fit_garment_on_avatar", "params": {"use_active_document": True}}])
                await asyncio.sleep(2.0)
                self.assertTrue(jm.cancel_job(r["job_id"]))
                job = await _wait(jm, r["job_id"], polls=1200)
                self.assertEqual(job.status, JobStatus.CANCELLED)
                # 6. Compare and undo.
                r = await _turn(eng, jm, [{"tool": "compare_garment_revisions", "params": {}}])
                self.assertTrue(r["success"], r)
                r = await _turn(eng, jm, [{"tool": "undo_garment_document_change", "params": {}}])
                self.assertTrue(r["success"], r)
                self.assertEqual(r["data"]["restored_revision"], 1)
                # 7. A typed refusal: every garment hidden.
                hide = [{"op": "set_garment_visibility", "instance": "g1", "visible": False}, {"op": "set_garment_visibility", "instance": "g2", "visible": False}]
                r = await _turn(eng, jm, [{"tool": "apply_design_command", "params": {"commands": hide}}], approved=True)
                self.assertTrue(r["success"], r)   # a document edit; building it is what is refused
                r = await _turn(eng, jm, [{"tool": "explain_outfit_build", "params": {}}])
                self.assertFalse(r["success"])
                self.assertEqual(r["error_code"], "NO_VISIBLE_GARMENTS")
                self.assertFalse(r["engine_executed"] is False and r.get("error_code") == "ENGINE_UNAVAILABLE")
                print("PHASE13_AGENT_TIMINGS " + json.dumps({k: round(v, 2) for k, v in timings.items()}))

            asyncio.run(go())

    def test_render_tee_jeans(self):
        if not os.environ.get("CLO3D_DESKTOP_BIN"):
            self.skipTest("clo3d_desktop (CLO3D_DESKTOP_BIN) is required for the render job")
        with tempfile.TemporaryDirectory() as tmp, mock.patch.dict(os.environ, {"CLO3D_RENDER_DIR": tmp}):
            path = str(Path(tmp) / "render_tee_jeans.clo3d.json")   # the render goes to the temporary directory, not <repo>/renders

            async def go():
                jm = JobManager()
                eng = self.engine
                sid = "mixed_render"
                r = await _turn(eng, jm, [{"tool": "create_garment_document", "params": {
                    "garment_kind": "outfit", "name": "Render tee jeans", "save_path": path,
                    "garments": [{"style": "jeans"}, {"style": "fitted_tee"}]}}], sid=sid)
                self.assertTrue(r["success"], r)
                r = await _turn(eng, jm, [{"tool": "render_garment_document", "params": {"path": path, "output_name": "tee_jeans.png", "frames": 3}}], sid=sid)
                self.assertTrue(r["dispatched_to_job"], r)
                job = await _wait(jm, r["job_id"])
                self.assertEqual(job.status, JobStatus.COMPLETED, job.error)
                out = job.result["data"]
                png = out.get("render_path") or out.get("path") or out.get("file")
                self.assertTrue(png and Path(png).is_file() and Path(png).stat().st_size > 10000, out)

            asyncio.run(go())


if __name__ == "__main__":
    unittest.main()
