"""
Agent tool-execution graph backed by LangGraph.

Delegates execution to the compiled LangGraphAgent StateGraph while
maintaining full API and test compatibility.
"""
from typing import Dict, Any, Optional, Callable, Awaitable
from python.schemas.agent_state import GarmentAgentState
from python.workspace.workspace_model import Workspace
from python.jobs.job_manager import JobManager, global_job_manager
from python.providers.llm_provider import get_llm_provider, LLMUnavailableError, LLMProvider
from python.cad.engine_client import EngineClient
from python.agent.langgraph_agent import LangGraphAgent


class GarmentAgentGraph:
    """
    Adapter preserving the GarmentAgentGraph interface used by the API and tests,
    delegating to the compiled LangGraph workflow.
    """

    def __init__(
        self,
        workspace: Workspace,
        job_manager: Optional[JobManager] = None,
        broadcast_cb: Optional[Callable[[Dict[str, Any]], Awaitable[None]]] = None,
        llm_provider: Optional[LLMProvider] = None,
        engine_client: Optional[EngineClient] = None,
    ):
        # Fail closed immediately if no LLM provider is configured
        self.llm = llm_provider or get_llm_provider()
        self.workspace = workspace
        self.job_manager = job_manager or global_job_manager
        self.broadcast_cb = broadcast_cb
        self.engine_client = engine_client

        # Compiled LangGraph agent
        self.agent = LangGraphAgent(
            workspace=self.workspace,
            llm_provider=self.llm,
            job_manager=self.job_manager,
            engine_client=self.engine_client,
            broadcast_cb=self.broadcast_cb,
        )

    async def run(self, state: GarmentAgentState) -> GarmentAgentState:
        initial_state = {
            "request_id": state.request_id,
            "session_id": state.session_id,
            "user_id": state.user_id,
            "workspace_id": state.workspace_id,
            "approved": state.approved,
            "user_prompt": state.user_prompt,
            "scene_revision": state.scene_revision,
            "scene_snapshot": state.scene_snapshot or {"scene_revision": state.scene_revision, "garment": "active"},
            "tool_results": list(state.tool_results),
            "tool_history": list(state.tool_history),
            "job_ids": list(state.job_ids),
        }

        result = await self.agent.run(initial_state)

        # Map LangGraph outputs back onto GarmentAgentState
        state.plan = result.get("raw_plan", [])
        state.tool_results = result.get("tool_results", [])
        state.tool_history = result.get("tool_history", [])
        state.job_ids = result.get("job_ids", [])
        state.final_response = result.get("final_response", "")

        if result.get("status") in ("failed", "rejected", "unavailable"):
            state.error = result.get("final_response")

        return state
