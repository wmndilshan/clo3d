"""
Temporal Job Engine for Phase 26 Real-World 4D Garment Digital Twin.
Provides resumable background jobs: VideoProcessingJob, TemporalTrackingJob, DynamicReconstructionJob, MaterialIdentificationJob, DynamicFitJob.
"""

from dataclasses import dataclass, field
from typing import Dict, List, Any, Optional
import time
import uuid


@dataclass
class JobCheckpoint:
    checkpoint_id: str
    frame_index: int
    total_frames: int
    progress_percent: float
    timestamp: float
    state_payload: Dict[str, Any] = field(default_factory=dict)


class BaseTemporalJob:
    """Base class for all background jobs supporting pause, resume, cancel, and checkpointing."""

    def __init__(self, job_name: str, total_frames: int = 30):
        self.job_id = f"job_{job_name}_{str(uuid.uuid4())[:8]}"
        self.job_name = job_name
        self.total_frames = total_frames
        self.current_frame = 0
        self.status = "CREATED"  # "CREATED", "RUNNING", "PAUSED", "COMPLETED", "CANCELLED", "FAILED"
        self.checkpoints: List[JobCheckpoint] = []
        self.result: Optional[Dict[str, Any]] = None

    def start(self):
        self.status = "RUNNING"

    def pause(self):
        if self.status == "RUNNING":
            self.status = "PAUSED"
            self.save_checkpoint()

    def resume(self):
        if self.status == "PAUSED":
            self.status = "RUNNING"

    def cancel(self):
        self.status = "CANCELLED"

    def save_checkpoint(self) -> JobCheckpoint:
        pct = (self.current_frame / self.total_frames * 100.0) if self.total_frames > 0 else 0.0
        cp = JobCheckpoint(
            checkpoint_id=f"cp_{self.job_id}_{self.current_frame}",
            frame_index=self.current_frame,
            total_frames=self.total_frames,
            progress_percent=pct,
            timestamp=time.time(),
            state_payload={"status": self.status}
        )
        self.checkpoints.append(cp)
        return cp

    def step(self) -> bool:
        """Advance job by 1 frame. Returns True if job completed."""
        if self.status != "RUNNING":
            return False

        self.current_frame += 1
        if self.current_frame >= self.total_frames:
            self.status = "COMPLETED"
            self.save_checkpoint()
            return True
        return False


class VideoProcessingJob(BaseTemporalJob):
    def __init__(self, total_frames: int = 30):
        super().__init__("VideoProcessing", total_frames)


class TemporalTrackingJob(BaseTemporalJob):
    def __init__(self, total_frames: int = 30):
        super().__init__("TemporalTracking", total_frames)


class DynamicReconstructionJob(BaseTemporalJob):
    def __init__(self, total_frames: int = 30):
        super().__init__("DynamicReconstruction", total_frames)


class MaterialIdentificationJob(BaseTemporalJob):
    def __init__(self, total_frames: int = 30):
        super().__init__("MaterialIdentification", total_frames)


class DynamicFitJob(BaseTemporalJob):
    def __init__(self, total_frames: int = 30):
        super().__init__("DynamicFit", total_frames)
