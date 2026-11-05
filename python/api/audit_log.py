"""
Append-only audit log for mutating API operations (Phase 27 Wave 3,
P2-14). Every mutating request through /api/v1/agent/request (successful
or rejected) gets one real AuditRecord — not fabricated, not sampled.

Immutability: AuditLog exposes only `append()` and read-only query
methods. There is intentionally no `update`/`delete`/`clear` method on the
public interface, so callers cannot rewrite history through the normal
API surface (a real production deployment would back this with an
append-only store; this in-memory version enforces the same contract at
the Python-API level).
"""
import time
import uuid
from dataclasses import dataclass, field
from typing import List, Optional
from threading import Lock


@dataclass(frozen=True)
class AuditRecord:
    audit_id: str
    timestamp: float
    request_id: str
    user_id: str
    workspace_id: str
    operation: str
    resource: str
    old_revision: Optional[int]
    new_revision: Optional[int]
    result: str  # "SUCCESS" | "REJECTED" | "ERROR"
    failure_reason: Optional[str] = None


class AuditLog:
    def __init__(self):
        self._records: List[AuditRecord] = []
        self._lock = Lock()

    def append(self, *, request_id: str, user_id: str, workspace_id: str,
               operation: str, resource: str, old_revision: Optional[int],
               new_revision: Optional[int], result: str,
               failure_reason: Optional[str] = None) -> AuditRecord:
        record = AuditRecord(
            audit_id=f"audit_{uuid.uuid4().hex[:12]}",
            timestamp=time.time(),
            request_id=request_id,
            user_id=user_id,
            workspace_id=workspace_id,
            operation=operation,
            resource=resource,
            old_revision=old_revision,
            new_revision=new_revision,
            result=result,
            failure_reason=failure_reason,
        )
        with self._lock:
            self._records.append(record)
        return record

    def all(self) -> List[AuditRecord]:
        with self._lock:
            return list(self._records)

    def for_workspace(self, workspace_id: str) -> List[AuditRecord]:
        with self._lock:
            return [r for r in self._records if r.workspace_id == workspace_id]

    def for_request(self, request_id: str) -> List[AuditRecord]:
        with self._lock:
            return [r for r in self._records if r.request_id == request_id]


global_audit_log = AuditLog()
