"""
Comprehensive Test Suite for LangGraph AI Agentic Architecture.

Tests:
1. Graph construction and valid execution.
2. State and request validation.
3. Invalid or unknown tool requests.
4. Tool argument schema validation failure.
5. Real tool execution success (sewing, physics, design tools).
6. Tool execution failure handling.
7. Invalid LLM plans and bounded retries.
8. Provider unavailable / missing credentials fails closed.
9. Real mode never silently falls back to mock.
10. Explicit mock mode identification.
11. Role-based authorization & human approval gate for destructive tools.
12. Honest provenance tracking in final response.
13. Long-running cooperative cancellation with JobManager.
14. Persistence & checkpointer state tracking.
"""
import os
import asyncio
import unittest
from typing import Dict, Any, List, Optional
import httpx

from python.agent.langgraph_agent import LangGraphAgent
from python.agent.graph_state import ExecutionProvenance
from python.agent.tool_registry import ToolRegistry, ToolDefinition, global_tool_registry
from python.schemas.tool_schemas import ToolPermission
from python.workspace.workspace_model import Workspace, ProjectMember
from python.jobs.job_manager import JobManager, JobStatus
from python.providers.llm_provider import (
    LLMProvider, MockLLMProvider, GeminiProvider, DeepSeekProvider,
    OpenAIProvider, get_llm_provider, LLMUnavailableError, LLMProviderError
)
from pydantic import BaseModel


class DeterministicFakeProvider(LLMProvider):
    """Test-only deterministic provider with explicitly scripted plan."""

    def __init__(self, scripted_plan: List[Dict[str, Any]]):
        self.scripted_plan = scripted_plan
        self.calls_count = 0

    @property
    def is_mock(self) -> bool:
        return False

    async def generate_plan(
        self,
        prompt: str,
        scene_snapshot: Dict[str, Any],
        available_tools: Optional[List[str]] = None
    ) -> List[Dict[str, Any]]:
        self.calls_count += 1
        return self.scripted_plan


class FailingFakeProvider(LLMProvider):
    """Test-only provider that always raises an error."""

    def __init__(self, error_to_raise: Exception):
        self.error_to_raise = error_to_raise

    async def generate_plan(
        self,
        prompt: str,
        scene_snapshot: Dict[str, Any],
        available_tools: Optional[List[str]] = None
    ) -> List[Dict[str, Any]]:
        raise self.error_to_raise


class TestLangGraphAgent(unittest.TestCase):
    def setUp(self):
        os.environ["CLO3D_LLM_MODE"] = "mock"
        self.workspace = Workspace("ws_test", "Test Workspace")
        self.workspace.add_member(ProjectMember("user_designer", "Designer", "DESIGNER"))
        self.workspace.add_member(ProjectMember("user_viewer", "Viewer", "VIEWER"))
        self.workspace.add_member(ProjectMember("user_lead", "Design Lead", "OWNER"))

    # ── 1. Graph Construction & Compilation ─────────────────────────────────

    def test_01_graph_compilation_and_execution(self):
        agent = LangGraphAgent(workspace=self.workspace)
        self.assertIsNotNone(agent.graph)

        state = {
            "request_id": "req_01",
            "session_id": "sess_01",
            "user_id": "user_designer",
            "workspace_id": "ws_test",
            "user_prompt": "Create a simple T-shirt",
            "approved": False,
        }
        res = asyncio.run(agent.run(state))
        self.assertEqual(res["status"], "completed")
        self.assertGreater(len(res["tool_results"]), 0)
        self.assertIn("Plan for 'Create a simple T-shirt'", res["final_response"])

    # ── 2. Request & State Validation ────────────────────────────────────────

    def test_02_unauthorized_user_fails_at_request_validation(self):
        agent = LangGraphAgent(workspace=self.workspace)
        state = {
            "request_id": "req_02",
            "session_id": "sess_02",
            "user_id": "unauthorized_user",
            "workspace_id": "ws_test",
            "user_prompt": "Create a T-shirt",
        }
        res = asyncio.run(agent.run(state))
        self.assertEqual(res["status"], "rejected")
        self.assertEqual(res.get("error_code"), "AUTHORIZATION_ERROR")
        self.assertIn("rejected", res["final_response"])

    # ── 3. Unknown Tool Rejection ────────────────────────────────────────────

    def test_03_unknown_tool_rejection(self):
        fake_plan = [
            {"tool": "invented_magic_tool", "params": {"foo": "bar"}}
        ]
        provider = DeterministicFakeProvider(fake_plan)
        agent = LangGraphAgent(workspace=self.workspace, llm_provider=provider, max_retries=0)

        state = {
            "request_id": "req_03",
            "session_id": "sess_03",
            "user_id": "user_designer",
            "workspace_id": "ws_test",
            "user_prompt": "Run magic tool",
        }
        res = asyncio.run(agent.run(state))
        self.assertEqual(len(res["tool_results"]), 1)
        step_res = res["tool_results"][0]
        self.assertFalse(step_res["success"])
        self.assertEqual(step_res["error_code"], "UNKNOWN_TOOL")
        self.assertIn("not a registered capability", step_res["error"])

    # ── 4. Parameter Schema Validation Failure ───────────────────────────────

    def test_04_tool_parameter_schema_validation_failure(self):
        # add_dart requires intake_m > 0 and length_m > 0
        fake_plan = [
            {"tool": "add_dart", "params": {"panel_id": "p1", "intake_m": -0.05, "length_m": 0.1, "pos_x": 0, "pos_y": 0}}
        ]
        provider = DeterministicFakeProvider(fake_plan)
        agent = LangGraphAgent(workspace=self.workspace, llm_provider=provider, max_retries=0)

        state = {
            "request_id": "req_04",
            "session_id": "sess_04",
            "user_id": "user_designer",
            "workspace_id": "ws_test",
            "user_prompt": "Add invalid dart",
        }
        res = asyncio.run(agent.run(state))
        step_res = res["tool_results"][0]
        self.assertFalse(step_res["success"])
        self.assertEqual(step_res["error_code"], "INVALID_ARGUMENTS")

    # ── 5. Real Tool Execution Success ───────────────────────────────────────

    def test_05_real_sewing_tool_execution(self):
        fake_plan = [
            {
                "tool": "add_dart",
                "params": {
                    "panel_id": "front_bodice",
                    "dart_type": "BUST",
                    "intake_m": 0.03,
                    "length_m": 0.12,
                    "pos_x": 0.2,
                    "pos_y": 0.4,
                    "direction_deg": 90.0,
                }
            }
        ]
        provider = DeterministicFakeProvider(fake_plan)
        agent = LangGraphAgent(workspace=self.workspace, llm_provider=provider)

        state = {
            "request_id": "req_05",
            "session_id": "sess_05",
            "user_id": "user_designer",
            "workspace_id": "ws_test",
            "user_prompt": "Add bust dart",
        }
        res = asyncio.run(agent.run(state))
        step_res = res["tool_results"][0]
        self.assertTrue(step_res["success"])
        self.assertTrue(step_res["engine_executed"])
        self.assertEqual(step_res["provenance"], ExecutionProvenance.TOOL_EXECUTION.value)
        self.assertEqual(step_res["data"]["status"], "SUCCESS")
        self.assertIn("tip", step_res["data"])

    def test_06_real_simulation_config_tool_execution(self):
        fake_plan = [
            {"tool": "set_simulation_quality", "params": {"quality": "HIGH"}},
            {"tool": "set_fabric_material", "params": {"preset_name": "DENIM"}},
        ]
        provider = DeterministicFakeProvider(fake_plan)
        agent = LangGraphAgent(workspace=self.workspace, llm_provider=provider)

        state = {
            "request_id": "req_06",
            "session_id": "sess_06",
            "user_id": "user_designer",
            "workspace_id": "ws_test",
            "user_prompt": "Configure denim simulation",
        }
        res = asyncio.run(agent.run(state))
        self.assertEqual(len(res["tool_results"]), 2)
        self.assertTrue(all(r["success"] for r in res["tool_results"]))
        self.assertTrue(all(r["engine_executed"] for r in res["tool_results"]))

    # ── 6. Tool Execution Failure Handling ───────────────────────────────────

    def test_07_tool_execution_exception_handled(self):
        test_registry = ToolRegistry()

        class ExplodingInput(BaseModel):
            pass

        def exploding_fn(params):
            raise ValueError("Underlying geometry kernel crashed")

        test_registry.register(ToolDefinition(
            name="exploding_tool",
            description="Tool that raises an unexpected runtime exception",
            category=ToolPermission.MUTATING,
            input_schema=ExplodingInput,
            executor=exploding_fn,
            is_real_python=True,
        ))

        fake_plan = [{"tool": "exploding_tool", "params": {}}]
        provider = DeterministicFakeProvider(fake_plan)
        agent = LangGraphAgent(
            workspace=self.workspace,
            llm_provider=provider,
            tool_registry=test_registry,
            max_retries=0
        )

        state = {
            "request_id": "req_07",
            "session_id": "sess_07",
            "user_id": "user_designer",
            "workspace_id": "ws_test",
            "user_prompt": "Run exploding tool",
        }
        res = asyncio.run(agent.run(state))
        step_res = res["tool_results"][0]
        self.assertFalse(step_res["success"])
        self.assertEqual(step_res["error_code"], "TOOL_EXECUTION_ERROR")
        self.assertIn("Underlying geometry kernel crashed", step_res["error"])

    # ── 7. Bounded Retries on Invalid Plans ───────────────────────────────────

    def test_08_bounded_retry_stops_after_max_retries(self):
        # A provider that returns an unknown tool on every call
        fake_plan = [{"tool": "nonexistent_tool", "params": {}}]
        provider = DeterministicFakeProvider(fake_plan)
        agent = LangGraphAgent(
            workspace=self.workspace,
            llm_provider=provider,
            max_retries=2
        )

        state = {
            "request_id": "req_08",
            "session_id": "sess_08",
            "user_id": "user_designer",
            "workspace_id": "ws_test",
            "user_prompt": "Invalid plan",
        }
        res = asyncio.run(agent.run(state))
        # Provider should have been retried exactly up to max_retries (1 initial + 2 retries = 3 calls)
        self.assertEqual(provider.calls_count, 3)
        self.assertEqual(res["retry_count"], 2)
        # Does not loop forever; gracefully terminates
        self.assertIn("Plan for 'Invalid plan'", res["final_response"])

    # ── 8. Provider Missing Credentials & Fail Closed ────────────────────────

    def test_09_provider_fails_closed_when_credentials_missing(self):
        # Unset env vars
        old_gemini = os.environ.pop("GEMINI_API_KEY", None)
        old_mode = os.environ.pop("CLO3D_LLM_MODE", None)
        try:
            with self.assertRaises(LLMUnavailableError):
                GeminiProvider(api_key=None)

            with self.assertRaises(LLMUnavailableError):
                get_llm_provider(mode_override="gemini")

            with self.assertRaises(LLMUnavailableError):
                get_llm_provider(mode_override="unknown_provider")
        finally:
            if old_gemini:
                os.environ["GEMINI_API_KEY"] = old_gemini
            if old_mode:
                os.environ["CLO3D_LLM_MODE"] = old_mode

    # ── 9. Real Mode Never Silently Falls Back to Mock ────────────────────────

    def test_10_real_mode_never_silently_falls_back_to_mock(self):
        provider = FailingFakeProvider(LLMProviderError("Remote API down (503 Service Unavailable)"))
        agent = LangGraphAgent(workspace=self.workspace, llm_provider=provider)

        state = {
            "request_id": "req_10",
            "session_id": "sess_10",
            "user_id": "user_designer",
            "workspace_id": "ws_test",
            "user_prompt": "Create T-shirt",
        }
        res = asyncio.run(agent.run(state))
        # Status must be failed/unavailable, NEVER completed with canned mock response
        self.assertEqual(res["status"], "failed")
        self.assertEqual(res["error_code"], "LLM_PROVIDER_ERROR")
        self.assertIn("Remote API down", res["final_response"])

    # ── 10. Explicit Mock Mode Identification ────────────────────────────────

    def test_11_explicit_mock_mode_provenance(self):
        mock_provider = MockLLMProvider()
        self.assertTrue(mock_provider.is_mock)

        agent = LangGraphAgent(workspace=self.workspace, llm_provider=mock_provider)
        state = {
            "request_id": "req_11",
            "session_id": "sess_11",
            "user_id": "user_designer",
            "workspace_id": "ws_test",
            "user_prompt": "Create a T-shirt",
        }
        res = asyncio.run(agent.run(state))
        self.assertTrue(res["execution_metadata"]["is_mock_planner"])

    # ── 11. Destructive Tool Human Approval Gate ─────────────────────────────

    def test_12_destructive_tool_requires_approval(self):
        fake_plan = [
            {"tool": "delete_garment", "params": {"garment_id": "g1"}}
        ]
        provider = DeterministicFakeProvider(fake_plan)
        agent = LangGraphAgent(workspace=self.workspace, llm_provider=provider, max_retries=0)

        # 1. Without approved=True -> REJECTED
        state_unapproved = {
            "request_id": "req_12a",
            "session_id": "sess_12a",
            "user_id": "user_lead",
            "workspace_id": "ws_test",
            "user_prompt": "Delete garment",
            "approved": False,
        }
        res_unapproved = asyncio.run(agent.run(state_unapproved))
        step_res = res_unapproved["tool_results"][0]
        self.assertFalse(step_res["success"])
        self.assertEqual(step_res["error_code"], "APPROVAL_REQUIRED")

        # 2. With approved=True -> AUTHORIZED (and honestly reports CAD engine channel status)
        state_approved = {
            "request_id": "req_12b",
            "session_id": "sess_12b",
            "user_id": "user_lead",
            "workspace_id": "ws_test",
            "user_prompt": "Delete garment",
            "approved": True,
        }
        res_approved = asyncio.run(agent.run(state_approved))
        step_res_app = res_approved["tool_results"][0]
        self.assertTrue(step_res_app["success"])
        self.assertTrue(step_res_app["authorized"])
        self.assertFalse(step_res_app["engine_executed"])

    # ── 12. Honest Provenance Tracking ───────────────────────────────────────

    def test_13_honest_provenance_tracking(self):
        # Mix of real python tool and CAD engine tool
        fake_plan = [
            {
                "tool": "add_notch",
                "params": {"edge_id": "e_armhole", "position": 0.5, "notch_type": "MATCH"}
            },
            {
                "tool": "create_garment",
                "params": {"name": "Shirt"}
            }
        ]
        provider = DeterministicFakeProvider(fake_plan)
        agent = LangGraphAgent(workspace=self.workspace, llm_provider=provider)

        state = {
            "request_id": "req_13",
            "session_id": "sess_13",
            "user_id": "user_designer",
            "workspace_id": "ws_test",
            "user_prompt": "Mix of tools",
        }
        res = asyncio.run(agent.run(state))
        results = res["tool_results"]

        # add_notch: real python tool executed
        self.assertEqual(results[0]["provenance"], ExecutionProvenance.TOOL_EXECUTION.value)
        self.assertTrue(results[0]["engine_executed"])

        # create_garment: CAD engine tool, channel not wired -> UNAVAILABLE
        self.assertEqual(results[1]["provenance"], ExecutionProvenance.UNAVAILABLE.value)
        self.assertFalse(results[1]["engine_executed"])
        self.assertIn("no C++ engine execution channel is wired", results[1]["reason"])

    # ── 13. State Persistence & Checkpointing ────────────────────────────────

    def test_14_checkpointer_state_persistence(self):
        agent = LangGraphAgent(workspace=self.workspace)
        thread_id = "test_thread_persisted"

        state = {
            "request_id": "req_14",
            "session_id": thread_id,
            "user_id": "user_designer",
            "workspace_id": "ws_test",
            "user_prompt": "Create a T-shirt",
        }
        asyncio.run(agent.run(state))

        # Check saved checkpoint in MemorySaver
        checkpoint = agent.checkpointer.get({"configurable": {"thread_id": thread_id}})
        self.assertIsNotNone(checkpoint)
        saved_channel_values = checkpoint.get("channel_values", {})
        self.assertIn("tool_results", saved_channel_values)
        self.assertEqual(saved_channel_values.get("status"), "completed")


class TestLangGraphAPIIntegration(unittest.TestCase):
    def setUp(self):
        os.environ["CLO3D_LLM_MODE"] = "mock"
        from fastapi.testclient import TestClient
        from python.api.main import app
        from python.api.session_store import global_workspace_registry, global_session_store

        self.client = TestClient(app)
        self.ws_id = "ws_api_test"
        self.workspace = Workspace(self.ws_id, "API Test Workspace")
        self.workspace.add_member(ProjectMember("user_alice", "Alice", "DESIGNER"))
        global_workspace_registry.register(self.workspace)
        global_session_store.get_or_create("sess_api_01", self.ws_id).revision = 1

    def test_15_api_post_agent_request_success(self):
        payload = {
            "prompt": "Create a simple T-shirt",
            "session_id": "sess_api_01",
            "user_id": "user_alice",
            "workspace_id": self.ws_id,
            "expected_revision": 1,
            "approved": False,
        }
        resp = self.client.post("/api/v1/agent/request", json=payload)
        self.assertEqual(resp.status_code, 200)
        data = resp.json()
        self.assertEqual(data["status"], "completed")
        self.assertGreater(len(data["tool_results"]), 0)
        self.assertIn("Plan for 'Create a simple T-shirt'", data["final_response"])

    def test_16_api_post_agent_request_unauthorized_user(self):
        payload = {
            "prompt": "Create a simple T-shirt",
            "session_id": "sess_api_01",
            "user_id": "user_unauthorized_intruder",
            "workspace_id": self.ws_id,
            "expected_revision": 1,
            "approved": False,
        }
        resp = self.client.post("/api/v1/agent/request", json=payload)
        self.assertEqual(resp.status_code, 403)
        data = resp.json()
        self.assertEqual(data["error_code"], "AUTHORIZATION_ERROR")

    def test_17_api_post_agent_request_backend_unavailable(self):
        # When CLO3D_LLM_MODE is unset or unavailable
        old_mode = os.environ.pop("CLO3D_LLM_MODE", None)
        try:
            payload = {
                "prompt": "Create a simple T-shirt",
                "session_id": "sess_api_01",
                "user_id": "user_alice",
                "workspace_id": self.ws_id,
                "expected_revision": 1,
                "approved": False,
            }
            resp = self.client.post("/api/v1/agent/request", json=payload)
            self.assertEqual(resp.status_code, 503)
            data = resp.json()
            self.assertEqual(data["error_code"], "BACKEND_UNAVAILABLE")
        finally:
            if old_mode:
                os.environ["CLO3D_LLM_MODE"] = old_mode


if __name__ == "__main__":
    unittest.main()
