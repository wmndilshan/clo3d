"""
Phase 22 — Model Registry, Lineage, Deployment States & Promotion Governance.

Engineering Rules:
- MODEL VERSIONS ARE IMMUTABLE.
- PRODUCTION MODELS REQUIRE HUMAN-GATED PROMOTION.
- SHADOW MODE MUST NOT MUTATE PRODUCTION.
- MODEL ROLLBACK MUST ALWAYS BE POSSIBLE.
- ALL MODELS MUST BE TRACEABLE TO TRAINING RUNS.
"""
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Any
from enum import Enum
import time
import uuid

from python.foundation.models import ModelDeploymentState, RevalidationState


@dataclass
class ModelLineage:
    """Every model references its dataset snapshot, code version, config, and training seed."""
    dataset_version_id: str
    code_version: str
    config: Dict[str, Any]
    training_seed: int
    training_run_id: str


@dataclass
class CalibrationMetrics:
    """Model calibration measurements."""
    ece: float = 0.0           # Expected Calibration Error
    brier_score: float = 0.0
    confidence_reliability: float = 0.0   # % predictions where confidence matches accuracy

    def passes(self, max_ece: float = 0.1) -> bool:
        return self.ece <= max_ece


@dataclass
class CheckpointRecord:
    """Training checkpoint metadata."""
    checkpoint_id: str
    model_version_id: str
    dataset_version_id: str
    epoch: int
    metrics: Dict[str, float]
    path: str
    created_at: float = field(default_factory=time.time)


@dataclass
class ModelPromotionChecklist:
    """
    All items MUST be True before a candidate can be promoted to PRODUCTION.
    Human approval is the final gate.
    """
    benchmark_passed: bool = False
    calibration_passed: bool = False
    domain_validation_passed: bool = False
    security_validation_passed: bool = False
    regression_check_passed: bool = False
    human_approved: bool = False
    approved_by: Optional[str] = None
    approved_at: Optional[float] = None

    def is_complete(self) -> bool:
        return all([
            self.benchmark_passed,
            self.calibration_passed,
            self.domain_validation_passed,
            self.security_validation_passed,
            self.regression_check_passed,
            self.human_approved,
        ])


@dataclass
class FoundationModelRecord:
    """
    Immutable model record. Versions are immutable once created.
    """
    version_id: str
    model_id: str
    version_name: str
    lineage: ModelLineage
    metrics: Dict[str, float] = field(default_factory=dict)
    calibration: Optional[CalibrationMetrics] = None
    deployment_state: ModelDeploymentState = ModelDeploymentState.EXPERIMENTAL
    revalidation_state: RevalidationState = RevalidationState.OK
    promotion_checklist: ModelPromotionChecklist = field(default_factory=ModelPromotionChecklist)
    created_at: float = field(default_factory=time.time)
    description: str = ""


@dataclass
class ModelImprovementPolicy:
    """Specifies when retraining, shadow evaluation, and human review are required."""
    # Drift thresholds
    drift_alert_threshold: float = 0.1
    drift_retraining_evidence_threshold: float = 0.25
    # Accuracy degradation
    accuracy_degradation_for_shadow: float = 0.03
    accuracy_degradation_for_human_review: float = 0.05
    # Minimum evidence before retraining
    min_feedback_samples_for_retraining: int = 100
    min_disagreement_cases_for_review: int = 10

    def requires_retraining_evidence(self, drift_score: float, feedback_count: int) -> bool:
        return (drift_score >= self.drift_retraining_evidence_threshold and
                feedback_count >= self.min_feedback_samples_for_retraining)

    def requires_shadow_evaluation(self, accuracy_drop: float) -> bool:
        return accuracy_drop >= self.accuracy_degradation_for_shadow

    def requires_human_review(self, accuracy_drop: float) -> bool:
        return accuracy_drop >= self.accuracy_degradation_for_human_review


class FoundationModelRegistry:
    """
    Extends Phase 8 model registry for foundation model tracking.
    Tracks model versions, deployment states, lineage, and promotion history.
    """

    def __init__(self):
        self._records: Dict[str, FoundationModelRecord] = {}
        self._production_id: Optional[str] = None
        self._rollback_stack: List[str] = []  # version_ids in production order
        self._checkpoints: Dict[str, CheckpointRecord] = {}

    def register(self, record: FoundationModelRecord) -> FoundationModelRecord:
        self._records[record.version_id] = record
        return record

    def get(self, version_id: str) -> FoundationModelRecord:
        r = self._records.get(version_id)
        if not r:
            raise KeyError(f"Model version '{version_id}' not found.")
        return r

    def promote_to_shadow(self, version_id: str) -> FoundationModelRecord:
        """Promote to SHADOW. Shadow mode MUST NOT mutate production."""
        record = self.get(version_id)
        if record.deployment_state not in (ModelDeploymentState.EXPERIMENTAL, ModelDeploymentState.VALIDATED):
            raise ValueError(f"Cannot promote to SHADOW from state: {record.deployment_state.value}")
        record.deployment_state = ModelDeploymentState.SHADOW
        return record

    def promote_to_production(
        self,
        version_id: str,
        checklist: ModelPromotionChecklist,
    ) -> FoundationModelRecord:
        """
        Promote to PRODUCTION. All checklist items + human approval REQUIRED.
        Previous production model is pushed to rollback stack.
        """
        record = self.get(version_id)

        if not checklist.is_complete():
            raise PermissionError(
                "PROMOTION_BLOCKED: ModelPromotionChecklist is incomplete. "
                "All items including human_approved must be True."
            )

        record.promotion_checklist = checklist
        record.deployment_state = ModelDeploymentState.PRODUCTION

        # Rollback stack management
        if self._production_id and self._production_id != version_id:
            self._rollback_stack.append(self._production_id)
            prev = self._records[self._production_id]
            prev.deployment_state = ModelDeploymentState.DEPRECATED

        self._production_id = version_id
        return record

    def rollback(self) -> FoundationModelRecord:
        """Instant rollback to previous production model."""
        if not self._rollback_stack:
            raise RuntimeError("No previous production model available for rollback.")

        # Deprecate current
        if self._production_id:
            self._records[self._production_id].deployment_state = ModelDeploymentState.DEPRECATED

        prev_id = self._rollback_stack.pop()
        self._records[prev_id].deployment_state = ModelDeploymentState.PRODUCTION
        self._production_id = prev_id
        return self._records[prev_id]

    def get_production(self) -> Optional[FoundationModelRecord]:
        if not self._production_id:
            return None
        return self._records.get(self._production_id)

    def mark_revalidation_required(self, version_id: str):
        """Mark a model as requiring revalidation (e.g., due to dataset deletion)."""
        record = self.get(version_id)
        record.revalidation_state = RevalidationState.REVALIDATION_REQUIRED

    def add_checkpoint(self, checkpoint: CheckpointRecord):
        self._checkpoints[checkpoint.checkpoint_id] = checkpoint

    def get_by_state(self, state: ModelDeploymentState) -> List[FoundationModelRecord]:
        return [r for r in self._records.values() if r.deployment_state == state]
