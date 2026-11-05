"""
Sync Provider Abstraction, Local Sync, and Schema Migrations.
Provides ISyncProvider interface, LocalSyncProvider for offline operation queues,
and SchemaMigrationRegistry.
"""
from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Optional, Any
import time


@dataclass
class SyncOperation:
    operation_id: str
    asset_id: str
    revision_id: str
    action: str
    timestamp: float = field(default_factory=time.time)
    payload: Dict[str, Any] = field(default_factory=dict)


class ISyncProvider:
    def sync(self) -> Dict[str, Any]:
        raise NotImplementedError()


class LocalSyncProvider(ISyncProvider):
    def __init__(self):
        self.operation_queue: List[SyncOperation] = []
        self.sync_state: str = "SYNCED" # SYNCED, PENDING_UPLOAD, PENDING_DOWNLOAD, CONFLICT, OFFLINE

    def queue_operation(self, op: SyncOperation) -> None:
        self.operation_queue.append(op)
        self.sync_state = "PENDING_UPLOAD"

    def sync(self) -> Dict[str, Any]:
        processed_count = len(self.operation_queue)
        self.operation_queue.clear()
        self.sync_state = "SYNCED"
        return {
            "status": "SUCCESS",
            "operations_processed": processed_count,
            "sync_state": self.sync_state
        }


class SchemaMigrationRegistry:
    @staticmethod
    def migrate_schema(data: Dict[str, Any], current_version: int, target_version: int) -> Dict[str, Any]:
        data["schema_version"] = target_version
        return data
