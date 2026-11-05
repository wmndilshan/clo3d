"""
Phase 22 — Designer Feedback & Preference Model.
Captures designer corrections and builds workspace-scoped preference models.

Engineering Rules:
- CROSS-WORKSPACE ISOLATION REMAINS MANDATORY.
- USER CORRECTIONS ARE EVIDENCE (HIGH confidence).
- IMPLICIT BEHAVIOR IS LOWER CONFIDENCE.
- ALL DESIGNER FEEDBACK MUST PRESERVE PROVENANCE.
"""
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Any
from enum import Enum
import time
import uuid


class FeedbackType(Enum):
    ACCEPTED = "ACCEPTED"
    REJECTED = "REJECTED"
    MODIFIED = "MODIFIED"
    CORRECTED = "CORRECTED"
    PREFERRED = "PREFERRED"
    IGNORED = "IGNORED"


class FeedbackCategory(Enum):
    SILHOUETTE = "SILHOUETTE"
    MATERIAL = "MATERIAL"
    CONSTRUCTION = "CONSTRUCTION"
    COLOR = "COLOR"
    FIT = "FIT"
    PATTERN = "PATTERN"
    COST = "COST"
    GENERAL = "GENERAL"


class FeedbackConfidence(Enum):
    """
    Explicit correction (CORRECTED/REJECTED with reason) = HIGH.
    Acceptance without modification = MEDIUM.
    Implicit behavior (hover time, scroll depth) = LOW.
    """
    HIGH = "HIGH"
    MEDIUM = "MEDIUM"
    LOW = "LOW"


@dataclass
class DesignerFeedback:
    """
    Designer feedback record with full provenance.
    Rejection does not carry a single assumed reason — reason and category are explicit.
    """
    feedback_id: str
    workspace: str
    designer_id: str
    target_id: str                          # candidate_id, sample_id, suggestion_id
    feedback_type: FeedbackType
    category: FeedbackCategory
    confidence: FeedbackConfidence
    before_state: Optional[Dict[str, Any]] = None    # state before correction
    after_state: Optional[Dict[str, Any]] = None     # state after correction/modification
    reason: str = ""                        # explicit designer explanation
    model_version: str = "unknown"          # which model generated the suggestion
    dataset_version: str = "unknown"
    timestamp: float = field(default_factory=time.time)

    @classmethod
    def explicit_correction(
        cls,
        workspace: str,
        designer_id: str,
        target_id: str,
        category: FeedbackCategory,
        before: Dict[str, Any],
        after: Dict[str, Any],
        reason: str = "",
    ) -> "DesignerFeedback":
        return cls(
            feedback_id=f"fb_{uuid.uuid4().hex[:10]}",
            workspace=workspace,
            designer_id=designer_id,
            target_id=target_id,
            feedback_type=FeedbackType.CORRECTED,
            category=category,
            confidence=FeedbackConfidence.HIGH,
            before_state=before,
            after_state=after,
            reason=reason,
        )

    @classmethod
    def rejection(
        cls,
        workspace: str,
        designer_id: str,
        target_id: str,
        category: FeedbackCategory,
        reason: str = "",
    ) -> "DesignerFeedback":
        """Rejection must carry reason & category — not interpreted as a single cause."""
        return cls(
            feedback_id=f"fb_{uuid.uuid4().hex[:10]}",
            workspace=workspace,
            designer_id=designer_id,
            target_id=target_id,
            feedback_type=FeedbackType.REJECTED,
            category=category,
            confidence=FeedbackConfidence.HIGH if reason else FeedbackConfidence.MEDIUM,
            reason=reason,
        )


@dataclass
class PreferenceSignal:
    """Aggregated preference signal for a specific category within a workspace."""
    workspace: str
    category: FeedbackCategory
    signal_type: str                        # e.g. silhouette_preference, material_preference
    values: Dict[str, float] = field(default_factory=dict)   # option → score
    sample_count: int = 0
    last_updated: float = field(default_factory=time.time)


class DesignerPreferenceModel:
    """
    Workspace-scoped preference model.
    Learns silhouette, material, construction, color preferences from feedback.
    NEVER leaks preferences across workspaces.
    """

    def __init__(self, workspace: str):
        self.workspace = workspace
        self._signals: Dict[str, PreferenceSignal] = {}

    def update(self, feedback: DesignerFeedback):
        """Update preference signals from designer feedback."""
        if feedback.workspace != self.workspace:
            raise PermissionError(
                f"PERMISSION_DENIED: Cannot update workspace '{self.workspace}' "
                f"with feedback from workspace '{feedback.workspace}'."
            )

        key = f"{feedback.category.value}_{feedback.feedback_type.value}"
        if key not in self._signals:
            self._signals[key] = PreferenceSignal(
                workspace=self.workspace,
                category=feedback.category,
                signal_type=key,
            )

        sig = self._signals[key]
        # Weight: HIGH confidence feedback carries more weight
        weight = {"HIGH": 1.0, "MEDIUM": 0.5, "LOW": 0.2}[feedback.confidence.value]

        if feedback.after_state:
            for k, v in feedback.after_state.items():
                if isinstance(v, (int, float)):
                    sig.values[k] = sig.values.get(k, 0.0) + weight * float(v)
        sig.sample_count += 1
        sig.last_updated = time.time()

    def get_signals(self, category: Optional[FeedbackCategory] = None) -> List[PreferenceSignal]:
        if category:
            return [s for s in self._signals.values() if s.category == category]
        return list(self._signals.values())


class FeedbackStore:
    """
    Workspace-isolated feedback persistence layer.
    Cross-workspace access raises PERMISSION_DENIED.
    """

    def __init__(self):
        self._store: Dict[str, List[DesignerFeedback]] = {}   # workspace → list
        self._preference_models: Dict[str, DesignerPreferenceModel] = {}

    def record(self, feedback: DesignerFeedback):
        ws = feedback.workspace
        self._store.setdefault(ws, []).append(feedback)

        # Update preference model
        if ws not in self._preference_models:
            self._preference_models[ws] = DesignerPreferenceModel(ws)
        self._preference_models[ws].update(feedback)

    def get_for_workspace(self, workspace: str) -> List[DesignerFeedback]:
        return list(self._store.get(workspace, []))

    def get_preference_model(self, workspace: str) -> DesignerPreferenceModel:
        if workspace not in self._preference_models:
            self._preference_models[workspace] = DesignerPreferenceModel(workspace)
        return self._preference_models[workspace]

    def get_for_workspace_cross_check(self, workspace: str, requesting_workspace: str) -> List[DesignerFeedback]:
        """Cross-workspace access is ALWAYS denied."""
        if workspace != requesting_workspace:
            raise PermissionError(
                f"PERMISSION_DENIED: Workspace '{requesting_workspace}' cannot access "
                f"feedback from workspace '{workspace}'."
            )
        return self.get_for_workspace(workspace)
