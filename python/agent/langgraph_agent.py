"""
Genuine LangGraph-based AI Agent Architecture for CLO3D.

Constructs and compiles an explicit LangGraph StateGraph with:
- Strict request validation
- Real LLM planning (or explicit mock mode)
- Strict plan & schema validation against registered tools
- Bounded retries for invalid plans
- Real tool execution with genuine provenance tracking
- Cooperative background job dispatch for LONG_RUNNING tasks
- Honest status reporting when underlying engine channels are not wired
- State checkpointing via MemorySaver
"""
import asyncio
import logging
from typing import Dict, Any, List, Optional, Callable, Awaitable

from langgraph.graph import StateGraph, START, END
from langgraph.checkpoint.memory import MemorySaver

from python.agent.graph_state import (
    AgentGraphState, PlanStep, ToolExecutionResult, ExecutionProvenance
)
from python.agent.tool_registry import global_tool_registry, ToolRegistry
from python.schemas.tool_schemas import ToolPermission
from python.schemas.tool_permissions import permission_for, CATEGORY_REQUIRED_PERMISSION
from python.workspace.permissions import PermissionMatrix
from python.workspace.workspace_model import Workspace
from python.agent.governance import AIGovernancePolicy
from python.providers.llm_provider import (
    LLMProvider, get_llm_provider, LLMUnavailableError, LLMProviderError
)
from python.jobs.job_manager import JobManager, global_job_manager
from python.cad.engine_client import (
    EngineClient, global_engine_client, EngineError,
    EngineUnavailableError, EngineTimeoutError, EngineCrashError,
    EngineMalformedOutputError
)

logger = logging.getLogger("clo3d.agent.langgraph")


async def _default_long_running_work(
    tool_name: str,
    params: Dict[str, Any],
    is_cancelled: Optional[Callable[[], bool]] = None
) -> Dict[str, Any]:
    """Cooperative background worker for LONG_RUNNING jobs."""
    max_wait_iterations = 20
    for _ in range(max_wait_iterations):
        if is_cancelled and is_cancelled():
            return {
                "status": "cancelled",
                "tool": tool_name,
                "reason": "job was explicitly cancelled"
            }
        await asyncio.sleep(0.05)
    return {
        "status": "completed",
        "engine_executed": False,
        "tool": tool_name,
        "params": params,
        "reason": "job lifecycle (creation/running/cancellation/completion) is real; "
                  "no C++ engine execution channel is wired to actually perform this "
                  "tool's work yet (Phase 27 Step 9)",
    }


class LangGraphAgent:
    """
    Production-grade agent orchestrator powered by LangGraph.
    """

    def __init__(
        self,
        workspace: Workspace,
        llm_provider: Optional[LLMProvider] = None,
        tool_registry: Optional[ToolRegistry] = None,
        job_manager: Optional[JobManager] = None,
        engine_client: Optional[EngineClient] = None,
        broadcast_cb: Optional[Callable[[Dict[str, Any]], Awaitable[None]]] = None,
        checkpointer: Optional[Any] = None,
        max_retries: int = 2
    ):
        self.workspace = workspace
        self.llm = llm_provider or get_llm_provider()
        self.tool_registry = tool_registry or global_tool_registry
        self.job_manager = job_manager or global_job_manager
        self.engine_client = engine_client or global_engine_client
        self.broadcast_cb = broadcast_cb
        self.max_retries = max_retries
        self.checkpointer = checkpointer or MemorySaver()

        # Build and compile graph
        self.graph = self._build_graph().compile(checkpointer=self.checkpointer)

    def _build_graph(self) -> StateGraph:
        builder = StateGraph(AgentGraphState)

        # Register nodes
        builder.add_node("validate_request", self._node_validate_request)
        builder.add_node("generate_plan", self._node_generate_plan)
        builder.add_node("validate_plan", self._node_validate_plan)
        builder.add_node("execute_tools", self._node_execute_tools)
        builder.add_node("construct_response", self._node_construct_response)
        builder.add_node("handle_failure", self._node_handle_failure)

        # Graph transitions
        builder.add_edge(START, "validate_request")

        builder.add_conditional_edges(
            "validate_request",
            self._route_after_request_validation,
            {
                "generate_plan": "generate_plan",
                "handle_failure": "handle_failure",
            }
        )

        builder.add_conditional_edges(
            "generate_plan",
            self._route_after_plan_generation,
            {
                "validate_plan": "validate_plan",
                "handle_failure": "handle_failure",
            }
        )

        builder.add_conditional_edges(
            "validate_plan",
            self._route_after_plan_validation,
            {
                "execute_tools": "execute_tools",
                "generate_plan": "generate_plan",  # bounded retry
                "handle_failure": "handle_failure",
            }
        )

        builder.add_edge("execute_tools", "construct_response")
        builder.add_edge("handle_failure", "construct_response")
        builder.add_edge("construct_response", END)

        return builder

    # ─── Node Implementations ────────────────────────────────────────────────

    async def _node_validate_request(self, state: AgentGraphState) -> Dict[str, Any]:
        user_id = state.get("user_id", "")
        prompt = state.get("user_prompt", "")

        # 1. Workspace membership & base project viewing permission check
        if not PermissionMatrix.check_permission(self.workspace, user_id, "VIEW_PROJECT"):
            return {
                "status": "rejected",
                "error_code": "AUTHORIZATION_ERROR",
                "errors": [f"User '{user_id}' is not authorized to view workspace '{self.workspace.workspace_id}'."],
            }

        # 2. Prompt sanitization
        safe_prompt = AIGovernancePolicy.sanitize_untrusted_text(prompt)

        # 3. Snapshot context
        scene_snapshot = state.get("scene_snapshot") or {
            "scene_revision": state.get("scene_revision", 1),
            "garment": "active",
        }

        return {
            "user_prompt": safe_prompt,
            "scene_snapshot": scene_snapshot,
            "retry_count": state.get("retry_count", 0),
            "max_retries": state.get("max_retries", self.max_retries),
            "tool_results": state.get("tool_results", []),
            "tool_history": state.get("tool_history", []),
            "job_ids": state.get("job_ids", []),
            "errors": [],
            "status": "in_progress",
        }

    async def _node_generate_plan(self, state: AgentGraphState) -> Dict[str, Any]:
        prompt = state.get("user_prompt", "")
        scene_snapshot = state.get("scene_snapshot", {})
        available_tools = list(self.tool_registry.list_tools().keys())

        # If previous validation failed, include error hints in prompt for retry
        errors = state.get("errors", [])
        if errors and state.get("retry_count", 0) > 0:
            retry_hint = f"\nPrevious attempt had issues: {'; '.join(errors)}. Please correct them."
            prompt = f"{prompt}{retry_hint}"

        try:
            plan = await self.llm.generate_plan(prompt, scene_snapshot, available_tools)
            if not isinstance(plan, list):
                return {
                    "status": "failed",
                    "error_code": "INVALID_PLAN",
                    "errors": [f"LLM generated non-list plan: {type(plan)}"],
                }
            return {
                "raw_plan": plan,
                "should_retry": False,
                "status": "in_progress",
            }
        except LLMUnavailableError as e:
            return {
                "status": "unavailable",
                "error_code": "BACKEND_UNAVAILABLE",
                "errors": [str(e)],
            }
        except (LLMProviderError, Exception) as e:
            return {
                "status": "failed",
                "error_code": "LLM_PROVIDER_ERROR",
                "errors": [f"LLM planning failed: {str(e)}"],
            }

    async def _node_validate_plan(self, state: AgentGraphState) -> Dict[str, Any]:
        raw_plan = state.get("raw_plan", [])
        user_id = state.get("user_id", "")
        approved = state.get("approved", False)

        validated_steps: List[Dict[str, Any]] = []
        validation_errors: List[str] = []

        for step in raw_plan:
            if not isinstance(step, dict) or "tool" not in step:
                validation_errors.append(f"Malformed plan step: {step}")
                continue

            tool_name = step["tool"]
            params = step.get("params", {})

            # 1. Registered tool check
            if not self.tool_registry.is_registered(tool_name):
                validation_errors.append(f"Unknown tool '{tool_name}'")
                validated_steps.append({
                    "tool": tool_name,
                    "params": params,
                    "valid": False,
                    "error_code": "UNKNOWN_TOOL",
                    "error": f"Tool '{tool_name}' is not a registered capability."
                })
                continue

            # 2. Parameter schema validation
            is_valid, validated_args, err_msg = self.tool_registry.validate_args(tool_name, params)
            if not is_valid:
                validation_errors.append(err_msg)
                validated_steps.append({
                    "tool": tool_name,
                    "params": params,
                    "valid": False,
                    "error_code": "INVALID_ARGUMENTS",
                    "error": err_msg
                })
                continue

            # 3. Category & Governance Permission Check
            tool_def = self.tool_registry.get(tool_name)
            category = tool_def.category if tool_def else permission_for(tool_name)
            required_permission = CATEGORY_REQUIRED_PERMISSION[category]
            allowed = AIGovernancePolicy.validate_action(
                self.workspace, user_id, required_permission, self.workspace.workspace_id
            )
            if not allowed:
                validated_steps.append({
                    "tool": tool_name,
                    "params": params,
                    "valid": False,
                    "error_code": "FORBIDDEN",
                    "error": f"User '{user_id}' lacks '{required_permission}' required for {category.value} tool '{tool_name}'."
                })
                continue

            # 4. Destructive tool human approval gate
            if category == ToolPermission.DESTRUCTIVE and not approved:
                validated_steps.append({
                    "tool": tool_name,
                    "params": params,
                    "valid": False,
                    "error_code": "APPROVAL_REQUIRED",
                    "error": f"DESTRUCTIVE tool '{tool_name}' requires explicit human approval (approved=True on request)."
                })
                continue

            # Validated successfully
            validated_steps.append({
                "tool": tool_name,
                "params": validated_args.model_dump() if validated_args else params,
                "valid": True,
                "category": category,
            })

        # Bounded retry bookkeeping
        retry_count = state.get("retry_count", 0)
        max_retries = state.get("max_retries", self.max_retries)
        if validation_errors and retry_count < max_retries:
            return {
                "validated_plan": validated_steps,
                "errors": validation_errors,
                "retry_count": retry_count + 1,
                "should_retry": True,
            }

        return {
            "validated_plan": validated_steps,
            "errors": validation_errors,
            "should_retry": False,
            "status": "in_progress"
        }

    async def _node_execute_tools(self, state: AgentGraphState) -> Dict[str, Any]:
        validated_plan = state.get("validated_plan", [])
        tool_results = list(state.get("tool_results", []))
        tool_history = list(state.get("tool_history", []))
        job_ids = list(state.get("job_ids", []))
        provenance = (
            ExecutionProvenance.MOCK
            if getattr(self.llm, "is_mock", False)
            else ExecutionProvenance.TOOL_EXECUTION
        )

        for step in validated_plan:
            tool_name = step["tool"]
            params = step.get("params", {})
            step_record = {"tool": tool_name, "params": params}
            tool_history.append(step_record)

            # Step failed validation/authorization
            if not step.get("valid", False):
                res = ToolExecutionResult(
                    tool=tool_name,
                    success=False,
                    authorized=False,
                    error_code=step.get("error_code", "VALIDATION_ERROR"),
                    error=step.get("error", "Plan step failed validation."),
                    provenance=provenance,
                    engine_executed=False,
                )
                tool_results.append(res.to_dict())
                continue

            category = step.get("category", permission_for(tool_name))
            tool_def = self.tool_registry.get(tool_name)

            # Case A: LONG_RUNNING tools -> JobManager
            if category == ToolPermission.LONG_RUNNING:
                job = self.job_manager.create_job(
                    tool_name,
                    workspace_id=self.workspace.workspace_id,
                    user_id=state.get("user_id", ""),
                )
                job_ids.append(job.job_id)

                asyncio.create_task(
                    self.job_manager.execute_job(
                        job.job_id,
                        lambda is_cancelled=None: _default_long_running_work(tool_name, params, is_cancelled),
                        self.broadcast_cb,
                    )
                )

                res = ToolExecutionResult(
                    tool=tool_name,
                    success=True,
                    authorized=True,
                    dispatched_to_job=True,
                    job_id=job.job_id,
                    job_status_url=f"/api/v1/jobs/{job.job_id}",
                    data={"job_id": job.job_id, "status": "RUNNING"},
                    provenance=provenance,
                    engine_executed=False,
                )
                tool_results.append(res.to_dict())
                continue

            # Case B: Real Python tools with an executor
            if tool_def and tool_def.executor and tool_def.is_real_python:
                try:
                    out = tool_def.executor(params)
                    res = ToolExecutionResult(
                        tool=tool_name,
                        success=True,
                        authorized=True,
                        data=out if isinstance(out, dict) else {"result": out},
                        provenance=ExecutionProvenance.TOOL_EXECUTION,
                        engine_executed=True,
                    )
                    tool_results.append(res.to_dict())
                except Exception as e:
                    res = ToolExecutionResult(
                        tool=tool_name,
                        success=False,
                        authorized=True,
                        error=f"Tool execution exception: {str(e)}",
                        error_code="TOOL_EXECUTION_ERROR",
                        provenance=ExecutionProvenance.TOOL_EXECUTION,
                        engine_executed=False,
                    )
                    tool_results.append(res.to_dict())
                continue

            # Case C: CAD engine tools wired via C++ engine bridge
            if tool_def and tool_def.has_engine_bridge:
                if not self.engine_client.is_available():
                    res = ToolExecutionResult(
                        tool=tool_name,
                        success=False,
                        authorized=True,
                        engine_executed=False,
                        error=f"C++ engine binary is unavailable at '{self.engine_client.binary_path}'",
                        error_code="ENGINE_UNAVAILABLE",
                        provenance=ExecutionProvenance.UNAVAILABLE,
                    )
                    tool_results.append(res.to_dict())
                    continue

                try:
                    engine_out = await self.engine_client.execute_tool(
                        name=tool_name,
                        params=params,
                        expected_revision=state.get("scene_revision", 0),
                        request_id=state.get("request_id"),
                    )
                    is_success = engine_out.get("success", False)
                    if is_success:
                        res = ToolExecutionResult(
                            tool=tool_name,
                            success=True,
                            authorized=True,
                            data=engine_out.get("data", {}),
                            provenance=ExecutionProvenance.TOOL_EXECUTION,
                            engine_executed=True,
                        )
                    else:
                        res = ToolExecutionResult(
                            tool=tool_name,
                            success=False,
                            authorized=True,
                            error=engine_out.get("error", "Engine execution returned failure"),
                            error_code=engine_out.get("errorCode", "ENGINE_EXECUTION_ERROR"),
                            provenance=ExecutionProvenance.TOOL_EXECUTION,
                            engine_executed=False,
                        )
                    tool_results.append(res.to_dict())
                except EngineTimeoutError as e:
                    res = ToolExecutionResult(
                        tool=tool_name,
                        success=False,
                        authorized=True,
                        error=str(e),
                        error_code="ENGINE_TIMEOUT",
                        provenance=ExecutionProvenance.TOOL_EXECUTION,
                        engine_executed=False,
                    )
                    tool_results.append(res.to_dict())
                except EngineCrashError as e:
                    res = ToolExecutionResult(
                        tool=tool_name,
                        success=False,
                        authorized=True,
                        error=str(e),
                        error_code="ENGINE_CRASH",
                        provenance=ExecutionProvenance.TOOL_EXECUTION,
                        engine_executed=False,
                    )
                    tool_results.append(res.to_dict())
                except EngineMalformedOutputError as e:
                    res = ToolExecutionResult(
                        tool=tool_name,
                        success=False,
                        authorized=True,
                        error=str(e),
                        error_code="ENGINE_OUTPUT_MALFORMED",
                        provenance=ExecutionProvenance.TOOL_EXECUTION,
                        engine_executed=False,
                    )
                    tool_results.append(res.to_dict())
                except Exception as e:
                    res = ToolExecutionResult(
                        tool=tool_name,
                        success=False,
                        authorized=True,
                        error=f"Engine bridge invocation failed: {str(e)}",
                        error_code="ENGINE_BRIDGE_ERROR",
                        provenance=ExecutionProvenance.TOOL_EXECUTION,
                        engine_executed=False,
                    )
                    tool_results.append(res.to_dict())
                continue

            # Case D: CAD engine tools without an engine bridge wired yet
            # Honestly report that authorization passed, but CAD engine channel is not wired
            res = ToolExecutionResult(
                tool=tool_name,
                success=True,
                authorized=True,
                engine_executed=False,
                reason="authorization passed; no C++ engine execution channel is wired for this operation yet",
                data={"params": params},
                provenance=ExecutionProvenance.UNAVAILABLE,
            )
            tool_results.append(res.to_dict())

        return {
            "tool_results": tool_results,
            "tool_history": tool_history,
            "job_ids": job_ids,
            "status": "completed",
        }

    async def _node_construct_response(self, state: AgentGraphState) -> Dict[str, Any]:
        prompt = state.get("user_prompt", "")
        plan = state.get("raw_plan", [])
        tool_results = state.get("tool_results", [])
        errors = state.get("errors", [])
        status = state.get("status", "completed")

        if status in ("failed", "rejected", "unavailable"):
            final_msg = f"Request {status}: {'; '.join(errors) if errors else 'Operation could not be fulfilled.'}"
            return {
                "final_response": final_msg,
                "status": status,
            }

        authorized_count = sum(1 for r in tool_results if r.get("success"))
        rejected_count = sum(1 for r in tool_results if not r.get("success"))
        real_executed = sum(1 for r in tool_results if r.get("engine_executed"))
        long_running = sum(1 for r in tool_results if r.get("dispatched_to_job"))

        engine_note = (
            f"{real_executed} real tools executed against Python subsystems."
            if real_executed > 0
            else "No steps were executed against the CAD engine (not yet wired)."
        )

        final_response = (
            f"Plan for '{prompt}' produced {len(plan)} step(s); "
            f"{authorized_count} authorized, {rejected_count} rejected. "
            f"{engine_note}"
        )

        return {
            "final_response": final_response,
            "status": "completed",
            "execution_metadata": {
                "total_steps": len(plan),
                "authorized_steps": authorized_count,
                "rejected_steps": rejected_count,
                "real_python_executions": real_executed,
                "long_running_jobs": long_running,
                "is_mock_planner": getattr(self.llm, "is_mock", False),
            }
        }

    async def _node_handle_failure(self, state: AgentGraphState) -> Dict[str, Any]:
        errors = state.get("errors", [])
        status = state.get("status", "failed")
        return {
            "status": status,
            "final_response": f"Agent graph stopped with status '{status}': {'; '.join(errors)}",
        }

    # ─── Conditional Routing ─────────────────────────────────────────────────

    def _route_after_request_validation(self, state: AgentGraphState) -> str:
        if state.get("status") in ("rejected", "failed"):
            return "handle_failure"
        return "generate_plan"

    def _route_after_plan_generation(self, state: AgentGraphState) -> str:
        if state.get("status") in ("failed", "unavailable"):
            return "handle_failure"
        return "validate_plan"

    def _route_after_plan_validation(self, state: AgentGraphState) -> str:
        if state.get("should_retry", False):
            return "generate_plan"

        if state.get("status") in ("failed", "rejected"):
            return "handle_failure"

        return "execute_tools"

    # ─── Public Invocation ───────────────────────────────────────────────────

    async def run(self, initial_state: Dict[str, Any]) -> Dict[str, Any]:
        """Runs the compiled LangGraph workflow with full state tracing."""
        config = {"configurable": {"thread_id": initial_state.get("session_id", "default_thread")}}
        result = await self.graph.ainvoke(initial_state, config=config)
        return result
