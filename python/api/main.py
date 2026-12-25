"""
CLO3D AI Garment Control Plane — FastAPI Backend
Phase 4: Extended with Vision/Reconstruction endpoints.
"""
import json
import uuid
from pathlib import Path
from typing import Any, Dict, List, Optional

from fastapi import FastAPI, File, HTTPException, UploadFile, WebSocket, WebSocketDisconnect
from fastapi.responses import JSONResponse
from pydantic import BaseModel

from python.schemas.tool_schemas import AgentRequest, AgentResponse, ToolRequest, ToolResult
from python.schemas.agent_state import GarmentAgentState
from python.graph.agent_graph import GarmentAgentGraph
from python.jobs.job_manager import global_job_manager, JobStatus
from python.api.session_store import (
    global_session_store, global_workspace_registry, RevisionConflictError,
)
from python.providers.llm_provider import LLMUnavailableError
from python.schemas.error_codes import ErrorCode, ERROR_CODE_HTTP_STATUS
from python.api.audit_log import global_audit_log
from python.design.document_store import DocumentConflictError, global_document_store
from python.cad.engine_client import global_engine_client, EngineError

# Phase 4 imports
from python.artifacts.artifact_store import (
    global_artifact_store,
    ArtifactValidationError,
)
from python.schemas.vision_schemas import GarmentSpecification, ParameterSource, EstimatedParameter
from python.vision.segmenter import MockGarmentSegmenter
from python.vision.classifier import MockGarmentClassifier
from python.vision.landmarks import MockLandmarkExtractor
from python.vision.parameter_estimator import GarmentParameterEstimator

app = FastAPI(title="CLO3D AI Garment Control Plane", version="4.0.0")

active_connections: List[WebSocket] = []


# ── WebSocket Broadcast ────────────────────────────────────────────────────────

async def broadcast(message: Dict[str, Any]):
    for ws in active_connections:
        try:
            await ws.send_text(json.dumps(message))
        except Exception:
            pass


# ── Health / Root ──────────────────────────────────────────────────────────────

@app.get("/")
def read_root():
    return {"status": "online", "system": "CLO3D AI Garment Control Plane - Phase 4"}


# ── Phase 2 Agent Endpoints (unchanged) ───────────────────────────────────────

@app.post("/api/v1/agent/request", response_model=AgentResponse)
async def process_agent_request(req: AgentRequest):
    req_id = f"req_{uuid.uuid4().hex[:8]}"

    # 1. Workspace must exist.
    workspace = global_workspace_registry.get(req.workspace_id)
    if workspace is None:
        global_audit_log.append(
            request_id=req_id, user_id=req.user_id, workspace_id=req.workspace_id,
            operation="agent.request", resource=req.session_id,
            old_revision=req.expected_revision, new_revision=None,
            result="ERROR", failure_reason="workspace not found",
        )
        return JSONResponse(
            status_code=404,
            content={"request_id": req_id, "error_code": "WORKSPACE_NOT_FOUND",
                     "detail": f"Workspace '{req.workspace_id}' not found"},
        )

    # 2. Caller must be a member of the workspace with at least VIEW_PROJECT
    #    (finer-grained per-tool checks happen inside the agent graph).
    from python.workspace.permissions import PermissionMatrix
    if not PermissionMatrix.check_permission(workspace, req.user_id, "VIEW_PROJECT"):
        global_audit_log.append(
            request_id=req_id, user_id=req.user_id, workspace_id=req.workspace_id,
            operation="agent.request", resource=req.session_id,
            old_revision=req.expected_revision, new_revision=None,
            result="REJECTED", failure_reason="not authorized for workspace",
        )
        return JSONResponse(
            status_code=ERROR_CODE_HTTP_STATUS[ErrorCode.AUTHORIZATION_ERROR],
            content={"request_id": req_id, "error_code": ErrorCode.AUTHORIZATION_ERROR.value,
                     "detail": f"user '{req.user_id}' is not authorized for workspace '{req.workspace_id}'"},
        )

    # 3. Server-side optimistic locking: expected_revision must match the
    #    authoritative server-side revision for this session, or the
    #    request is rejected outright (fail closed, not silently accepted).
    try:
        new_revision = global_session_store.check_and_advance(
            req.session_id, req.workspace_id, req.expected_revision
        )
    except RevisionConflictError as e:
        global_audit_log.append(
            request_id=req_id, user_id=req.user_id, workspace_id=req.workspace_id,
            operation="agent.request", resource=req.session_id,
            old_revision=req.expected_revision, new_revision=e.actual,
            result="REJECTED", failure_reason=str(e),
        )
        return JSONResponse(
            status_code=ERROR_CODE_HTTP_STATUS[ErrorCode.REVISION_CONFLICT],
            content=AgentResponse(
                request_id=req_id,
                status="rejected",
                final_response=str(e),
                current_revision=e.actual,
                error_code=ErrorCode.REVISION_CONFLICT.value,
            ).model_dump(),
        )

    merged_snapshot = dict(global_document_store.snapshot_summary(req.workspace_id, req.session_id))
    if req.scene_snapshot:
        merged_snapshot.update(req.scene_snapshot)

    initial_state = GarmentAgentState(
        request_id=req_id,
        session_id=req.session_id,
        user_id=req.user_id,
        workspace_id=req.workspace_id,
        approved=req.approved,
        user_prompt=req.prompt,
        scene_revision=new_revision,
        scene_snapshot=merged_snapshot,
    )
    try:
        graph = GarmentAgentGraph(workspace=workspace, job_manager=global_job_manager, broadcast_cb=broadcast)
    except LLMUnavailableError as e:
        global_audit_log.append(
            request_id=req_id, user_id=req.user_id, workspace_id=req.workspace_id,
            operation="agent.request", resource=req.session_id,
            old_revision=req.expected_revision, new_revision=new_revision,
            result="ERROR", failure_reason=str(e),
        )
        return JSONResponse(
            status_code=ERROR_CODE_HTTP_STATUS[ErrorCode.BACKEND_UNAVAILABLE],
            content=AgentResponse(
                request_id=req_id,
                status="unavailable",
                final_response=str(e),
                current_revision=new_revision,
                error_code=ErrorCode.BACKEND_UNAVAILABLE.value,
            ).model_dump(),
        )
    final_state = await graph.run(initial_state)

    global_audit_log.append(
        request_id=req_id, user_id=req.user_id, workspace_id=req.workspace_id,
        operation="agent.request", resource=req.session_id,
        old_revision=req.expected_revision, new_revision=new_revision,
        result="SUCCESS",
    )

    await broadcast({
        "event": "agent.completed",
        "request_id": req_id,
        "final_response": final_state.final_response,
    })

    return AgentResponse(
        request_id=req_id,
        status="completed",
        plan=final_state.plan,
        tool_results=final_state.tool_results,
        final_response=final_state.final_response,
        current_revision=new_revision,
    )


@app.get("/api/v1/audit")
def get_audit_log(workspace_id: Optional[str] = None):
    """Read-only view of the append-only audit log (P2-14/P2-15)."""
    records = global_audit_log.for_workspace(workspace_id) if workspace_id else global_audit_log.all()
    return {"count": len(records), "records": [r.__dict__ for r in records]}


def _check_job_workspace_boundary(job, workspace_id: Optional[str]) -> Optional[JSONResponse]:
    """
    Workspace boundary enforcement for jobs (Phase 27 Wave 4, Phase 2
    requirement #11: "Job cannot cross workspace boundaries"). Jobs
    created with a workspace_id (i.e. dispatched from the governed
    agent-tool path) MUST have a matching workspace_id supplied by the
    caller. Jobs with no workspace_id (e.g. the pre-existing, ungoverned
    reconstruction-from-image flow, which predates workspace scoping and
    is out of scope to retrofit this wave) are not boundary-checked, to
    avoid silently breaking that existing flow — this is a deliberate,
    documented limitation, not an oversight.
    """
    if job.workspace_id is None:
        return None
    if workspace_id != job.workspace_id:
        return JSONResponse(
            status_code=ERROR_CODE_HTTP_STATUS[ErrorCode.AUTHORIZATION_ERROR],
            content={"error_code": ErrorCode.AUTHORIZATION_ERROR.value,
                      "detail": "job belongs to a different workspace"},
        )
    return None


@app.get("/api/v1/jobs/{job_id}")
def get_job_status(job_id: str, workspace_id: Optional[str] = None):
    job = global_job_manager.get_job(job_id)
    if not job:
        return JSONResponse(status_code=ERROR_CODE_HTTP_STATUS[ErrorCode.JOB_NOT_FOUND],
                             content={"error_code": ErrorCode.JOB_NOT_FOUND.value, "detail": "Job not found"})
    boundary_error = _check_job_workspace_boundary(job, workspace_id)
    if boundary_error:
        return boundary_error
    return job.dict()


@app.post("/api/v1/jobs/{job_id}/cancel")
def cancel_job(job_id: str, workspace_id: Optional[str] = None):
    job = global_job_manager.get_job(job_id)
    if not job:
        return JSONResponse(status_code=ERROR_CODE_HTTP_STATUS[ErrorCode.JOB_NOT_FOUND],
                             content={"error_code": ErrorCode.JOB_NOT_FOUND.value, "detail": "Job not found"})
    boundary_error = _check_job_workspace_boundary(job, workspace_id)
    if boundary_error:
        return boundary_error
    success = global_job_manager.cancel_job(job_id)
    global_audit_log.append(
        request_id=f"req_{uuid.uuid4().hex[:8]}", user_id="unknown", workspace_id="unknown",
        operation="job.cancel", resource=job_id, old_revision=None, new_revision=None,
        result="SUCCESS" if success else "REJECTED",
        failure_reason=None if success else f"job already in terminal state {job.status}",
    )
    if not success:
        return JSONResponse(status_code=ERROR_CODE_HTTP_STATUS[ErrorCode.JOB_CANCELLED],
                             content={"success": False, "error_code": ErrorCode.JOB_CANCELLED.value,
                                      "detail": f"job {job_id} is already in a terminal state ({job.status.value}) and cannot be cancelled"})
    return {"success": True, "status": global_job_manager.get_job(job_id).status.value}


# ── Phase 4 — Artifact Endpoints ─────────────────────────────────────────────

@app.post("/api/v1/artifacts/upload")
async def upload_artifact(file: UploadFile = File(...)):
    """
    Upload a clothing image, validate it, and return an ImageArtifact ID.
    The ID is used by all downstream vision / reconstruction endpoints.
    """
    ext_map = {"image/png": ".png", "image/jpeg": ".jpg", "image/webp": ".webp"}
    ext = ext_map.get(file.content_type, Path(file.filename or "upload.png").suffix)
    data = await file.read()

    try:
        artifact = global_artifact_store.put_bytes(data, ext)
    except ArtifactValidationError as e:
        global_audit_log.append(
            request_id=f"req_{uuid.uuid4().hex[:8]}", user_id="unknown", workspace_id="unknown",
            operation="artifact.upload", resource=file.filename or "unknown",
            old_revision=None, new_revision=None, result="ERROR", failure_reason=str(e),
        )
        raise HTTPException(status_code=422, detail=str(e))

    if artifact.width == 0 or artifact.height == 0:
        # Phase 27 Wave 4 fix (failure-injection audit finding): content
        # that doesn't actually parse as the claimed image format (e.g.
        # arbitrary bytes uploaded with a .png extension) was previously
        # accepted with silently fabricated width=0/height=0 dimensions.
        # This is the real untrusted-external-input boundary (unlike
        # internal put_bytes() callers such as the mock renderer, which
        # intentionally store non-image placeholder bytes — see
        # python/artifacts/artifact_store.py for why validation is NOT
        # inside put_bytes itself), so real content validation belongs
        # exactly here.
        global_artifact_store.delete(artifact.artifact_id)
        global_audit_log.append(
            request_id=f"req_{uuid.uuid4().hex[:8]}", user_id="unknown", workspace_id="unknown",
            operation="artifact.upload", resource=file.filename or "unknown",
            old_revision=None, new_revision=None, result="ERROR",
            failure_reason="content does not parse as a valid image (corrupted or mismatched format)",
        )
        raise HTTPException(status_code=422, detail="Content does not parse as a valid image (corrupted or mismatched format)")

    # NOTE: this endpoint has no authenticated user_id/workspace_id in its
    # request contract at all (predates the workspace-scoped auth model
    # added in Phase 27 Wave 1 for /api/v1/agent/request) — logged with
    # "unknown" actor/workspace rather than fabricating an identity. See
    # audit/wave4_implementation_report.md for the honest accounting of
    # which endpoints have real actor attribution vs. which do not yet.
    global_audit_log.append(
        request_id=f"req_{uuid.uuid4().hex[:8]}", user_id="unknown", workspace_id="unknown",
        operation="artifact.upload", resource=artifact.artifact_id,
        old_revision=None, new_revision=None, result="SUCCESS",
    )
    await broadcast({"event": "artifact.uploaded", "artifact_id": artifact.artifact_id})
    return artifact.model_dump()


@app.get("/api/v1/artifacts/{artifact_id}")
def get_artifact(artifact_id: str):
    artifact = global_artifact_store.get(artifact_id)
    if not artifact:
        raise HTTPException(status_code=404, detail="Artifact not found")
    return artifact.model_dump()


# ── Phase 4 — Vision Analysis Endpoint ────────────────────────────────────────

@app.post("/api/v1/vision/analyze")
async def analyze_image(payload: Dict[str, Any]):
    """
    Run the full vision pipeline on an uploaded artifact.
    Returns a GarmentSpecification (structured, not raw AI text).
    """
    artifact_id = payload.get("artifact_id")
    if not artifact_id or not global_artifact_store.exists(artifact_id):
        raise HTTPException(status_code=404, detail=f"Artifact '{artifact_id}' not found")

    artifact = global_artifact_store.get(artifact_id)
    seg = MockGarmentSegmenter().segment(artifact)
    clf = MockGarmentClassifier().classify(artifact, seg)
    lms = MockLandmarkExtractor().extract(artifact, seg, clf)
    params = GarmentParameterEstimator().estimate(lms, seg)
    material = GarmentParameterEstimator.estimate_material(artifact.path)

    spec = GarmentSpecification(
        garment_type=clf.garment_type,
        type_confidence=clf.confidence,
        parameters=params,
        material=material,
        landmarks=lms,
        segmentation=seg,
        source_artifact_id=artifact_id,
        pipeline_version="4.0.0",
    )

    await broadcast({"event": "vision.analysis_complete", "artifact_id": artifact_id,
                     "garment_type": spec.garment_type.value, "confidence": spec.type_confidence})

    return spec.model_dump()


# ── Phase 4 — Reconstruction Endpoints ────────────────────────────────────────

class ReconstructionRequest(BaseModel):
    artifact_id: str
    garment_type: Optional[str] = None
    scale_reference: Optional[Dict[str, Any]] = None
    user_overrides: Optional[Dict[str, float]] = None




@app.post("/api/v1/reconstruction/start")
async def start_reconstruction(req: ReconstructionRequest):
    """
    Start an asynchronous reconstruction job for the given image artifact.
    Returns a job_id for status polling and WebSocket event subscription.
    """
    if not global_artifact_store.exists(req.artifact_id):
        raise HTTPException(status_code=404, detail=f"Artifact '{req.artifact_id}' not found")

    job = global_job_manager.create_job("reconstruct_garment_from_image")

    # Phase 27 Wave 4 fix (P2-2 / Phase 3): this previously ran a fixed
    # sequence of `await asyncio.sleep(0.1)` calls paired with hardcoded
    # progress percentages (5%, 20%, 35%...) completely disconnected from
    # any real work — exactly the "sleep() pretending to be computation"
    # pattern Phase 27 forbids. Progress is now reported via
    # report_progress(completed, total, stage) as each REAL pipeline
    # stage function actually completes — 5 real units of work
    # (segment/classify/extract-landmarks/estimate-params/estimate-material),
    # not a fabricated timer. The underlying stage implementations
    # (MockGarmentSegmenter etc.) are themselves mock/heuristic — a
    # separate, already-documented P3-scoped limitation
    # (audit/10_vision_audit.md) — but THIS function's progress reporting
    # is now honest about the real number of real function calls made,
    # which is the part actually in scope to fix this wave.
    RECONSTRUCTION_STAGES = ["segment", "classify", "extract_landmarks", "estimate_parameters", "estimate_material"]

    async def reconstruction_work(is_cancelled=None, report_progress=None):
        import asyncio
        artifact = global_artifact_store.get(req.artifact_id)
        total = len(RECONSTRUCTION_STAGES)

        def _check_and_report(completed: int, stage: str):
            if report_progress:
                report_progress(completed, total, stage)

        # `await asyncio.sleep(0)` below is a real cooperative yield point
        # (zero simulated duration) — NOT a fake-progress delay. Without
        # it, this coroutine runs all 5 real stage calls back-to-back with
        # no `await` in between and never returns control to the event
        # loop, meaning a concurrently-arriving cancel request could never
        # actually be observed until after the job already finished (this
        # was verified empirically while fixing this function: removing
        # the old fake `sleep(0.1)` calls made the job complete so fast
        # that mid-flight cancellation became unreachable). Yielding
        # control between real stages is standard, honest async practice.
        if is_cancelled and is_cancelled():
            return {"cancelled": True, "stage_reached": "not_started"}
        seg = MockGarmentSegmenter().segment(artifact)
        _check_and_report(1, "segment")
        await asyncio.sleep(0)

        if is_cancelled and is_cancelled():
            return {"cancelled": True, "stage_reached": "segment"}
        clf = MockGarmentClassifier().classify(artifact, seg)
        _check_and_report(2, "classify")
        await asyncio.sleep(0)

        if is_cancelled and is_cancelled():
            return {"cancelled": True, "stage_reached": "classify"}
        lms = MockLandmarkExtractor().extract(artifact, seg, clf)
        _check_and_report(3, "extract_landmarks")
        await asyncio.sleep(0)

        if is_cancelled and is_cancelled():
            return {"cancelled": True, "stage_reached": "extract_landmarks"}
        params = GarmentParameterEstimator().estimate(lms, seg)
        _check_and_report(4, "estimate_parameters")
        await asyncio.sleep(0)

        # Apply user overrides
        for param_name, val in (req.user_overrides or {}).items():
            params[param_name] = EstimatedParameter(
                value=float(val), confidence=1.0, source=ParameterSource.USER_OVERRIDE
            )

        material = GarmentParameterEstimator.estimate_material(artifact.path)
        _check_and_report(5, "estimate_material")

        spec = GarmentSpecification(
            garment_type=clf.garment_type,
            type_confidence=clf.confidence,
            parameters=params,
            material=material,
            landmarks=lms,
            segmentation=seg,
            source_artifact_id=req.artifact_id,
            pipeline_version="4.0.0",
        )

        return {
            "status": "completed",
            "garment_type": spec.garment_type.value,
            "type_confidence": spec.type_confidence,
            "parameters": {k: {"value": v.value, "confidence": v.confidence, "source": v.source}
                           for k, v in spec.parameters.items()},
            "material": spec.material.model_dump(),
            "warnings": spec.warnings,
        }

    global_job_manager.start_job(job.job_id, reconstruction_work, broadcast)

    global_audit_log.append(
        request_id=f"req_{uuid.uuid4().hex[:8]}", user_id="unknown", workspace_id="unknown",
        operation="reconstruction.start", resource=req.artifact_id,
        old_revision=None, new_revision=None, result="SUCCESS",
    )
    return {"job_id": job.job_id, "status": "created", "artifact_id": req.artifact_id}


@app.get("/api/v1/reconstruction/{job_id}")
def get_reconstruction_status(job_id: str):
    job = global_job_manager.get_job(job_id)
    if not job:
        raise HTTPException(status_code=404, detail="Reconstruction job not found")
    return job.dict()


class ParameterOverrideRequest(BaseModel):
    parameter: str
    value: float
    unit: str = "m"


@app.post("/api/v1/reconstruction/{job_id}/override")
async def override_parameter(job_id: str, override: ParameterOverrideRequest):
    """
    Allow the user to override a single estimated parameter.
    Source is recorded as USER_OVERRIDE with confidence=1.0.
    """
    job = global_job_manager.get_job(job_id)
    if not job:
        raise HTTPException(status_code=404, detail="Job not found")
    if job.status != JobStatus.COMPLETED:
        raise HTTPException(status_code=409, detail="Job must be completed before overriding")

    await broadcast({
        "event": "reconstruction.parameter_override",
        "job_id": job_id,
        "parameter": override.parameter,
        "value": override.value,
        "source": "USER_OVERRIDE",
    })
    global_audit_log.append(
        request_id=f"req_{uuid.uuid4().hex[:8]}", user_id="unknown", workspace_id="unknown",
        operation="reconstruction.override", resource=job_id,
        old_revision=None, new_revision=None, result="SUCCESS",
    )

    return {
        "job_id": job_id,
        "parameter": override.parameter,
        "value": override.value,
        "source": "USER_OVERRIDE",
        "confidence": 1.0,
    }


# ── Persistent Garment Document Endpoints (Phase 10) ─────────────────────────

class DocumentCreateRequest(BaseModel):
    garment_kind: str
    name: Optional[str] = None
    save_path: Optional[str] = None
    discard_unsaved: bool = False   # explicit user decision: replace a session document with unsaved changes
    session_id: str = "default_session"
    workspace_id: str = "ws_default"
    user_id: str = "user_admin"


class DocumentOpenRequest(BaseModel):
    path: str
    discard_unsaved: bool = False   # as DocumentCreateRequest.discard_unsaved
    session_id: str = "default_session"
    workspace_id: str = "ws_default"
    user_id: str = "user_admin"


class DocumentSaveRequest(BaseModel):
    path: Optional[str] = None
    session_id: str = "default_session"
    workspace_id: str = "ws_default"
    user_id: str = "user_admin"
    approved: bool = False


class DocumentUndoRequest(BaseModel):
    save: bool = False
    session_id: str = "default_session"
    workspace_id: str = "ws_default"
    user_id: str = "user_admin"


def _authorize_doc_workspace(workspace_id: str, user_id: str, required_perm: str):
    from python.workspace.permissions import PermissionMatrix
    ws = global_workspace_registry.get(workspace_id)
    if ws is None:
        raise HTTPException(status_code=404, detail=f"Workspace '{workspace_id}' not found")
    if not PermissionMatrix.check_permission(ws, user_id, required_perm):
        raise HTTPException(status_code=403, detail=f"User '{user_id}' lacks '{required_perm}' in workspace '{workspace_id}'")
    return ws


def _begin_document_replacement(req) -> int:
    """Refuses to replace a session document that has unsaved changes (409 UNSAVED_CHANGES) unless the request
    discards them; returns the document version the replacement applies to."""
    version = global_document_store.version(req.workspace_id, req.session_id)
    blocked = global_document_store.replacement_blocked(req.workspace_id, req.session_id)
    if blocked and not req.discard_unsaved:
        raise HTTPException(status_code=409, detail=f"UNSAVED_CHANGES: {blocked}")
    return version


@app.get("/api/v1/documents/active")
def get_active_document(workspace_id: str = "ws_default", session_id: str = "default_session", user_id: str = "user_admin"):
    _authorize_doc_workspace(workspace_id, user_id, "VIEW_PROJECT")
    st = global_document_store.get(workspace_id, session_id)
    return {
        "summary": global_document_store.snapshot_summary(workspace_id, session_id),
        "document": st.document if st else None,
        "file_path": st.file_path if st else None,
        "dirty": st.dirty if st else False,
    }


@app.get("/api/v1/documents/revisions")
def get_document_revisions(workspace_id: str = "ws_default", session_id: str = "default_session", user_id: str = "user_admin"):
    _authorize_doc_workspace(workspace_id, user_id, "VIEW_PROJECT")
    st = global_document_store.get(workspace_id, session_id)
    if not st or not st.document:
        raise HTTPException(status_code=404, detail="No active garment document for this session")
    return {
        "document_id": st.document.get("documentId"),
        "revision": st.document.get("revision"),
        "revision_history": st.document.get("revisionHistory", []),
        "undo_depth": len(st.undo_stack),
        "redo_depth": len(st.redo_stack),
        "fit_history": st.fit_history,
        "motion_history": st.motion_history,
    }


@app.post("/api/v1/documents/create")
async def create_document_endpoint(req: DocumentCreateRequest):
    _authorize_doc_workspace(req.workspace_id, req.user_id, "EDIT_DESIGN")
    version = _begin_document_replacement(req)
    req_id = f"doc_{uuid.uuid4().hex[:8]}"
    params: Dict[str, Any] = {"garment_kind": req.garment_kind, "actor": req.user_id, "source": "api"}
    if req.name:
        params["name"] = req.name
    if req.save_path:
        params["save_path"] = req.save_path
    try:
        out = await global_engine_client.execute_tool("document_create", params, request_id=req_id, timeout_s=120.0)
    except EngineError as e:
        raise HTTPException(status_code=503, detail=str(e))
    if not out.get("success"):
        raise HTTPException(status_code=400, detail=f"{out.get('errorCode')}: {out.get('error')}")
    data = out["data"]
    try:
        st = global_document_store.set_document(
            req.workspace_id, req.session_id, data["document"],
            file_path=req.save_path, push_undo=False, dirty=not bool(req.save_path), expected_version=version
        )
    except DocumentConflictError as e:
        raise HTTPException(status_code=409, detail=f"{e.code}: {e}")
    global_audit_log.append(
        request_id=req_id, user_id=req.user_id, workspace_id=req.workspace_id,
        operation="document.create", resource=st.document.get("documentId", req.garment_kind),
        old_revision=None, new_revision=st.document.get("revision"), result="SUCCESS",
    )
    return {"request_id": req_id, "document": st.document, "parameters": data.get("parameters", []), "file_path": st.file_path}


@app.post("/api/v1/documents/open")
async def open_document_endpoint(req: DocumentOpenRequest):
    _authorize_doc_workspace(req.workspace_id, req.user_id, "VIEW_PROJECT")
    version = _begin_document_replacement(req)
    req_id = f"doc_{uuid.uuid4().hex[:8]}"
    try:
        out = await global_engine_client.execute_tool("document_load", {"path": req.path, "build": True}, request_id=req_id, timeout_s=120.0)
    except EngineError as e:
        raise HTTPException(status_code=503, detail=str(e))
    if not out.get("success"):
        raise HTTPException(status_code=400, detail=f"{out.get('errorCode')}: {out.get('error')}")
    data = out["data"]
    try:
        st = global_document_store.set_document(
            req.workspace_id, req.session_id, data["document"],
            file_path=req.path, push_undo=False, dirty=False, expected_version=version
        )
    except DocumentConflictError as e:
        raise HTTPException(status_code=409, detail=f"{e.code}: {e}")
    global_audit_log.append(
        request_id=req_id, user_id=req.user_id, workspace_id=req.workspace_id,
        operation="document.open", resource=req.path,
        old_revision=None, new_revision=st.document.get("revision"), result="SUCCESS",
    )
    return {"request_id": req_id, "document": st.document, "parameters": data.get("parameters", []),
            "file_path": req.path, "migrated_from_v1": data.get("migrated_from_v1", False)}


@app.post("/api/v1/documents/save")
async def save_document_endpoint(req: DocumentSaveRequest):
    _authorize_doc_workspace(req.workspace_id, req.user_id, "EDIT_DESIGN")
    if not req.approved:
        return JSONResponse(
            status_code=409,
            content={"error_code": "APPROVAL_REQUIRED", "detail": "Explicit human approval (approved=true) is required to save GarmentDocument."},
        )
    st = global_document_store.get(req.workspace_id, req.session_id)
    if not st or not st.document:
        raise HTTPException(status_code=404, detail="No active garment document to save")
    target = req.path or st.file_path
    if not target:
        raise HTTPException(status_code=400, detail="Save path is required")
    req_id = f"doc_{uuid.uuid4().hex[:8]}"
    try:
        out = await global_engine_client.execute_tool("document_save", {"path": target, "document": st.document}, request_id=req_id, timeout_s=120.0)
    except EngineError as e:
        raise HTTPException(status_code=503, detail=str(e))
    if not out.get("success"):
        raise HTTPException(status_code=400, detail=f"{out.get('errorCode')}: {out.get('error')}")
    after = global_document_store.mark_saved(req.workspace_id, req.session_id, target, expected_version=st.version)
    global_audit_log.append(
        request_id=req_id, user_id=req.user_id, workspace_id=req.workspace_id,
        operation="document.save", resource=target,
        old_revision=st.document.get("revision"), new_revision=st.document.get("revision"), result="SUCCESS",
    )
    return {"request_id": req_id, "saved": True, "path": target, "document": out["data"]["document"],
            "newer_changes_unsaved": bool(after and after.dirty)}


@app.post("/api/v1/documents/undo")
async def undo_document_endpoint(req: DocumentUndoRequest):
    _authorize_doc_workspace(req.workspace_id, req.user_id, "EDIT_DESIGN")
    st = global_document_store.get(req.workspace_id, req.session_id)
    if not st or not st.undo_stack or not st.document:
        raise HTTPException(status_code=409, detail="Nothing to undo")
    candidate = st.undo_stack[-1]
    req_id = f"doc_{uuid.uuid4().hex[:8]}"
    op = "document_save" if (req.save and st.file_path) else "document_validate"
    ep = {"path": st.file_path, "document": candidate} if (op == "document_save") else {"document": candidate}
    try:
        out = await global_engine_client.execute_tool(op, ep, request_id=req_id, timeout_s=120.0)
    except EngineError as e:
        raise HTTPException(status_code=503, detail=str(e))
    if not out.get("success"):
        raise HTTPException(status_code=400, detail=f"{out.get('errorCode')}: {out.get('error')}")
    try:
        restored, replaced = global_document_store.undo(req.workspace_id, req.session_id, expected_version=st.version)
    except DocumentConflictError as e:
        raise HTTPException(status_code=409, detail=f"{e.code}: {e}")
    if op == "document_save" and st.file_path:
        global_document_store.mark_saved(req.workspace_id, req.session_id, st.file_path)
    global_audit_log.append(
        request_id=req_id, user_id=req.user_id, workspace_id=req.workspace_id,
        operation="document.undo", resource=(restored or {}).get("documentId", "unknown"),
        old_revision=(replaced or {}).get("revision"), new_revision=(restored or {}).get("revision"), result="SUCCESS",
    )
    return {"request_id": req_id, "restored_document": restored, "previous_revision": (replaced or {}).get("revision")}


# ── WebSocket ─────────────────────────────────────────────────────────────────

@app.websocket("/ws/session")
async def websocket_session(websocket: WebSocket):
    await websocket.accept()
    active_connections.append(websocket)
    try:
        while True:
            data = await websocket.receive_text()
            await websocket.send_text(json.dumps({"event": "ack", "data": data}))
    except WebSocketDisconnect:
        active_connections.remove(websocket)
