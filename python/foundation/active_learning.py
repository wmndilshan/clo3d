"""
Phase 22 — Active Learning, Model Disagreement & Annotation Workflow.
Selects high-value samples for human annotation based on uncertainty and model disagreement.
"""
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Any
from enum import Enum
import time
import uuid


class AnnotationTaskType(Enum):
    LANDMARK_CORRECTION = "LANDMARK_CORRECTION"
    COMPONENT_CORRECTION = "COMPONENT_CORRECTION"
    SEMANTIC_EDGE_CORRECTION = "SEMANTIC_EDGE_CORRECTION"
    MATERIAL_CORRECTION = "MATERIAL_CORRECTION"
    PATTERN_PARAMETER_CORRECTION = "PATTERN_PARAMETER_CORRECTION"


class SelectionReason(Enum):
    HIGH_UNCERTAINTY = "HIGH_UNCERTAINTY"
    MODEL_DISAGREEMENT = "MODEL_DISAGREEMENT"
    FREQUENT_HUMAN_CORRECTION = "FREQUENT_HUMAN_CORRECTION"
    RARE_GARMENT_TYPE = "RARE_GARMENT_TYPE"


@dataclass
class UncertaintyScore:
    """Model uncertainty output. ALL uncertainty must remain explicit."""
    sample_id: str
    model_version: str
    uncertainty: float            # 0.0 = certain, 1.0 = maximally uncertain
    task: str                     # garment_classification, pattern_params, etc.
    breakdown: Dict[str, float] = field(default_factory=dict)


@dataclass
class ModelPrediction:
    """A single model's prediction for a sample."""
    model_id: str
    model_version: str
    task: str
    prediction: Any
    confidence: float = 1.0


@dataclass
class ModelDisagreementRecord:
    """
    Records disagreement between heuristic / learned / foundation / agent predictions.
    Human review required.
    """
    record_id: str
    sample_id: str
    task: str
    predictions: List[ModelPrediction]
    disagreement_score: float          # 0.0 = full agreement, 1.0 = full disagreement
    assigned_to: Optional[str] = None  # human reviewer
    resolved: bool = False
    resolution: Optional[Any] = None
    created_at: float = field(default_factory=time.time)


@dataclass
class AnnotationTask:
    """Human annotation assignment for a sample."""
    task_id: str
    sample_id: str
    task_type: AnnotationTaskType
    selection_reason: SelectionReason
    priority: float = 0.5              # 0.0 = low, 1.0 = urgent
    assigned_to: Optional[str] = None
    completed: bool = False
    created_at: float = field(default_factory=time.time)


@dataclass
class AnnotationAuditRecord:
    """Immutable audit trail for every annotation change."""
    audit_id: str
    task_id: str
    sample_id: str
    annotator: str
    before: Dict[str, Any]
    after: Dict[str, Any]
    reason: str
    timestamp: float = field(default_factory=time.time)


class UncertaintySampler:
    """Prioritizes high-uncertainty examples for active learning."""

    def __init__(self, uncertainty_threshold: float = 0.5):
        self.uncertainty_threshold = uncertainty_threshold

    def select(
        self,
        uncertainty_scores: List[UncertaintyScore],
        top_k: int = 10,
    ) -> List[UncertaintyScore]:
        """Return top-k highest uncertainty samples exceeding threshold."""
        filtered = [u for u in uncertainty_scores if u.uncertainty >= self.uncertainty_threshold]
        return sorted(filtered, key=lambda u: u.uncertainty, reverse=True)[:top_k]


class ModelDisagreementQueue:
    """
    Detects and queues model disagreement cases for human review.
    Compares: heuristic / learned model / foundation model / agent prediction.
    """

    def __init__(self, disagreement_threshold: float = 0.3):
        self.disagreement_threshold = disagreement_threshold
        self._queue: List[ModelDisagreementRecord] = []

    def evaluate(self, sample_id: str, task: str, predictions: List[ModelPrediction]) -> Optional[ModelDisagreementRecord]:
        """Compute disagreement and enqueue if above threshold."""
        if len(predictions) < 2:
            return None

        # Disagreement: variance in confidence across predictions
        confidences = [p.confidence for p in predictions]
        mean_conf = sum(confidences) / len(confidences)
        variance = sum((c - mean_conf) ** 2 for c in confidences) / len(confidences)
        disagreement = min(1.0, variance * 4.0)  # scaled to [0, 1]

        if disagreement >= self.disagreement_threshold:
            record = ModelDisagreementRecord(
                record_id=f"dis_{uuid.uuid4().hex[:10]}",
                sample_id=sample_id,
                task=task,
                predictions=predictions,
                disagreement_score=round(disagreement, 4),
            )
            self._queue.append(record)
            return record
        return None

    @property
    def pending(self) -> List[ModelDisagreementRecord]:
        return [r for r in self._queue if not r.resolved]

    def resolve(self, record_id: str, resolution: Any, resolver: str):
        for r in self._queue:
            if r.record_id == record_id:
                r.resolved = True
                r.resolution = resolution
                r.assigned_to = resolver
                return
        raise KeyError(f"Disagreement record '{record_id}' not found.")


class ActiveLearningSelector:
    """
    Selects high-value samples for human annotation via:
    1. Uncertainty sampling
    2. Model disagreement
    3. Frequent human correction history
    """

    def __init__(self):
        self.uncertainty_sampler = UncertaintySampler(uncertainty_threshold=0.5)
        self.disagreement_queue = ModelDisagreementQueue(disagreement_threshold=0.3)
        self._annotation_tasks: List[AnnotationTask] = []
        self._audit_records: List[AnnotationAuditRecord] = []

    def select_from_uncertainty(
        self,
        uncertainty_scores: List[UncertaintyScore],
        top_k: int = 10,
    ) -> List[AnnotationTask]:
        """Generate annotation tasks for high-uncertainty samples."""
        selected = self.uncertainty_sampler.select(uncertainty_scores, top_k)
        tasks = []
        for u in selected:
            task = AnnotationTask(
                task_id=f"at_{uuid.uuid4().hex[:10]}",
                sample_id=u.sample_id,
                task_type=AnnotationTaskType.PATTERN_PARAMETER_CORRECTION,
                selection_reason=SelectionReason.HIGH_UNCERTAINTY,
                priority=u.uncertainty,
            )
            self._annotation_tasks.append(task)
            tasks.append(task)
        return tasks

    def select_from_disagreement(
        self,
        sample_id: str,
        task: str,
        predictions: List[ModelPrediction],
    ) -> Optional[AnnotationTask]:
        """Generate annotation task if model predictions disagree."""
        record = self.disagreement_queue.evaluate(sample_id, task, predictions)
        if record:
            ann_task = AnnotationTask(
                task_id=f"at_{uuid.uuid4().hex[:10]}",
                sample_id=sample_id,
                task_type=AnnotationTaskType.COMPONENT_CORRECTION,
                selection_reason=SelectionReason.MODEL_DISAGREEMENT,
                priority=record.disagreement_score,
            )
            self._annotation_tasks.append(ann_task)
            return ann_task
        return None

    def record_annotation(
        self,
        task_id: str,
        annotator: str,
        before: Dict[str, Any],
        after: Dict[str, Any],
        reason: str,
    ) -> AnnotationAuditRecord:
        """Record immutable annotation audit trail."""
        task = next((t for t in self._annotation_tasks if t.task_id == task_id), None)
        if task is None:
            raise KeyError(f"Annotation task '{task_id}' not found.")
        task.completed = True

        audit = AnnotationAuditRecord(
            audit_id=f"aud_{uuid.uuid4().hex[:10]}",
            task_id=task_id,
            sample_id=task.sample_id,
            annotator=annotator,
            before=before,
            after=after,
            reason=reason,
        )
        self._audit_records.append(audit)
        return audit

    @property
    def pending_tasks(self) -> List[AnnotationTask]:
        return [t for t in self._annotation_tasks if not t.completed]

    @property
    def audit_records(self) -> List[AnnotationAuditRecord]:
        return list(self._audit_records)
