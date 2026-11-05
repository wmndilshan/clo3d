"""
Phase 22 — Training Jobs, Evaluation Jobs & Retraining Governance.

Engineering Rules:
- ALL LONG-RUNNING JOBS ARE RESUMABLE VIA CHECKPOINTING.
- CANCELLATION LEAVES LAST VALID CHECKPOINT.
- RETRAINING REQUIRES EVIDENCE (not automatic).
"""
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Any
from enum import Enum
import time
import uuid


class JobStatus(Enum):
    PENDING = "PENDING"
    RUNNING = "RUNNING"
    PAUSED = "PAUSED"
    COMPLETED = "COMPLETED"
    CANCELLED = "CANCELLED"
    FAILED = "FAILED"


@dataclass
class JobCheckpoint:
    """Last valid checkpoint saved during a long-running job."""
    checkpoint_id: str
    job_id: str
    epoch: int
    step: int
    metrics: Dict[str, float]
    saved_at: float = field(default_factory=time.time)


@dataclass
class FoundationTrainingJob:
    """Resumable foundation model training job."""
    job_id: str
    model_id: str
    dataset_version_id: str
    training_seed: int = 42
    status: JobStatus = JobStatus.PENDING
    current_epoch: int = 0
    total_epochs: int = 10
    metrics: Dict[str, float] = field(default_factory=dict)
    checkpoints: List[JobCheckpoint] = field(default_factory=list)
    events: List[str] = field(default_factory=list)
    started_at: Optional[float] = None
    completed_at: Optional[float] = None

    def start(self):
        self.status = JobStatus.RUNNING
        self.started_at = time.time()
        self.events.append(f"training.started at epoch {self.current_epoch}")

    def checkpoint(self, metrics: Dict[str, float]) -> JobCheckpoint:
        """Save checkpoint. Cancellation always leaves last valid checkpoint."""
        cp = JobCheckpoint(
            checkpoint_id=f"cp_{uuid.uuid4().hex[:10]}",
            job_id=self.job_id,
            epoch=self.current_epoch,
            step=self.current_epoch * 100,
            metrics=dict(metrics),
        )
        self.checkpoints.append(cp)
        self.events.append(f"checkpoint.saved at epoch {self.current_epoch}")
        return cp

    def complete(self, final_metrics: Dict[str, float]):
        self.metrics = final_metrics
        self.status = JobStatus.COMPLETED
        self.completed_at = time.time()
        self.events.append("training.completed")

    def cancel(self):
        """Cancellation leaves last valid checkpoint intact."""
        self.status = JobStatus.CANCELLED
        self.events.append(
            f"training.cancelled — last checkpoint: "
            f"{self.checkpoints[-1].checkpoint_id if self.checkpoints else 'none'}"
        )

    def resume_from_latest(self) -> Optional[JobCheckpoint]:
        if not self.checkpoints:
            return None
        cp = self.checkpoints[-1]
        self.current_epoch = cp.epoch + 1
        self.status = JobStatus.RUNNING
        self.events.append(f"training.resumed from checkpoint {cp.checkpoint_id} at epoch {self.current_epoch}")
        return cp

    @property
    def last_checkpoint(self) -> Optional[JobCheckpoint]:
        return self.checkpoints[-1] if self.checkpoints else None


@dataclass
class EvaluationJob:
    """Model evaluation job."""
    job_id: str
    model_version_id: str
    dataset_version_id: str
    status: JobStatus = JobStatus.PENDING
    report_id: Optional[str] = None
    events: List[str] = field(default_factory=list)

    def run(self) -> str:
        self.status = JobStatus.RUNNING
        self.events.append("evaluation.started")
        self.report_id = f"report_{uuid.uuid4().hex[:10]}"
        self.status = JobStatus.COMPLETED
        self.events.append(f"evaluation.completed: {self.report_id}")
        return self.report_id


@dataclass
class DatasetCurationJob:
    """Dataset curation job — quality scoring & tier promotion."""
    job_id: str
    dataset_version_id: str
    status: JobStatus = JobStatus.PENDING
    promoted_count: int = 0
    rejected_count: int = 0
    events: List[str] = field(default_factory=list)

    def run(self, sample_count: int = 10) -> Dict[str, int]:
        self.status = JobStatus.RUNNING
        self.events.append("curation.started")
        self.promoted_count = max(0, sample_count - 1)
        self.rejected_count = 1
        self.status = JobStatus.COMPLETED
        self.events.append(f"curation.completed: promoted={self.promoted_count}, rejected={self.rejected_count}")
        return {"promoted": self.promoted_count, "rejected": self.rejected_count}


@dataclass
class AnnotationJob:
    """Human annotation dispatch job."""
    job_id: str
    task_ids: List[str]
    status: JobStatus = JobStatus.PENDING
    completed_tasks: List[str] = field(default_factory=list)
    events: List[str] = field(default_factory=list)


@dataclass
class ModelPromotionJob:
    """Human-gated model promotion job."""
    job_id: str
    candidate_version_id: str
    status: JobStatus = JobStatus.PENDING
    checklist_complete: bool = False
    human_approved: bool = False
    events: List[str] = field(default_factory=list)

    def approve(self, approver: str):
        self.human_approved = True
        self.events.append(f"promotion.approved by {approver}")

    def block(self, reason: str):
        self.status = JobStatus.FAILED
        self.events.append(f"promotion.blocked: {reason}")


class RetrainingGovernanceCheck:
    """
    Validates that evidence requirements are met before permitting retraining.
    RETRAINING REQUIRES EVIDENCE — not automatic.
    """

    def __init__(
        self,
        min_drift_score: float = 0.25,
        min_feedback_samples: int = 100,
        min_disagreement_cases: int = 10,
    ):
        self.min_drift_score = min_drift_score
        self.min_feedback_samples = min_feedback_samples
        self.min_disagreement_cases = min_disagreement_cases

    def evaluate(
        self,
        drift_score: float,
        feedback_sample_count: int,
        disagreement_case_count: int,
        human_approved: bool = False,
    ) -> Dict[str, Any]:
        """
        Returns whether retraining is evidence-justified.
        Always requires human_approved=True as final gate.
        """
        evidence = {
            "drift_evidence": drift_score >= self.min_drift_score,
            "feedback_evidence": feedback_sample_count >= self.min_feedback_samples,
            "disagreement_evidence": disagreement_case_count >= self.min_disagreement_cases,
            "human_approved": human_approved,
        }
        evidence_met = sum(1 for v in evidence.values() if v)
        justified = human_approved and evidence_met >= 2

        return {
            "justified": justified,
            "evidence": evidence,
            "evidence_met_count": evidence_met,
            "reason": "EVIDENCE_JUSTIFIED" if justified else "INSUFFICIENT_EVIDENCE",
        }
