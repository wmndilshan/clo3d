"""
Agent tools for garment engineering analysis on the production C++ engine.

Fake-engine tests (always run) cover the agent side: schema validation, permissions,
job dispatch, progress, cancellation, engine failures, evidence and the report, and
that engine_executed is never claimed when the engine did not run.

Real-engine tests run against clo3d_engine_cli (CLO3D_ENGINE_BIN, or the default
build locations) and are SKIPPED, with the reason, when that binary is missing or
predates the analysis operations. They use only fast operations plus one
cancellation of a long run.
"""
import asyncio
import os
import time
import unittest
from typing import Any, Callable, Dict, List, Optional

from python.agent.engine_reports import engine_result_evidence, render_engine_report
from python.agent.graph_state import ExecutionProvenance
from python.agent.langgraph_agent import LangGraphAgent
from python.agent.tool_registry import ENGINE_OPERATION, global_tool_registry
from python.cad.engine_client import EngineClient, EngineCrashError
from python.jobs.job_manager import JobManager, JobStatus
from python.providers.llm_provider import LLMProvider, MockLLMProvider
from python.schemas.tool_schemas import ToolPermission
from python.workspace.workspace_model import ProjectMember, Workspace

# A result shaped exactly like the engine's analyze_garment_motion data (values from a real run's fields).
CANNED_ANALYSIS: Dict[str, Any] = {
    "garment": "boxer_briefs",
    "garment_name": "Boxer briefs",
    "garment_status": "fit passes; MOTION FAILS",
    "analysis_version": "1.0",
    "quality": "accurate",
    "substeps": 8,
    "fit": {"fingerprint": "40462b5dfd4e413a", "stretch_p95": 0.0929, "fit_stretch_gate": 0.10, "fit_check_pass": True,
            "fit_check_detail": "all fit checks pass", "seam_gap_max_mm": 0.087, "penetrating": 0},
    "clips": [{
        "clip": "Walk", "classification": "FAIL", "within_limits": False,
        "metrics": {"stretch_p95_worst": 0.2186, "penetrating_worst": 2, "particles": 1090, "depth_max_mm": 0.73, "seam_gap_max_mm": 2.76},
        "gates": [
            {"metric": "stretch_p95", "value": 0.2186, "limit": 0.2, "status": "FAIL", "near_limit": False},
            {"metric": "penetration_fraction", "value": 0.0018, "limit": 0.02, "status": "PASS", "near_limit": False},
        ],
    }],
    "provenance": {"physical_validation": "NOT_VALIDATED", "materials": "ESTIMATED"},
}


class ScriptedProvider(LLMProvider):
    def __init__(self, plan: List[Dict[str, Any]]):
        self.plan = plan

    @property
    def is_mock(self) -> bool:
        return False

    async def generate_plan(self, prompt, scene_snapshot, available_tools=None):
        return self.plan


class FakeStreamingEngine:
    """Engine client double: streams progress events, honours cancellation, or fails on request."""

    binary_path = "fake/clo3d_engine_cli.exe"

    def __init__(self, mode: str = "ok", delay_s: float = 0.0):
        self.mode = mode
        self.delay_s = delay_s
        self.calls: List[Dict[str, Any]] = []

    def is_available(self) -> bool:
        return self.mode != "unavailable"

    async def execute_tool(self, name, params=None, expected_revision=0, request_id=None, timeout_s=5.0):
        self.calls.append({"name": name, "params": params, "timeout_s": timeout_s})
        return {"success": True, "data": {"garments": [{"id": "briefs"}], "clips": ["Walk"]}}

    async def run_streaming(self, name, params=None, on_progress=None, is_cancelled=None, timeout_s=3600.0, poll_s=0.25, request_id=None):
        self.calls.append({"name": name, "params": params, "timeout_s": timeout_s})
        if self.mode == "crash":
            raise EngineCrashError("engine exited with code 3 without a result")
        if self.mode == "reject":
            return {"success": False, "errorCode": "UNKNOWN_CLIP", "error": "unknown clip 'Moon'"}
        total = 3
        for k in range(total):
            if is_cancelled and is_cancelled():
                return {"cancelled": True, "success": False}
            if on_progress:
                on_progress({"event": "progress", "completed": k, "total": total, "stage": "WORKING"})
            await asyncio.sleep(self.delay_s)
        if is_cancelled and is_cancelled():
            return {"cancelled": True, "success": False}
        return {"success": True, "data": CANNED_ANALYSIS}


def _workspace() -> Workspace:
    ws = Workspace("ws_engine_analysis", "Engine analysis")
    ws.add_member(ProjectMember("user_designer", "Designer", "DESIGNER"))
    ws.add_member(ProjectMember("user_viewer", "Viewer", "VIEWER"))
    return ws


async def _run_agent(agent: LangGraphAgent, user: str, prompt: str = "analyze") -> Dict[str, Any]:
    return await agent.run({
        "request_id": f"req_{time.time_ns()}", "session_id": "s", "user_id": user,
        "workspace_id": "ws_engine_analysis", "user_prompt": prompt, "scene_revision": 1,
    })


async def _wait_terminal(jm: JobManager, job_id: str, timeout_s: float = 10.0):
    end = time.time() + timeout_s
    while time.time() < end:
        job = jm.get_job(job_id)
        if job.status in (JobStatus.COMPLETED, JobStatus.FAILED, JobStatus.CANCELLED):
            return job
        await asyncio.sleep(0.02)
    raise AssertionError(f"job {job_id} did not finish")


class TestEngineAnalysisSchemas(unittest.TestCase):
    def test_tools_registered_with_engine_bridge_and_categories(self):
        for name, cat in (("list_simulation_garments", ToolPermission.READ_ONLY),
                          ("fit_garment_on_avatar", ToolPermission.LONG_RUNNING),
                          ("analyze_garment_motion", ToolPermission.LONG_RUNNING)):
            td = global_tool_registry.get(name)
            self.assertIsNotNone(td, name)
            self.assertEqual(td.category, cat)
            self.assertTrue(td.has_engine_bridge and td.requires_engine and not td.side_effects)
            self.assertIn(name, ENGINE_OPERATION)

    def test_invalid_arguments_rejected_before_any_engine_call(self):
        bad = [
            {"garment": "tee"},
            {"garment": "briefs", "quality": "fast"},
            {"garment": "briefs", "clearance": 3},
            {"garment": "briefs", "clips": []},
            {"garment": "briefs", "clips": ["Walk"] * 12},
            {},
        ]
        for p in bad:
            ok, _, err = global_tool_registry.validate_args("analyze_garment_motion", p)
            self.assertFalse(ok, p)
            self.assertIn("Malformed arguments", err)
        ok, v, _ = global_tool_registry.validate_args("analyze_garment_motion", {"garment": "boxer_briefs", "clips": ["Walk"]})
        self.assertTrue(ok)
        self.assertEqual(v.quality, "accurate")
        self.assertEqual(v.clearance, 0)

    def test_prototype_solver_tools_are_labelled(self):
        for name in ("set_simulation_quality", "set_fabric_material", "set_gravity", "set_wind"):
            self.assertIn("NOT the production C++ engine", global_tool_registry.get(name).description)

    def test_mock_planner_routes_analysis_requests(self):
        plan = asyncio.run(MockLLMProvider().generate_plan("Analyze boxer briefs motion in Walk and Squat with clearance", {}))
        self.assertEqual(plan, [{"tool": "analyze_garment_motion",
                                 "params": {"garment": "boxer_briefs", "quality": "accurate", "clips": ["Walk", "Squat"], "clearance": 1}}])
        plan = asyncio.run(MockLLMProvider().generate_plan("fit the briefs", {}))
        self.assertEqual(plan, [{"tool": "fit_garment_on_avatar", "params": {"garment": "briefs"}}])


class TestEngineAnalysisAgent(unittest.TestCase):
    def setUp(self):
        os.environ["CLO3D_LLM_MODE"] = "mock"

    def _agent(self, engine, plan, jm=None):
        return LangGraphAgent(workspace=_workspace(), llm_provider=ScriptedProvider(plan), engine_client=engine,
                              job_manager=jm or JobManager(), max_retries=0)

    def test_job_runs_engine_reports_progress_evidence_and_report(self):
        async def go():
            jm = JobManager()
            engine = FakeStreamingEngine()
            agent = self._agent(engine, [{"tool": "analyze_garment_motion", "params": {"garment": "boxer_briefs", "clips": ["Walk"]}}], jm)
            res = await _run_agent(agent, "user_designer")
            r = res["tool_results"][0]
            self.assertTrue(r["success"] and r["dispatched_to_job"])
            self.assertFalse(r["engine_executed"], "dispatch alone is not engine execution")
            job = await _wait_terminal(jm, r["job_id"])
            self.assertEqual(job.status, JobStatus.COMPLETED)
            self.assertTrue(job.result["engine_executed"])
            self.assertEqual(engine.calls[0]["name"], "analyze_garment_motion")
            self.assertEqual(engine.calls[0]["timeout_s"], global_tool_registry.get("analyze_garment_motion").engine_timeout_s)
            prog = jm.get_progress(r["job_id"])
            self.assertEqual(prog.total_units, 3)   # the engine's own work units
            kinds = {e["evidence_type"] for e in job.result["evidence"]}
            self.assertEqual(kinds, {"SIMULATION_MEASUREMENT", "SIMULATION_GATE", "LIMITATION"})
            self.assertIn("Not established", job.result["report_markdown"])
            self.assertIn("| Walk | FAIL | 0.219 |", job.result["report_markdown"])
        asyncio.run(go())

    def test_viewer_cannot_start_engine_jobs(self):
        async def go():
            engine = FakeStreamingEngine()
            agent = self._agent(engine, [{"tool": "analyze_garment_motion", "params": {"garment": "briefs"}}])
            res = await _run_agent(agent, "user_viewer")
            r = res["tool_results"][0]
            self.assertFalse(r["success"])
            self.assertEqual(r["error_code"], "FORBIDDEN")
            self.assertEqual(engine.calls, [])
        asyncio.run(go())

    def test_viewer_may_list_garments(self):
        async def go():
            engine = FakeStreamingEngine()
            agent = self._agent(engine, [{"tool": "list_simulation_garments", "params": {}}])
            res = await _run_agent(agent, "user_viewer")
            r = res["tool_results"][0]
            self.assertTrue(r["success"] and r["engine_executed"])
            self.assertEqual(engine.calls[0]["timeout_s"], 30.0)
        asyncio.run(go())

    def test_cancellation_stops_the_engine_job(self):
        async def go():
            jm = JobManager()
            engine = FakeStreamingEngine(delay_s=0.2)
            agent = self._agent(engine, [{"tool": "analyze_garment_motion", "params": {"garment": "briefs"}}], jm)
            res = await _run_agent(agent, "user_designer")
            job_id = res["tool_results"][0]["job_id"]
            await asyncio.sleep(0.05)
            self.assertTrue(jm.cancel_job(job_id))
            job = await _wait_terminal(jm, job_id)
            self.assertEqual(job.status, JobStatus.CANCELLED)
            self.assertIsNone(job.result)
        asyncio.run(go())

    def test_engine_rejection_and_crash_fail_the_job_honestly(self):
        async def go(mode, code):
            jm = JobManager()
            agent = self._agent(FakeStreamingEngine(mode), [{"tool": "analyze_garment_motion", "params": {"garment": "briefs"}}], jm)
            res = await _run_agent(agent, "user_designer")
            job = await _wait_terminal(jm, res["tool_results"][0]["job_id"])
            self.assertEqual(job.status, JobStatus.FAILED)
            self.assertIn(code, job.error)
        asyncio.run(go("reject", "UNKNOWN_CLIP"))
        asyncio.run(go("crash", "without a result"))

    def test_unavailable_engine_creates_no_job(self):
        async def go():
            jm = JobManager()
            agent = self._agent(FakeStreamingEngine("unavailable"), [{"tool": "analyze_garment_motion", "params": {"garment": "briefs"}}], jm)
            res = await _run_agent(agent, "user_designer")
            r = res["tool_results"][0]
            self.assertFalse(r["success"] or r["engine_executed"])
            self.assertEqual(r["error_code"], "ENGINE_UNAVAILABLE")
            self.assertEqual(r["provenance"], ExecutionProvenance.UNAVAILABLE.value)
            self.assertEqual(jm.jobs, {})
        asyncio.run(go())


class TestEngineReports(unittest.TestCase):
    def test_every_report_states_its_limits(self):
        ev = engine_result_evidence("analyze_garment_motion", CANNED_ANALYSIS)
        self.assertEqual(ev[-1].evidence_type, "LIMITATION")
        gates = [e for e in ev if e.evidence_type == "SIMULATION_GATE"]
        self.assertEqual(len(gates), 2)
        self.assertIn("stretch_p95 = 0.21860 vs limit 0.20000 -> FAIL", gates[0].claim)
        md = render_engine_report("analyze_garment_motion", CANNED_ANALYSIS)
        self.assertIn("fit check PASS", md)
        self.assertIn("40462b5dfd4e413a", md)

    def test_fit_only_report(self):
        data = {k: v for k, v in CANNED_ANALYSIS.items() if k not in ("clips", "quality", "substeps")}
        md = render_engine_report("fit_garment_on_avatar", data)
        self.assertIn(": fit (C++ engine)", md)


def _real_engine() -> Optional[EngineClient]:
    client = EngineClient()
    if not client.is_available():
        return None
    out = asyncio.run(client.execute_tool("engine_capabilities", {}, timeout_s=30.0))
    if not out.get("success"):
        return None   # an older engine build without the analysis operations
    return client


class TestRealEngineAnalysis(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.client = _real_engine()

    def setUp(self):
        if self.client is None:
            self.skipTest("clo3d_engine_cli with analysis operations not found (set CLO3D_ENGINE_BIN)")

    def test_capabilities_carry_provenance(self):
        out = asyncio.run(self.client.execute_tool("engine_capabilities", {}, timeout_s=30.0))
        prov = out["data"]["provenance"]
        self.assertEqual(prov["physical_validation"].split()[0], "NOT_VALIDATED")
        self.assertIn("ESTIMATED", prov["materials"])

    def test_list_garments_and_clips(self):
        out = asyncio.run(self.client.execute_tool("list_simulation_garments", {}, timeout_s=30.0))
        self.assertTrue(out["success"])
        ids = [g["id"] for g in out["data"]["garments"]]
        self.assertEqual(sorted(ids), sorted(["jeans", "shorts", "boxer_shorts", "briefs", "boxer_briefs", "blouse"]))
        self.assertEqual(len(out["data"]["clips"]), 11)
        bb = next(g for g in out["data"]["garments"] if g["id"] == "boxer_briefs")
        self.assertIn("MOTION FAILS", bb["status"])

    def test_engine_rejects_bad_requests_with_codes(self):
        for params, code in (({"garment": "tee"}, "UNKNOWN_GARMENT"), ({}, "INVALID_ARGUMENTS"),
                             ({"garment": "briefs", "quality": "x"}, "INVALID_ARGUMENTS"),
                             ({"garment": "briefs", "clips": ["Moon"]}, "UNKNOWN_CLIP")):
            out = asyncio.run(self.client.run_streaming("analyze_garment_motion", params, timeout_s=120.0))
            self.assertFalse(out["success"], params)
            self.assertEqual(out["errorCode"], code, params)

    def test_cancel_kills_a_running_analysis(self):
        events: List[Dict[str, Any]] = []
        started = time.time()

        def cancelled() -> bool:
            return bool(events)   # cancel as soon as the engine reports real progress (fitting started)

        out = asyncio.run(self.client.run_streaming("analyze_garment_motion", {"garment": "briefs", "clips": ["Walk"]},
                                                    on_progress=events.append, is_cancelled=cancelled, timeout_s=600.0, poll_s=0.1))
        self.assertTrue(out.get("cancelled"))
        self.assertEqual(events[0]["stage"], "FITTING")
        self.assertLess(time.time() - started, 60.0)


if __name__ == "__main__":
    unittest.main()
