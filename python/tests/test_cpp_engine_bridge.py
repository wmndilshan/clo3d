"""
Automated Test Suite for C++ Garment Engine Bridge.

Verifies:
1. Real C++ engine execution (clo3d_engine_cli.exe) for parametric t-shirt pattern generation and mesh generation.
2. Parameter validation and rejection of malformed requests by both Python schema and C++ engine.
3. Explicit honest error reporting for engine unavailability, timeout, crash, and malformed output.
4. Agent never claims engine_executed: True unless real C++ engine actually ran.
5. End-to-end FastAPI agent invocation connects to the C++ engine.
"""
import os
import asyncio
import unittest
from typing import Dict, Any, List, Optional
from fastapi.testclient import TestClient

from python.cad.engine_client import (
    EngineClient, global_engine_client, EngineError,
    EngineUnavailableError, EngineTimeoutError, EngineCrashError,
    EngineMalformedOutputError
)
from python.agent.langgraph_agent import LangGraphAgent
from python.agent.graph_state import ExecutionProvenance
from python.agent.tool_registry import global_tool_registry, ToolRegistry
from python.workspace.workspace_model import Workspace, ProjectMember
from python.providers.llm_provider import LLMProvider, MockLLMProvider
from python.api.main import app
from python.api.session_store import global_session_store, global_workspace_registry


class DeterministicScriptedProvider(LLMProvider):
    """Deterministic LLM provider for tests."""
    def __init__(self, plan: List[Dict[str, Any]]):
        self.plan = plan

    @property
    def is_mock(self) -> bool:
        return False

    async def generate_plan(
        self,
        prompt: str,
        scene_snapshot: Dict[str, Any],
        available_tools: Optional[List[str]] = None
    ) -> List[Dict[str, Any]]:
        return self.plan


class MockTransportEngineClient:
    """Mocked transport engine client to simulate network/process failures."""
    def __init__(self, failure_type: Optional[str] = None):
        self.failure_type = failure_type
        self.binary_path = "mock/clo3d_engine_cli.exe"

    def is_available(self) -> bool:
        return self.failure_type != "unavailable"

    async def execute_tool(
        self,
        name: str,
        params: Optional[Dict[str, Any]] = None,
        expected_revision: int = 0,
        request_id: Optional[str] = None,
        timeout_s: float = 5.0,
    ) -> Dict[str, Any]:
        if self.failure_type == "timeout":
            raise EngineTimeoutError(f"C++ engine tool '{name}' timed out after {timeout_s}s")
        if self.failure_type == "crash":
            raise EngineCrashError("C++ engine exited with code 139 (SIGSEGV). Stderr: segmentation fault")
        if self.failure_type == "malformed":
            raise EngineMalformedOutputError("Failed to parse C++ engine JSON response: invalid literal")
        return {"success": True, "currentRevision": 2, "data": {"panels_created": 4}, "error": "", "errorCode": ""}


class TestCppEngineBridge(unittest.TestCase):
    """Tests connecting Python agent layer to compiled C++ Garment Engine."""

    def setUp(self):
        os.environ["CLO3D_LLM_MODE"] = "mock"
        self.workspace = Workspace("ws_cpp_test", "C++ Test Workspace")
        self.workspace.add_member(ProjectMember("user_lead", "Lead Engineer", "ADMIN"))
        self.workspace.add_member(ProjectMember("user_designer", "Fashion Designer", "DESIGNER"))
        self.workspace.add_member(ProjectMember("user_viewer", "Viewer", "VIEWER"))

        # Verify real compiled binary is present
        self.engine_client = global_engine_client
        self.assertTrue(
            self.engine_client.is_available(),
            f"Compiled C++ engine binary not found at '{self.engine_client.binary_path}'"
        )

    # ── 1. Real Engine Direct Execution Tests ─────────────────────────────────

    def test_01_real_engine_generate_parametric_tshirt(self):
        """Verifies real C++ engine execution creates 4 panels with revision bump."""
        res = asyncio.run(self.engine_client.execute_tool(
            "generate_parametric_tshirt",
            {"body_length": 0.72, "body_width": 0.52, "sleeve_length": 0.25}
        ))
        self.assertTrue(res.get("success"), f"Execution failed: {res}")
        self.assertGreaterEqual(res.get("currentRevision", 0), 1)
        data = res.get("data", {})
        self.assertEqual(data.get("panels_created"), 4)
        self.assertIn("garment_id", data)

    def test_02_real_engine_generate_mesh(self):
        """Verifies real C++ ear-clipping triangulation computes vertex count."""
        res = asyncio.run(self.engine_client.execute_tool("generate_mesh", {}))
        self.assertTrue(res.get("success"), f"Mesh generation failed: {res}")
        data = res.get("data", {})
        self.assertEqual(data.get("status"), "generated")
        self.assertGreater(data.get("total_vertices", 0), 0)

    def test_03_real_engine_inspect_scene(self):
        """Verifies real C++ inspect_scene returns valid scene structure."""
        res = asyncio.run(self.engine_client.execute_tool("inspect_scene", {}))
        self.assertTrue(res.get("success"), f"Inspect scene failed: {res}")
        data = res.get("data", {})
        self.assertIn("scene_revision", data)

    def test_04_real_engine_rejects_negative_parameters(self):
        """Verifies C++ engine rejects negative dimensions with INVALID_ARGUMENTS."""
        res = asyncio.run(self.engine_client.execute_tool(
            "generate_parametric_tshirt",
            {"body_length": -0.5}
        ))
        self.assertFalse(res.get("success"))
        self.assertEqual(res.get("errorCode"), "INVALID_ARGUMENTS")
        self.assertIn("body_length", res.get("error", ""))

    # ── 2. LangGraph Agent Real Engine Integration Tests ──────────────────────

    def test_05_agent_executes_real_cpp_engine_tool(self):
        """Verifies LangGraph agent executes real C++ engine tool and sets engine_executed=True."""
        plan = [
            {"tool": "generate_parametric_tshirt", "params": {"body_length": 0.70, "body_width": 0.50}}
        ]
        provider = DeterministicScriptedProvider(plan)
        agent = LangGraphAgent(
            workspace=self.workspace,
            llm_provider=provider,
            engine_client=self.engine_client,
        )

        state = {
            "request_id": "req_cpp_01",
            "session_id": "sess_01",
            "user_id": "user_designer",
            "workspace_id": "ws_cpp_test",
            "user_prompt": "Generate parametric t-shirt",
            "scene_revision": 1,
        }
        res = asyncio.run(agent.run(state))
        self.assertEqual(res.get("status"), "completed")
        tool_results = res.get("tool_results", [])
        self.assertEqual(len(tool_results), 1)
        r = tool_results[0]
        self.assertTrue(r.get("success"))
        self.assertTrue(r.get("authorized"))
        self.assertTrue(r.get("engine_executed"), "Must claim engine_executed=True for real C++ engine run")
        self.assertEqual(r.get("provenance"), ExecutionProvenance.TOOL_EXECUTION.value)
        self.assertEqual(r.get("data", {}).get("panels_created"), 4)

    def test_06_agent_rejects_malformed_arguments_before_engine(self):
        """Verifies agent schema validation rejects negative parameters with engine_executed=False."""
        plan = [
            {"tool": "generate_parametric_tshirt", "params": {"body_length": -0.70}}
        ]
        provider = DeterministicScriptedProvider(plan)
        agent = LangGraphAgent(
            workspace=self.workspace,
            llm_provider=provider,
            engine_client=self.engine_client,
            max_retries=0,
        )

        state = {
            "request_id": "req_cpp_02",
            "session_id": "sess_02",
            "user_id": "user_designer",
            "workspace_id": "ws_cpp_test",
            "user_prompt": "Generate invalid t-shirt",
            "scene_revision": 1,
        }
        res = asyncio.run(agent.run(state))
        tool_results = res.get("tool_results", [])
        self.assertEqual(len(tool_results), 1)
        r = tool_results[0]
        self.assertFalse(r.get("success"))
        self.assertFalse(r.get("engine_executed"))
        self.assertEqual(r.get("error_code"), "INVALID_ARGUMENTS")

    def test_07_unwired_cad_tools_do_not_claim_engine_executed(self):
        """Verifies unwired CAD tools honestly report engine_executed=False with UNAVAILABLE provenance."""
        plan = [
            {"tool": "create_garment", "params": {"name": "Test Shirt"}}
        ]
        provider = DeterministicScriptedProvider(plan)
        agent = LangGraphAgent(
            workspace=self.workspace,
            llm_provider=provider,
            engine_client=self.engine_client,
        )

        state = {
            "request_id": "req_cpp_03",
            "session_id": "sess_03",
            "user_id": "user_designer",
            "workspace_id": "ws_cpp_test",
            "user_prompt": "Create base garment",
            "scene_revision": 1,
        }
        res = asyncio.run(agent.run(state))
        r = res.get("tool_results", [])[0]
        self.assertTrue(r.get("success"))
        self.assertFalse(r.get("engine_executed"), "Unwired tools must not claim engine_executed")
        self.assertEqual(r.get("provenance"), ExecutionProvenance.UNAVAILABLE.value)

    # ── 3. Failure & Mocked Transport Tests (Failure Handling) ─────────────────

    def test_08_unavailable_engine_fails_closed_honestly(self):
        """Verifies missing binary reports honest ENGINE_UNAVAILABLE with engine_executed=False."""
        unavailable_client = EngineClient(bin_path="C:/nonexistent/clo3d_engine_cli.exe")
        plan = [
            {"tool": "generate_parametric_tshirt", "params": {"body_length": 0.70}}
        ]
        provider = DeterministicScriptedProvider(plan)
        agent = LangGraphAgent(
            workspace=self.workspace,
            llm_provider=provider,
            engine_client=unavailable_client,
        )

        state = {
            "request_id": "req_cpp_04",
            "session_id": "sess_04",
            "user_id": "user_designer",
            "workspace_id": "ws_cpp_test",
            "user_prompt": "Generate t-shirt",
            "scene_revision": 1,
        }
        res = asyncio.run(agent.run(state))
        r = res.get("tool_results", [])[0]
        self.assertFalse(r.get("success"))
        self.assertFalse(r.get("engine_executed"))
        self.assertEqual(r.get("error_code"), "ENGINE_UNAVAILABLE")
        self.assertEqual(r.get("provenance"), ExecutionProvenance.UNAVAILABLE.value)

    def test_09_engine_timeout_fails_explicitly(self):
        """Verifies transport timeout produces explicit ENGINE_TIMEOUT and engine_executed=False."""
        timeout_client = MockTransportEngineClient(failure_type="timeout")
        plan = [
            {"tool": "generate_parametric_tshirt", "params": {"body_length": 0.70}}
        ]
        provider = DeterministicScriptedProvider(plan)
        agent = LangGraphAgent(
            workspace=self.workspace,
            llm_provider=provider,
            engine_client=timeout_client,  # type: ignore
        )

        state = {
            "request_id": "req_cpp_05",
            "session_id": "sess_05",
            "user_id": "user_designer",
            "workspace_id": "ws_cpp_test",
            "user_prompt": "Generate t-shirt",
            "scene_revision": 1,
        }
        res = asyncio.run(agent.run(state))
        r = res.get("tool_results", [])[0]
        self.assertFalse(r.get("success"))
        self.assertFalse(r.get("engine_executed"))
        self.assertEqual(r.get("error_code"), "ENGINE_TIMEOUT")
        self.assertIn("timed out", r.get("error", ""))

    def test_10_engine_crash_fails_explicitly(self):
        """Verifies transport crash produces explicit ENGINE_CRASH and engine_executed=False."""
        crash_client = MockTransportEngineClient(failure_type="crash")
        plan = [
            {"tool": "generate_parametric_tshirt", "params": {"body_length": 0.70}}
        ]
        provider = DeterministicScriptedProvider(plan)
        agent = LangGraphAgent(
            workspace=self.workspace,
            llm_provider=provider,
            engine_client=crash_client,  # type: ignore
        )

        state = {
            "request_id": "req_cpp_06",
            "session_id": "sess_06",
            "user_id": "user_designer",
            "workspace_id": "ws_cpp_test",
            "user_prompt": "Generate t-shirt",
            "scene_revision": 1,
        }
        res = asyncio.run(agent.run(state))
        r = res.get("tool_results", [])[0]
        self.assertFalse(r.get("success"))
        self.assertFalse(r.get("engine_executed"))
        self.assertEqual(r.get("error_code"), "ENGINE_CRASH")
        self.assertIn("segmentation fault", r.get("error", ""))

    def test_11_engine_malformed_output_fails_explicitly(self):
        """Verifies unparseable engine output produces ENGINE_OUTPUT_MALFORMED."""
        malformed_client = MockTransportEngineClient(failure_type="malformed")
        plan = [
            {"tool": "generate_parametric_tshirt", "params": {"body_length": 0.70}}
        ]
        provider = DeterministicScriptedProvider(plan)
        agent = LangGraphAgent(
            workspace=self.workspace,
            llm_provider=provider,
            engine_client=malformed_client,  # type: ignore
        )

        state = {
            "request_id": "req_cpp_07",
            "session_id": "sess_07",
            "user_id": "user_designer",
            "workspace_id": "ws_cpp_test",
            "user_prompt": "Generate t-shirt",
            "scene_revision": 1,
        }
        res = asyncio.run(agent.run(state))
        r = res.get("tool_results", [])[0]
        self.assertFalse(r.get("success"))
        self.assertFalse(r.get("engine_executed"))
        self.assertEqual(r.get("error_code"), "ENGINE_OUTPUT_MALFORMED")

    # ── 4. FastAPI End-to-End API Integration Test ─────────────────────────────

    def test_12_fastapi_agent_request_invokes_real_cpp_engine(self):
        """Verifies POST /api/v1/agent/request triggers real C++ engine tool execution."""
        global_workspace_registry.register(self.workspace)
        rec = global_session_store.get_or_create("session_api_cpp_01", self.workspace.workspace_id)
        rec.revision = 1

        client = TestClient(app)
        payload = {
            "workspace_id": self.workspace.workspace_id,
            "session_id": "session_api_cpp_01",
            "user_id": "user_designer",
            "expected_revision": 1,
            "prompt": "Create parametric t-shirt with real C++ CAD engine",
        }
        response = client.post("/api/v1/agent/request", json=payload)
        self.assertEqual(response.status_code, 200, response.text)
        data = response.json()
        self.assertEqual(data.get("status"), "completed")

        tool_results = data.get("tool_results", [])
        self.assertGreater(len(tool_results), 0)

        # Locate generate_parametric_tshirt tool result
        tshirt_results = [r for r in tool_results if r.get("tool") == "generate_parametric_tshirt"]
        self.assertEqual(len(tshirt_results), 1)
        res = tshirt_results[0]
        self.assertTrue(res.get("success"))
        self.assertTrue(res.get("engine_executed"), "API route must execute real C++ engine")
        self.assertEqual(res.get("data", {}).get("panels_created"), 4)


if __name__ == "__main__":
    unittest.main()
