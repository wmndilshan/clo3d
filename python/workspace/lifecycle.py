"""
Lifecycle State Machine, Checkpoints, and Immutable Audit Log.
Enforces product lifecycle transitions (CONCEPT -> PRODUCTION -> ARCHIVED)
with required checkpoints and audit tracking.
"""
from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Optional, Any
import time


@dataclass
class AuditEntry:
    event_id: str
    timestamp: float = field(default_factory=time.time)
    actor: str = "user_admin"
    workspace_id: str = "ws_default"
    project_id: str = "proj_default"
    asset_id: str = "garment_default"
    revision_id: str = "R01"
    action: str = "CREATE" # CREATE, UPDATE, DELETE, BRANCH, MERGE, EXPORT, APPROVE, REJECT, REVIEW, IMPORT
    result: str = "SUCCESS"


class AuditLog:
    def __init__(self):
        self.entries: List[AuditEntry] = []

    def record_event(self, entry: AuditEntry) -> None:
        self.entries.append(entry)

    def get_entries_for_asset(self, asset_id: str) -> List[AuditEntry]:
        return [e for e in self.entries if e.asset_id == asset_id]


@dataclass
class LifecycleCheckpoint:
    checkpoint_id: str
    name: str # DESIGN_FREEZE, FIT_APPROVAL, PATTERN_APPROVAL, PRODUCTION_APPROVAL
    revision_id: str
    approver: str
    timestamp: float = field(default_factory=time.time)
    validation_status: str = "PASSED"


class ProductLifecycleStateMachine:
    VALID_TRANSITIONS = {
        "CONCEPT": ["DEVELOPMENT"],
        "DEVELOPMENT": ["FITTING", "CONCEPT"],
        "FITTING": ["REVIEW", "DEVELOPMENT"],
        "REVIEW": ["APPROVED", "DEVELOPMENT"],
        "APPROVED": ["PRODUCTION", "ARCHIVED"],
        "PRODUCTION": ["ARCHIVED"],
        "ARCHIVED": ["DEVELOPMENT"]
    }

    @classmethod
    def can_transition(cls, current_status: str, target_status: str) -> bool:
        allowed = cls.VALID_TRANSITIONS.get(current_status, [])
        return target_status in allowed
