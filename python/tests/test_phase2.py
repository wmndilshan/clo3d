"""
Phase 2 (agent graph / job manager) tests, updated for Phase 27 governance
and cancellation fixes. Converted to unittest.TestCase (the pattern every
other phase in this suite uses) so pytest actually collects and runs it —
previously this file used bare `async def test_...()` functions with no
pytest-asyncio wiring, so pytest reported it FAILED on every run
(confirmed in audit/21_build_reproducibility_audit.md).
"""
import asyncio
import unittest
import os

from python.schemas.agent_state import GarmentAgentState
from python.schemas.tool_schemas import ToolPermission
from python.graph.agent_graph import GarmentAgentGraph
from python.workspace.workspace_model import Workspace, ProjectMember
from python.jobs.job_manager import JobManager, JobStatus


class TestPhase2AgentGraphGovernance(unittest.TestCase):
    def setUp(self):
        os.environ["CLO3D_LLM_MODE"] = "mock"
        self.workspace = Workspace("ws_test", "Test Workspace")
        self.workspace.add_member(ProjectMember("user_designer", "Designer", "DESIGNER"))
        self.workspace.add_member(ProjectMember("user_viewer", "Viewer", "VIEWER"))

    def test_01_authorized_designer_gets_mutating_steps_authorized(self):
        state = GarmentAgentState(
            request_id="req_test_01",
            session_id="session_01",
            user_id="user_designer",
            workspace_id="ws_test",
            user_prompt="Create a simple T-shirt",
            scene_revision=1,
        )
        graph = GarmentAgentGraph(workspace=self.workspace)
        res_state = asyncio.run(graph.run(state))

        self.assertEqual(len(res_state.tool_results), 7)
        # DESIGNER has EDIT_DESIGN, so MUTATING/READ_ONLY steps are authorized.
        self.assertTrue(all(r["success"] for r in res_state.tool_results))
        # None are actually executed against the CAD engine yet — the
        # response must say so honestly rather than claiming a mutation
        # occurred (no HTTP channel to the C++ engine exists yet).
        self.assertTrue(all(r.get("engine_executed") is False for r in res_state.tool_results))

    def test_02_viewer_role_is_rejected_for_mutating_steps(self):
        state = GarmentAgentState(
            request_id="req_test_02",
            session_id="session_02",
            user_id="user_viewer",
            workspace_id="ws_test",
            user_prompt="Create a simple T-shirt",
            scene_revision=1,
        )
        graph = GarmentAgentGraph(workspace=self.workspace)
        res_state = asyncio.run(graph.run(state))

        # VIEWER only has VIEW_PROJECT: READ_ONLY steps (inspect_scene) pass,
        # MUTATING steps (create_garment, etc.) must be rejected.
        by_tool = {r["tool"]: r for r in res_state.tool_results}
        self.assertTrue(by_tool["inspect_scene"]["success"])
        self.assertFalse(by_tool["create_garment"]["success"])
        self.assertEqual(by_tool["create_garment"]["error_code"], "FORBIDDEN")

    def test_03_unknown_user_rejected(self):
        state = GarmentAgentState(
            request_id="req_test_03",
            session_id="session_03",
            user_id="user_ghost",
            workspace_id="ws_test",
            user_prompt="Create a simple T-shirt",
            scene_revision=1,
        )
        graph = GarmentAgentGraph(workspace=self.workspace)
        res_state = asyncio.run(graph.run(state))
        self.assertTrue(all(not r["success"] for r in res_state.tool_results))


class TestPhase2JobCancellation(unittest.TestCase):
    def test_04_job_completes_normally_when_not_cancelled(self):
        async def scenario():
            mgr = JobManager()
            job = mgr.create_job("generate_mesh")

            async def work():
                return {"total_vertices": 450}

            await mgr.execute_job(job.job_id, work)
            return mgr.get_job(job.job_id)

        completed_job = asyncio.run(scenario())
        self.assertEqual(completed_job.status, JobStatus.COMPLETED)
        self.assertEqual(completed_job.result, {"total_vertices": 450})

    def test_05_cancelled_job_stops_and_never_becomes_completed(self):
        async def scenario():
            mgr = JobManager()
            job = mgr.create_job("long_running_tool")
            work_started = asyncio.Event()
            work_should_finish = asyncio.Event()
            observed_cancel_inside_work = {"value": False}

            async def slow_work(is_cancelled):
                work_started.set()
                # Simulate a long-running loop that checks cancellation
                # cooperatively, the way a real tool implementation must.
                for _ in range(50):
                    if is_cancelled():
                        observed_cancel_inside_work["value"] = True
                        return {"cancelled": True}
                    await asyncio.sleep(0.01)
                work_should_finish.set()
                return {"total_vertices": 999}

            task = asyncio.create_task(mgr.execute_job(job.job_id, slow_work))
            await work_started.wait()
            mgr.cancel_job(job.job_id)
            await task

            return mgr.get_job(job.job_id), observed_cancel_inside_work["value"]

        job, observed = asyncio.run(scenario())
        self.assertTrue(observed, "work function never observed the cancellation signal")
        self.assertEqual(job.status, JobStatus.CANCELLED)
        # The critical invariant: a cancelled job must never later be
        # reported as COMPLETED with a fabricated/partial result treated
        # as authoritative.
        self.assertNotEqual(job.status, JobStatus.COMPLETED)

    def test_06_cannot_cancel_a_job_that_already_completed(self):
        async def scenario():
            mgr = JobManager()
            job = mgr.create_job("generate_mesh")

            async def work():
                return {"ok": True}

            await mgr.execute_job(job.job_id, work)
            cancel_result = mgr.cancel_job(job.job_id)
            return mgr.get_job(job.job_id), cancel_result

        job, cancel_result = asyncio.run(scenario())
        self.assertEqual(job.status, JobStatus.COMPLETED)
        self.assertFalse(cancel_result)


if __name__ == "__main__":
    unittest.main()
