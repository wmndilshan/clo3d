"""
Reconstruction Job Module — Phase 6

Async job for Inverse Pattern Reconstruction with progress tracking, event streaming,
and cancellation support.
"""
import asyncio
from typing import Callable, Optional, Dict, Any

from python.jobs.job_manager import JobInfo, JobManager, global_job_manager
from python.schemas.inverse_reconstruction_schemas import (
    ReferenceGarmentObservation,
    GarmentReconstructionResult,
    OptimizationSpeedMode,
)
from python.vision.reconstruction_engine import GarmentReconstructionEngine


class ReconstructionJob:
    def __init__(
        self,
        observation: ReferenceGarmentObservation,
        speed_mode: OptimizationSpeedMode = OptimizationSpeedMode.FAST,
        event_callback: Optional[Callable[[str, Dict[str, Any]], None]] = None,
    ):
        self.job_info = global_job_manager.create_job("inverse_pattern_reconstruction")
        self.id = self.job_info.job_id
        self.observation = observation
        self.speed_mode = speed_mode
        self.event_callback = event_callback
        self.engine = GarmentReconstructionEngine()
        self.result: Optional[GarmentReconstructionResult] = None
        self.cancelled = False

    def is_cancelled(self) -> bool:
        return self.cancelled or self.job_info.status == "cancelled"

    def cancel(self) -> None:
        self.cancelled = True
        global_job_manager.cancel_job(self.id)

    @property
    def status(self):
        return self.job_info.status

    @status.setter
    def status(self, val):
        self.job_info.status = val

    @property
    def progress(self):
        return self.job_info.progress

    @progress.setter
    def progress(self, val):
        self.job_info.progress = val

    def emit_event(self, event_name: str, payload: Dict[str, Any]) -> None:
        if self.event_callback:
            self.event_callback(event_name, payload)

    async def execute(self) -> None:
        try:
            self.status = "running"
            self.progress = 0.05
            self.emit_event("reconstruction.started", {"job_id": self.id, "observation_id": self.observation.observation_id})

            # Stage 1: Analysis
            await asyncio.sleep(0.01)
            if self.is_cancelled():
                return
            self.progress = 0.20
            self.emit_event("hypothesis.created", {"garment_type": self.observation.garment_type.value})

            # Stage 2: Optimization
            await asyncio.sleep(0.01)
            if self.is_cancelled():
                return
            self.progress = 0.50
            self.emit_event("iteration.started", {"stage": "CoordinateDescent"})

            rec_result = self.engine.reconstruct(self.observation, speed_mode=self.speed_mode)
            self.result = rec_result

            if self.is_cancelled():
                return

            self.progress = 0.90
            self.emit_event("comparison.completed", {"final_score": rec_result.final_score})

            # Stage 3: Finalization
            self.progress = 1.0
            self.status = "completed"
            self.emit_event("reconstruction.completed", {"reconstruction_id": rec_result.reconstruction_id})

        except Exception as e:
            self.status = "failed"
            self.job_info.error = str(e)
            self.emit_event("reconstruction.failed", {"error": str(e)})
