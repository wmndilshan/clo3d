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
from copy import deepcopy
from typing import Dict, Any, List, Optional, Callable, Awaitable, Tuple

from langgraph.graph import StateGraph, START, END
from langgraph.checkpoint.memory import MemorySaver

from python.agent.graph_state import (
    AgentGraphState, PlanStep, ToolExecutionResult, ExecutionProvenance
)
from python.agent.tool_registry import global_tool_registry, ToolRegistry, ENGINE_OPERATION
from python.agent.engine_reports import engine_result_evidence, render_engine_report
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
from python.design.document_store import DocumentConflictError, global_document_store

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


def _engine_job_work(
    engine_client: Any,
    tool_name: str,
    params: Dict[str, Any],
    timeout_s: float,
    workspace_id: str = "ws_default",
    session_id: str = "default_session",
    doc_revision: Optional[int] = None,
):
    """Job body for an engine-backed LONG_RUNNING tool (JobManager passes is_cancelled / report_progress)."""

    async def work(is_cancelled=None, report_progress=None) -> Dict[str, Any]:
        def on_progress(event: Dict[str, Any]) -> None:
            if report_progress:
                report_progress(int(event.get("completed", 0)), int(event.get("total", 0)), str(event.get("stage", "RUNNING")))

        out = await engine_client.run_streaming(
            ENGINE_OPERATION.get(tool_name, tool_name),
            params,
            on_progress=on_progress,
            is_cancelled=is_cancelled,
            timeout_s=timeout_s,
        )
        if out.get("cancelled"):
            return {"cancelled": True, "tool": tool_name, "engine_executed": False}
        if not out.get("success", False):
            # An operational rejection by the engine is a failed job with the engine's own code.
            raise RuntimeError(f"{out.get('errorCode', 'ENGINE_EXECUTION_ERROR')}: {out.get('error', 'engine reported failure')}")
        data = out.get("data", {})
        if tool_name == "fit_garment_on_avatar":
            global_document_store.record_fit(workspace_id, session_id, doc_revision, data)
        elif tool_name == "analyze_garment_motion":
            global_document_store.record_motion(workspace_id, session_id, doc_revision, data)
        return {
            "status": "completed",
            "tool": tool_name,
            "engine_executed": True,
            "data": data,
            "evidence": [e.__dict__ for e in engine_result_evidence(tool_name, data)],
            "report_markdown": render_engine_report(tool_name, data),
        }

    return work


def _designer_job(engine_client: Any, tool_name: str, params: Dict[str, Any], ws_id: str, sess_id: str, user_id: str):
    """Body of a design_garment / improve_garment_fit job (python/design/garment_designer.py)."""
    from python.design import garment_designer as gd

    async def work(is_cancelled=None, report_progress=None) -> Dict[str, Any]:
        report = report_progress or (lambda done, total, stage: None)
        try:
            if tool_name == "design_garment":
                out = await gd.design_garment(engine_client, params, params["_designs"], params["_explicit"], params["_path"],
                                              params["_assumptions"], params["_not_made"], is_cancelled, report, user_id)
                try:
                    global_document_store.set_document(ws_id, sess_id, out["document"], file_path=out["document_path"], push_undo=False, dirty=False,
                                                       expected_version=params["_version"])
                    out["session_document"] = True
                except DocumentConflictError:
                    out["session_document"] = False   # the user went on with another document meanwhile; the new one is in its file
                global_document_store.record_fit(ws_id, sess_id, out["document"].get("revision"), out["fit"])
            else:
                document = params["_document"]
                if document is None:
                    loaded = await engine_client.execute_tool("document_load", {"path": params["_path"], "build": False}, timeout_s=120.0)
                    if not loaded.get("success"):
                        raise gd.DesignFailed(loaded.get("errorCode", "DOCUMENT_ERROR"), loaded.get("error", "the document could not be read"))
                    document = loaded["data"]["document"]
                out = await gd.improve_fit(engine_client, document, int(params.get("max_rounds", 2)), is_cancelled, report, user_id)
                if out["proposal"]:
                    global_document_store.set_fit_proposal(ws_id, sess_id, {
                        "commands": out["proposal"], "document_id": document.get("documentId"), "revision": document.get("revision"), "path": params["_path"],
                        "from_file": params["_document"] is None})
        except gd.Cancelled:
            return {"cancelled": True, "tool": tool_name, "engine_executed": False}
        return {"status": "completed", "tool": tool_name, "engine_executed": True, "data": out, "report_markdown": gd.describe(out),
                **({"document_path": out["document_path"]} if out.get("document_path") else {})}

    return work


DOCUMENT_DESIGN_TOOLS = {
    "apply_fit_proposal",
    "create_garment_document",
    "open_garment_document",
    "inspect_garment_document",
    "preview_garment_design_change",
    "apply_garment_design_change",
    "save_garment_document",
    "undo_garment_document_change",
    "compare_garment_revisions",
    "inspect_garment_pattern",
    "preview_design_command",
    "apply_design_command",
    "inspect_outfit",
    "explain_outfit_build",
}


# (workspace, session, user) -> (what the plan was made for, the plan), while its approval is asked for
_awaiting_approval: Dict[Tuple[str, str, str], Tuple[Tuple[Any, ...], List[Any]]] = {}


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
            "retry_count": 0,
            "max_retries": state.get("max_retries", self.max_retries),
            "tool_results": [],
            "tool_history": state.get("tool_history", []),
            "job_ids": state.get("job_ids", []),
            "errors": [],
            "should_retry": False,
            "status": "in_progress",
        }

    async def _node_generate_plan(self, state: AgentGraphState) -> Dict[str, Any]:
        prompt = state.get("user_prompt", "")
        scene_snapshot = state.get("scene_snapshot", {})
        from python.agent.design_changes import planner_view
        scene_snapshot, available_tools = planner_view(scene_snapshot, self._open_designs(state), list(self.tool_registry.list_tools().keys()))

        # What the user approves is the plan they were shown. A language model asked again may answer with other numbers.
        shown = _awaiting_approval.pop(self._approval_key(state), None)
        if state.get("approved", False) and shown and shown[0] == self._approval_subject(state):
            return {"raw_plan": shown[1], "should_retry": False, "status": "in_progress"}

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

    @staticmethod
    def _approval_key(state: AgentGraphState) -> Tuple[str, str, str]:
        return state.get("workspace_id", "ws_default"), state.get("session_id", "default_session"), state.get("user_id", "")

    @staticmethod
    def _approval_subject(state: AgentGraphState) -> Tuple[Any, ...]:
        """The request and the document it is about: a plan is only taken up again for the same words and an unchanged document."""
        snap = state.get("scene_snapshot") or {}
        st = global_document_store.get(state.get("workspace_id", "ws_default"), state.get("session_id", "default_session"))
        return (state.get("user_prompt", ""), snap.get("document_id"), snap.get("document_revision"), snap.get("document_path"), st.version if st else 0)

    @staticmethod
    def _open_designs(state: AgentGraphState) -> Dict[str, Dict[str, Any]]:
        from python.agent.design_changes import scene_designs
        st = global_document_store.get(state.get("workspace_id", "ws_default"), state.get("session_id", "default_session"))
        return scene_designs(state.get("scene_snapshot") or {}, st.document if st else None)

    def _expand_changes(self, plan: List[Any], state: AgentGraphState) -> Tuple[List[Any], List[str]]:
        """Replaces each change_garment step by its preview and apply; a call that cannot be read is left for a corrected plan."""
        from python.agent.design_changes import TOOL, expand
        out, errors = [], []
        for step in plan:
            if not isinstance(step, dict) or step.get("tool") != TOOL:
                out.append(step)
                continue
            ok, args, err = self.tool_registry.validate_args(TOOL, step.get("params") or {})
            try:
                if not ok:
                    raise ValueError(err)
                out += expand(args.model_dump(), self._open_designs(state), (state.get("scene_snapshot") or {}).get("document_path"), state.get("user_prompt", ""))
            except ValueError as e:
                errors.append(f"{TOOL}: {e}")
        return out, errors

    async def _node_validate_plan(self, state: AgentGraphState) -> Dict[str, Any]:
        raw_plan, change_errors = self._expand_changes(state.get("raw_plan", []), state)
        user_id = state.get("user_id", "")
        approved = state.get("approved", False)

        validated_steps: List[Dict[str, Any]] = []
        validation_errors: List[str] = list(change_errors)
        validated_steps += [{"tool": "change_garment", "params": {}, "valid": False, "error_code": "INVALID_ARGUMENTS", "error": e} for e in change_errors]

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

            # 4. Destructive / explicit-approval tool gate
            if (category == ToolPermission.DESTRUCTIVE or (tool_def and tool_def.requires_approval)) and not approved:
                validated_steps.append({
                    "tool": tool_name,
                    "params": params,
                    "valid": False,
                    "error_code": "APPROVAL_REQUIRED",
                    "error": f"Tool '{tool_name}' requires explicit human approval (approved=True on request)."
                })
                continue

            # Validated successfully
            validated_steps.append({
                "tool": tool_name,
                "params": validated_args.model_dump() if validated_args else params,
                "valid": True,
                "category": category,
            })

        if any(s.get("error_code") == "APPROVAL_REQUIRED" for s in validated_steps):
            while len(_awaiting_approval) >= 256:   # forgotten questions of old sessions
                _awaiting_approval.pop(next(iter(_awaiting_approval)))
            _awaiting_approval[self._approval_key(state)] = (self._approval_subject(state), deepcopy(raw_plan))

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
                engine_job = bool(tool_def and tool_def.has_engine_bridge)
                if engine_job and not self.engine_client.is_available():
                    # No job is created: there is nothing that could run it.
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
                ws_id = state.get("workspace_id", "ws_default")
                sess_id = state.get("session_id", "default_session")
                job_params = dict(params)
                doc_rev = None
                designer = tool_name in ("design_garment", "improve_garment_fit")
                if designer:
                    prep = self._prepare_designer_job(tool_name, params, state)
                    if prep.get("error"):
                        tool_results.append(ToolExecutionResult(
                            tool=tool_name, success=False, authorized=True, error=prep["error"], error_code=prep["error_code"],
                            provenance=ExecutionProvenance.TOOL_EXECUTION, engine_executed=False).to_dict())
                        continue
                    job_params = prep["params"]
                elif engine_job:
                    use_active = bool(job_params.pop("use_active_document", False))
                    if use_active or (not job_params.get("garment") and not job_params.get("document") and not job_params.get("document_path")):
                        st_doc = global_document_store.get(ws_id, sess_id)
                        snap_path = (state.get("scene_snapshot") or {}).get("document_path")
                        if st_doc and st_doc.document is not None:
                            job_params["document"] = st_doc.document
                            doc_rev = st_doc.document.get("revision")
                        elif snap_path:
                            job_params["document_path"] = snap_path
                job = self.job_manager.create_job(
                    tool_name,
                    workspace_id=ws_id,
                    user_id=state.get("user_id", ""),
                )
                job_ids.append(job.job_id)

                if tool_name == "render_garment_document":
                    # Real desktop renderer job (python/design/render_job.py): the document must be saved, so the
                    # render shows exactly what is on disk.
                    from python.design.render_job import desktop_binary, run_render
                    st_r = global_document_store.get(state.get("workspace_id", "ws_default"), state.get("session_id", "default_session"))
                    doc_path = params.get("path") or (st_r.file_path if st_r else None) or (state.get("scene_snapshot") or {}).get("document_path")
                    problem = None
                    if not desktop_binary():
                        problem = ("RENDERER_UNAVAILABLE", "clo3d_desktop binary not found (set CLO3D_DESKTOP_BIN)")
                    elif not doc_path:
                        problem = ("MISSING_SAVE_PATH", "Save the document first: the renderer reads the saved file")
                    elif st_r and not params.get("path") and getattr(st_r, "dirty", False):
                        problem = ("UNSAVED_CHANGES", "The session document has unsaved changes: save it before rendering")
                    if problem:
                        self.job_manager.jobs.pop(job.job_id, None)
                        job_ids.remove(job.job_id)
                        tool_results.append(ToolExecutionResult(tool=tool_name, success=False, authorized=True, engine_executed=False,
                                                                error=problem[1], error_code=problem[0],
                                                                provenance=ExecutionProvenance.UNAVAILABLE).to_dict())
                        continue
                    rp = dict(params)

                    async def work(is_cancelled=None, report_progress=None, _p=rp, _d=doc_path):
                        out = await run_render(_d, _p.get("output_name", "render.png"), int(_p.get("frames", 3)),
                                               is_cancelled=is_cancelled, timeout_s=600.0, report_progress=report_progress)
                        if out.get("cancelled"):
                            return {"cancelled": True}
                        return {"status": "completed", "tool": "render_garment_document", "engine_executed": True, "data": out}
                elif designer:
                    work = _designer_job(self.engine_client, tool_name, job_params, ws_id, sess_id, state.get("user_id", "user"))
                elif engine_job:
                    # Engine-backed job: the C++ engine does the work in its own process,
                    # streams real progress units and is killed on cancellation.
                    work = _engine_job_work(
                        self.engine_client, tool_name, job_params, tool_def.engine_timeout_s,
                        workspace_id=ws_id, session_id=sess_id, doc_revision=doc_rev,
                    )
                else:
                    work = (lambda tn=tool_name, pp=params:
                            (lambda is_cancelled=None: _default_long_running_work(tn, pp, is_cancelled)))()
                self.job_manager.start_job(job.job_id, work, self.broadcast_cb)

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

            # Case C: CAD / GarmentDocument engine tools wired via C++ engine bridge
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

                op_name = ENGINE_OPERATION.get(tool_name, tool_name)
                call_params = dict(params)
                post_hook = None
                if tool_name in DOCUMENT_DESIGN_TOOLS:
                    prep = self._prepare_document_engine_call(tool_name, params, state)
                    if prep.get("error"):
                        res = ToolExecutionResult(
                            tool=tool_name,
                            success=False,
                            authorized=True,
                            error=prep["error"],
                            error_code=prep.get("error_code", "DOCUMENT_ERROR"),
                            provenance=ExecutionProvenance.TOOL_EXECUTION,
                            engine_executed=False,
                        )
                        tool_results.append(res.to_dict())
                        continue
                    op_name = prep["op_name"]
                    call_params = prep["engine_params"]
                    post_hook = prep.get("post_hook")

                try:
                    engine_out = await self.engine_client.execute_tool(
                        name=op_name,
                        params=call_params,
                        expected_revision=state.get("scene_revision", 0),
                        request_id=state.get("request_id"),
                        timeout_s=tool_def.engine_timeout_s,
                    )
                    is_success = engine_out.get("success", False)
                    if is_success:
                        data = dict(engine_out.get("data", {}))
                        if post_hook:
                            post_hook(data)
                        res = ToolExecutionResult(
                            tool=tool_name,
                            success=True,
                            authorized=True,
                            data=data,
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
                except DocumentConflictError as e:
                    res = ToolExecutionResult(
                        tool=tool_name,
                        success=False,
                        authorized=True,
                        error=str(e),
                        error_code=e.code,
                        provenance=ExecutionProvenance.TOOL_EXECUTION,
                        engine_executed=True,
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
            f"{real_executed} real engine/Python tools executed."
            if real_executed > 0
            else "No steps were executed against the CAD engine."
        )
        approval_blocked = [r.get("tool") for r in tool_results if r.get("error_code") == "APPROVAL_REQUIRED"]
        approval_note = (
            f" Human approval required before running: {', '.join(approval_blocked)}."
            if approval_blocked
            else ""
        )

        final_response = (
            f"Plan for '{prompt}' produced {len(plan)} step(s); "
            f"{authorized_count} authorized, {rejected_count} rejected. "
            f"{engine_note}{approval_note}"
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
                "approval_required_tools": approval_blocked,
                "is_mock_planner": getattr(self.llm, "is_mock", False),
            }
        }

    def _prepare_designer_job(self, tool_name: str, params: Dict[str, Any], state: AgentGraphState) -> Dict[str, Any]:
        """Reads the request and checks what can be refused before a long job starts."""
        import os
        from python.design.design_request import EASES, parse_request, unsupported, made_by
        from python.design.garment_designer import new_design_path
        ws, sid = state.get("workspace_id", "ws_default"), state.get("session_id", "default_session")
        st = global_document_store.get(ws, sid)
        p = dict(params)
        if tool_name == "improve_garment_fit":
            path = p.get("path") or (st.file_path if st and st.document is not None else (state.get("scene_snapshot") or {}).get("document_path"))
            use_session = st is not None and st.document is not None and not p.get("path")
            snap = state.get("scene_snapshot") or {}
            if use_session and snap.get("document_path") and (snap.get("document_id"), snap.get("document_revision")) != (
                    st.document.get("documentId"), st.document.get("revision")):
                use_session, path = False, snap["document_path"]   # the desktop shows another document than this session's
            if not use_session and not p.get("path") and snap.get("dirty"):
                return {"error": "The open garment has unsaved changes. Save it first, so that the changes are included.", "error_code": "UNSAVED_CHANGES"}
            if not use_session and not path:
                return {"error": "No active GarmentDocument in session and no 'path' provided.", "error_code": "DOCUMENT_NOT_FOUND"}
            p.update(_document=st.document if use_session else None, _path=path)
            return {"params": p}
        blocked = global_document_store.replacement_blocked(ws, sid)
        if blocked and not p.get("discard_unsaved"):
            return {"error": blocked, "error_code": "UNSAVED_CHANGES"}
        if blocked and not state.get("approved", False):
            return {"error": "Discarding unsaved changes requires explicit human approval (approved=True on request). " + blocked, "error_code": "APPROVAL_REQUIRED"}
        text = p.get("request") or ""
        if p.get("garments"):
            designs = [{k: v for k, v in g.items() if v is not None} for g in p["garments"]]
            explicit, assumptions = [sorted(set(d) - {"type"}) for d in designs], []
            not_made = [n for n in unsupported(" " + text.lower() + " ") if n not in made_by(designs)]
            if text.strip():   # an ease is the user's wish only where their words say so; otherwise it is the planner's guess and may be improved
                read = parse_request(text)
                for k, d in enumerate(designs):
                    asked = [e for r, e in zip(read.designs, read.explicit) if r["type"] == d["type"]]
                    explicit[k] = [x for x in explicit[k] if x not in EASES or any(x in e for e in asked)]
                    # A property the user's words name and the planner left out ("front fly", the sleeves of a sweatshirt) is still asked for.
                    same = [(r, e) for r, e in zip(read.designs, read.explicit) if r["type"] == d["type"]]
                    if len(same) == 1 and sum(x["type"] == d["type"] for x in designs) == 1:
                        r, e = same[0]
                        if d.get("fabric") == "cotton_jersey" and "fabric" in e and r["fabric"] == "woven_blouse":
                            d["fabric"] = r["fabric"]   # "cotton" without a word of jersey or stretch is a woven cloth
                        for x in r:
                            if x not in d and x not in EASES and (x in e or x in ("sleeve_left", "sleeve_right", "strap_width")) and not (
                                    x.startswith("sleeve_") and d.get("shoulders", "both") not in ("both", x[7:])):
                                d[x] = r[x]
                                explicit[k].append(x)
            legs = {r["type"]: r["inseam"] for r in (parse_request(text).designs if text.strip() else []) if "inseam" in r}
            for d in designs:   # a planner that names trousers without a length means trousers, not the engine's shortest default
                if d["type"] in ("trousers", "jumpsuit") and "inseam" not in d:
                    d["inseam"] = legs.get(d["type"], 0.75)
                    assumptions.append(f"leg length: inseam {100 * d['inseam']:.0f} cm, from the kind of garment that was asked for")
        else:
            r = parse_request(text)
            designs, explicit, assumptions, not_made = r.designs, r.explicit, r.assumptions, r.not_made
        if not designs:
            return {"error": "I can make tops, dresses, skirts, trousers or shorts, and jumpsuits or playsuits; none of these was named"
                             + (f" ({', '.join(not_made)} cannot be made yet)" if not_made else "") + ".", "error_code": "UNSUPPORTED_GARMENT"}
        path = p.get("save_path") or new_design_path(p.get("name") or "_".join(d["type"] for d in designs[:4]))
        if os.path.exists(path):
            return {"error": f"'{path}' already exists; a new garment never overwrites a file.", "error_code": "FILE_EXISTS"}
        p.update(_designs=designs[:4], _explicit=explicit[:4], _assumptions=assumptions, _not_made=not_made, _path=path, _version=st.version if st else 0)
        return {"params": p}

    def _prepare_document_engine_call(
        self,
        tool_name: str,
        params: Dict[str, Any],
        state: AgentGraphState,
    ) -> Dict[str, Any]:
        ws = state.get("workspace_id", "ws_default")
        sid = state.get("session_id", "default_session")
        user_id = state.get("user_id", "user")
        snap = state.get("scene_snapshot") or {}
        snap_path = snap.get("document_path")
        st = global_document_store.get(ws, sid)
        active_doc = st.document if st else None
        active_path = st.file_path if st else snap_path
        # The state every result below is computed from: the store refuses to apply it to any other state (the engine
        # call is awaited, so another request may change the session document meanwhile).
        version = st.version if st else 0

        if tool_name in ("create_garment_document", "open_garment_document"):
            blocked = global_document_store.replacement_blocked(ws, sid)
            if blocked and not params.get("discard_unsaved"):
                return {"error": blocked, "error_code": "UNSAVED_CHANGES"}
            if blocked and not state.get("approved", False):
                return {"error": "Discarding unsaved changes requires explicit human approval (approved=True on request). " + blocked,
                        "error_code": "APPROVAL_REQUIRED"}

        if tool_name == "create_garment_document":
            ep: Dict[str, Any] = {
                "garment_kind": params["garment_kind"],
                "actor": user_id,
                "source": "agent",
            }
            if params.get("name"):
                ep["name"] = params["name"]
            if params.get("save_path"):
                ep["save_path"] = params["save_path"]
            if params.get("template"):
                ep["template"] = params["template"]
            if params.get("garments") is not None:
                ep["garments"] = params["garments"]

            def _post_create(data: Dict[str, Any]) -> None:
                if isinstance(data.get("document"), dict):
                    sp = data.get("saved_path") or params.get("save_path")
                    global_document_store.set_document(
                        ws, sid, data["document"], file_path=sp or None, push_undo=False, dirty=not bool(sp),
                        expected_version=version
                    )
                    if sp:
                        data["document_path"] = sp

            return {"op_name": "document_create", "engine_params": ep, "post_hook": _post_create}

        if tool_name == "open_garment_document":
            path = params["path"]

            def _post_open(data: Dict[str, Any]) -> None:
                if isinstance(data.get("document"), dict):
                    global_document_store.set_document(ws, sid, data["document"], file_path=path, push_undo=False, dirty=False,
                                                       expected_version=version)
                data["document_path"] = path

            return {"op_name": "document_load", "engine_params": {"path": path, "build": True}, "post_hook": _post_open}

        if tool_name == "inspect_garment_document":
            req_path = params.get("path")
            ep = {"check_assets": False}
            if req_path:
                ep["path"] = req_path
            elif active_doc is not None:
                ep["document"] = active_doc
            elif active_path:
                ep["path"] = active_path
            else:
                return {"error": "No active GarmentDocument in session and no 'path' provided.", "error_code": "DOCUMENT_NOT_FOUND"}
            return {"op_name": "document_validate", "engine_params": ep}

        if tool_name in ("preview_garment_design_change", "apply_garment_design_change"):
            is_preview = (tool_name == "preview_garment_design_change")
            req_path = params.get("path")
            resolved_path = req_path or active_path
            ep = {
                "parameter": params["param"],
                "value": params["value"],
                "dry_run": is_preview,
                "actor": user_id,
                "source": "agent",
            }
            if req_path:
                ep["path"] = req_path
            elif active_doc is not None:
                ep["document"] = active_doc
                if not is_preview and params.get("save") and resolved_path:
                    ep["save"] = True
                    ep["path"] = resolved_path
            elif resolved_path:
                ep["path"] = resolved_path
                if not is_preview and params.get("save"):
                    ep["save"] = True
            else:
                return {"error": "No active GarmentDocument in session and no 'path' provided.", "error_code": "DOCUMENT_NOT_FOUND"}

            if not is_preview:
                if params.get("save") and not resolved_path:
                    return {"error": "Cannot save changes: document has no file path yet. Use save_garment_document with a target path.", "error_code": "MISSING_SAVE_PATH"}
                def _post_apply(data: Dict[str, Any]) -> None:
                    doc_out = data.get("document")
                    if isinstance(doc_out, dict):
                        if params.get("reason") and isinstance(doc_out.get("metadata"), dict):
                            doc_out["metadata"]["notes"] = params["reason"]
                        saved_disk = bool(data.get("saved_to_disk"))
                        final_path = data.get("path") or resolved_path
                        global_document_store.set_document(
                            ws, sid, doc_out, file_path=final_path or None, push_undo=True, dirty=not saved_disk,
                            expected_version=version
                        )
                        if final_path:
                            data["document_path"] = final_path
                return {"op_name": "document_update_parameter", "engine_params": ep, "post_hook": _post_apply}

            return {"op_name": "document_update_parameter", "engine_params": ep}

        if tool_name == "save_garment_document":
            target_path = params.get("path") or active_path
            if not target_path:
                return {"error": "No save path specified and active document has not been saved before.", "error_code": "MISSING_SAVE_PATH"}
            if active_doc is not None:
                ep = {"path": target_path, "document": active_doc}
            elif snap_path:
                ep = {"path": target_path, "source_path": snap_path}
            else:
                return {"error": "No active GarmentDocument in session to save.", "error_code": "DOCUMENT_NOT_FOUND"}

            def _post_save(data: Dict[str, Any]) -> None:
                if active_doc is not None:
                    saved = global_document_store.mark_saved(ws, sid, target_path, expected_version=version)
                    if saved is not None and saved.dirty:
                        data["newer_changes_unsaved"] = True
                elif isinstance(data.get("document"), dict):
                    global_document_store.set_document(ws, sid, data["document"], file_path=target_path, push_undo=False, dirty=False,
                                                       expected_version=version)
                data["document_path"] = target_path

            return {"op_name": "document_save", "engine_params": ep, "post_hook": _post_save}

        if tool_name == "undo_garment_document_change":
            if not st or not st.undo_stack or active_doc is None:
                return {"error": "No previous document revision available to undo in this session.", "error_code": "NOTHING_TO_UNDO"}
            target_doc = st.undo_stack[-1]
            want_save = bool(params.get("save") and st.file_path)
            ep = {"path": st.file_path, "document": target_doc} if want_save else {"document": target_doc}

            def _post_undo(data: Dict[str, Any]) -> None:
                restored, replaced = global_document_store.undo(ws, sid, expected_version=version)
                if want_save and st.file_path:
                    global_document_store.mark_saved(ws, sid, st.file_path)
                    data["saved_to_disk"] = True
                    data["document_path"] = st.file_path
                data["previous_revision"] = replaced.get("revision") if replaced else None
                data["restored_revision"] = restored.get("revision") if restored else None

            return {"op_name": "document_save" if want_save else "document_validate", "engine_params": ep, "post_hook": _post_undo}

        if tool_name == "compare_garment_revisions":
            bp = params.get("before_path")
            ap = params.get("after_path")
            ep = {}
            if bp and ap:
                ep["before_path"] = bp
                ep["after_path"] = ap
            elif st and st.document is not None:
                if st.undo_stack:
                    ep["before_document"] = st.undo_stack[-1]
                    ep["after_document"] = st.document
                elif st.file_path:
                    ep["before_path"] = st.file_path
                    ep["after_document"] = st.document
                else:
                    return {"error": "Need either two file paths or an edited/undoable session document to compare.", "error_code": "INSUFFICIENT_REVISIONS"}
            else:
                return {"error": "Need before_path/after_path or an active session document with prior revisions.", "error_code": "INSUFFICIENT_REVISIONS"}
            if params.get("include_latest_fit", True) and st and len(st.fit_history) >= 2:
                ep["before_analysis"] = st.fit_history[-2]
                ep["after_analysis"] = st.fit_history[-1]
            return {"op_name": "document_compare", "engine_params": ep}

        if tool_name == "inspect_garment_pattern":
            req_path = params.get("path")
            if req_path:
                return {"op_name": "document_pattern_view", "engine_params": {"path": req_path}}
            if active_doc is not None:
                return {"op_name": "document_pattern_view", "engine_params": {"document": active_doc}}
            if active_path:
                return {"op_name": "document_pattern_view", "engine_params": {"path": active_path}}
            return {"error": "No active GarmentDocument in session and no 'path' provided.", "error_code": "DOCUMENT_NOT_FOUND"}

        if tool_name == "explain_outfit_build":
            req_path = params.get("path")
            if req_path:
                return {"op_name": "document_outfit_plan", "engine_params": {"path": req_path}}
            if active_doc is not None:
                return {"op_name": "document_outfit_plan", "engine_params": {"document": active_doc}}
            if active_path:
                return {"op_name": "document_outfit_plan", "engine_params": {"path": active_path}}
            return {"error": "No active outfit document in session and no 'path' provided.", "error_code": "DOCUMENT_NOT_FOUND"}

        if tool_name == "inspect_outfit":
            req_path = params.get("path")
            if req_path:
                return {"op_name": "document_outfit_view", "engine_params": {"path": req_path}}
            if active_doc is not None:
                ep = {"document": active_doc}
                if active_path:
                    ep["document_path"] = active_path   # resolves relative fabric texture references only
                return {"op_name": "document_outfit_view", "engine_params": ep}
            if active_path:
                return {"op_name": "document_outfit_view", "engine_params": {"path": active_path}}
            return {"error": "No active outfit document in session and no 'path' provided.", "error_code": "DOCUMENT_NOT_FOUND"}

        if tool_name == "apply_fit_proposal":
            proposal = st.fit_proposal if st else None
            if not proposal:
                return {"error": "There is no fit proposal in this session; run improve_garment_fit first.", "error_code": "NO_PROPOSAL"}
            from_file = bool(proposal.get("from_file"))
            if from_file and st.dirty and st.document is not None:
                return {"error": global_document_store.replacement_blocked(ws, sid), "error_code": "UNSAVED_CHANGES"}
            if from_file:
                pass   # checked by the engine against the file's revision
            elif active_doc is not None and proposal["document_id"] == active_doc.get("documentId"):
                if active_doc.get("revision") != proposal["revision"]:
                    return {"error": "The garment changed since the proposal was made; run improve_garment_fit again.", "error_code": "DOCUMENT_CHANGED"}
            else:
                return {"error": "The proposal was made for another garment.", "error_code": "DOCUMENT_CHANGED"}
            prep = self._prepare_document_engine_call("apply_design_command", {
                "commands": proposal["commands"], "path": proposal["path"] if from_file else None,
                "save": bool(params.get("save")) or from_file, "reason": "Fit improvement proposed by the assistant"}, state)
            if from_file and "engine_params" in prep:   # the file may have been edited since
                prep["engine_params"]["expected_document_revision"] = proposal["revision"]
            hook = prep.get("post_hook")

            def _post_proposal(data: Dict[str, Any]) -> None:
                if hook:
                    hook(data)
                global_document_store.set_fit_proposal(ws, sid, None)

            return {**prep, "post_hook": _post_proposal} if "engine_params" in prep else prep

        if tool_name in ("preview_design_command", "apply_design_command"):
            # The same C++ applyDesignCommand the desktop pattern workspace uses (document_apply_command).
            is_preview = tool_name == "preview_design_command"
            req_path = params.get("path")
            resolved_path = req_path or active_path
            ep = {"commands": params["commands"], "dry_run": is_preview, "actor": user_id, "source": "agent"}
            if active_doc is not None and not req_path:
                ep["document"] = active_doc
            elif resolved_path:
                ep["path"] = resolved_path
            else:
                return {"error": "No active GarmentDocument in session and no 'path' provided.", "error_code": "DOCUMENT_NOT_FOUND"}
            if is_preview:
                return {"op_name": "document_apply_command", "engine_params": ep}
            if params.get("save"):
                if not resolved_path:
                    return {"error": "Cannot save: the document has no file path yet. Use save_garment_document with a path.", "error_code": "MISSING_SAVE_PATH"}
                ep["save"] = True
                ep["path"] = resolved_path

            def _post_design(data: Dict[str, Any]) -> None:
                doc_out = data.get("document")
                if isinstance(doc_out, dict):
                    if params.get("reason") and isinstance(doc_out.get("metadata"), dict):
                        doc_out["metadata"]["notes"] = params["reason"]
                    saved_disk = bool(data.get("saved_to_disk"))
                    global_document_store.set_document(ws, sid, doc_out, file_path=resolved_path or None, push_undo=True, dirty=not saved_disk,
                                                       expected_version=version)
                    if resolved_path:
                        data["document_path"] = resolved_path

            return {"op_name": "document_apply_command", "engine_params": ep, "post_hook": _post_design}

        return {"error": f"Unhandled document tool '{tool_name}'", "error_code": "TOOL_EXECUTION_ERROR"}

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
