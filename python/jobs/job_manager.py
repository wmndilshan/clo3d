"""
Job Manager with cooperative cancellation and real (or explicitly
indeterminate) progress reporting.

State machine: QUEUED -> RUNNING -> {COMPLETED, FAILED, CANCELLED}
                        RUNNING -> CANCELLING -> CANCELLED

Cancellation is cooperative: cancel_job() only requests cancellation by
transitioning the job to CANCELLING. The running work (any async_func
that accepts an `is_cancelled` callable) must periodically check
`is_cancelled()` and stop. A job that has reached CANCELLED must never
later be overwritten to COMPLETED.

Phase 27 Wave 4 fix: this file previously contained a fake progress loop
(`for p in range(1, 11): await asyncio.sleep(0.05); job.progress = p/10.0`)
that ran BEFORE the real work started and reported 10%/20%/30%... on a
fixed timer regardless of what the actual operation was doing — exactly
the fabricated-progress pattern Phase 27 forbids. It has been removed.
Progress is now either real (an async_func may accept a `report_progress`
callable and report actual completed/total units, wired to
python/jobs/progress.py::ProgressModel) or explicitly INDETERMINATE
(no progress events beyond started/completed/failed/cancelled) — never a
fabricated percentage.
"""
import asyncio
import inspect
import logging
import uuid
import time
from enum import Enum
from typing import Dict, Any, Optional, Callable, Awaitable, Set
from pydantic import BaseModel, Field

from python.jobs.progress import ProgressModel

logger = logging.getLogger(__name__)


class JobStatus(str, Enum):
    QUEUED = "QUEUED"
    RUNNING = "RUNNING"
    CANCELLING = "CANCELLING"
    CANCELLED = "CANCELLED"
    COMPLETED = "COMPLETED"
    FAILED = "FAILED"


TERMINAL_STATUSES = {JobStatus.CANCELLED, JobStatus.COMPLETED, JobStatus.FAILED}


class JobInfo(BaseModel):
    job_id: str
    tool_name: str
    status: JobStatus = JobStatus.QUEUED
    progress: float = 0.0  # kept for backward compatibility with existing callers; 0.0 while indeterminate
    workspace_id: Optional[str] = None
    user_id: Optional[str] = None
    result: Optional[Dict[str, Any]] = None
    error: Optional[str] = None
    created_at: float = Field(default_factory=time.time)
    updated_at: float = Field(default_factory=time.time)


class JobManager:
    def __init__(self):
        self.jobs: Dict[str, JobInfo] = {}
        self._progress_models: Dict[str, ProgressModel] = {}
        self._tasks: Set[asyncio.Task] = set()

    def start_job(self, job_id: str, async_func, broadcast_cb=None) -> asyncio.Task:
        """Runs execute_job in the background. The event loop keeps only a weak reference to a task, so an unreferenced
        one can disappear before it finishes (leaving its job RUNNING forever): this manager holds it until done."""
        task = asyncio.create_task(self.execute_job(job_id, async_func, broadcast_cb))
        self._tasks.add(task)
        task.add_done_callback(self._tasks.discard)
        return task

    @staticmethod
    async def _notify(broadcast_cb, event: Dict[str, Any]) -> None:
        """Tells listeners about a job. A listener that fails must not change what happened to the job."""
        if broadcast_cb:
            try:
                await broadcast_cb(event)
            except Exception:
                logger.exception("job notification failed: %s", event.get("event"))

    def create_job(self, tool_name: str, workspace_id: Optional[str] = None,
                    user_id: Optional[str] = None) -> JobInfo:
        job_id = f"job_{uuid.uuid4().hex[:8]}"
        job = JobInfo(job_id=job_id, tool_name=tool_name, workspace_id=workspace_id, user_id=user_id)
        self.jobs[job_id] = job
        self._progress_models[job_id] = ProgressModel(current_stage="QUEUED")
        return job

    def is_cancelled(self, job_id: str) -> bool:
        job = self.jobs.get(job_id)
        return job is not None and job.status in (JobStatus.CANCELLING, JobStatus.CANCELLED)

    def get_progress(self, job_id: str) -> Optional[ProgressModel]:
        return self._progress_models.get(job_id)

    async def execute_job(
        self,
        job_id: str,
        async_func: Callable[..., Awaitable[Dict[str, Any]]],
        broadcast_cb: Optional[Callable[[Dict[str, Any]], Awaitable[None]]] = None,
    ):
        """
        Runs async_func to produce the job's result. async_func is called
        with `is_cancelled=<callable returning bool>` and/or
        `report_progress=<callable(completed, total, stage)>` if it
        declares those parameters (inspected via signature). Neither is
        required — a job with no progress reporting is simply
        INDETERMINATE throughout, which is honest, not a bug.
        """
        if job_id not in self.jobs:
            return
        job = self.jobs[job_id]
        if job.status == JobStatus.CANCELLING:
            # Wave 5 Step 3 fix: a job cancelled while still QUEUED (i.e.
            # cancel_job() raced ahead of execute_job ever starting) used
            # to hit the `job.status != JobStatus.QUEUED: return` guard
            # below and silently exit WITHOUT ever finalizing to
            # CANCELLED — leaving it permanently stuck in CANCELLING, a
            # non-terminal state, forever. Found via
            # tests/adversarial/test_job_state_machine_wave5.py running
            # 1000 real concurrent cancel-vs-execute races (test_08),
            # which failed 100% of the time before this fix. A stuck
            # CANCELLING job would never satisfy a client polling for a
            # terminal status.
            self._finalize_cancelled(job, broadcast_cb)
            await self._notify(broadcast_cb, {"event": "job.cancelled", "job_id": job_id})
            return
        if job.status != JobStatus.QUEUED:
            return
        job.status = JobStatus.RUNNING
        job.updated_at = time.time()
        progress = self._progress_models[job_id]
        progress.current_stage = "RUNNING"
        progress.started_at = time.time()
        await self._notify(broadcast_cb, {"event": "job.started", "job_id": job_id, "progress": progress.to_dict()})

        def _is_cancelled() -> bool:
            return self.is_cancelled(job_id)

        def _report_progress(completed: int, total: int, stage: str = "RUNNING"):
            progress.completed_units = completed
            progress.total_units = total
            progress.current_stage = stage
            job.progress = progress.progress_fraction or 0.0
            job.updated_at = time.time()

        try:
            sig = inspect.signature(async_func)
            kwargs = {}
            if "is_cancelled" in sig.parameters:
                kwargs["is_cancelled"] = _is_cancelled
            if "report_progress" in sig.parameters:
                kwargs["report_progress"] = _report_progress
            res = await async_func(**kwargs)

            # The work may itself have observed cancellation and returned a
            # partial/cancelled marker, or the job may have been cancelled
            # while async_func was running (checked one more time here).
            if _is_cancelled() or (isinstance(res, dict) and res.get("cancelled")):
                self._finalize_cancelled(job, broadcast_cb)
                await self._notify(broadcast_cb, {"event": "job.cancelled", "job_id": job_id})
                return

            job.status = JobStatus.COMPLETED
            job.result = res
            job.updated_at = time.time()
            progress.current_stage = "COMPLETED"
            await self._notify(broadcast_cb, {"event": "job.completed", "job_id": job_id, "result": res})
        except asyncio.CancelledError:
            # The service is stopping: the job did not finish, and must not look as if it were still running.
            if job.status not in TERMINAL_STATUSES:
                self._finalize_cancelled(job, broadcast_cb)
            raise
        except Exception as e:
            if _is_cancelled():
                self._finalize_cancelled(job, broadcast_cb)
                return
            job.status = JobStatus.FAILED
            job.error = str(e)
            job.updated_at = time.time()
            progress.current_stage = "FAILED"
            await self._notify(broadcast_cb, {"event": "job.failed", "job_id": job_id, "error": str(e)})

    def _finalize_cancelled(self, job: JobInfo, broadcast_cb=None) -> None:
        # A job that has reached CANCELLED must never be overwritten again.
        if job.status == JobStatus.CANCELLED:
            return
        job.status = JobStatus.CANCELLED
        job.updated_at = time.time()
        progress = self._progress_models.get(job.job_id)
        if progress:
            progress.current_stage = "CANCELLED"

    def get_job(self, job_id: str) -> Optional[JobInfo]:
        return self.jobs.get(job_id)

    def cancel_job(self, job_id: str) -> bool:
        job = self.jobs.get(job_id)
        if job is None:
            return False
        if job.status in TERMINAL_STATUSES:
            # Cannot cancel a job that has already finished.
            return False
        job.status = JobStatus.CANCELLING
        job.updated_at = time.time()
        return True


global_job_manager = JobManager()
