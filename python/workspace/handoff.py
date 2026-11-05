"""
Production Handoff Package & Immutable Verification.
Generates ProductionHandoffPackage combining approved garment revision,
graded patterns, markers, BOM, Tech Pack, and SHA256 manifest hash.
"""
from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Optional, Any
import hashlib
import json
import time


@dataclass
class ProductionHandoffPackage:
    handoff_id: str
    garment_id: str
    approved_revision_id: str
    approver: str
    timestamp: float = field(default_factory=time.time)
    artifact_references: Dict[str, str] = field(default_factory=dict)
    package_hash: str = ""

    def __post_init__(self):
        if not self.package_hash:
            self.package_hash = self.compute_package_hash()

    def compute_package_hash(self) -> str:
        payload = {
            "handoff_id": self.handoff_id,
            "garment_id": self.garment_id,
            "approved_revision_id": self.approved_revision_id,
            "approver": self.approver,
            "artifacts": self.artifact_references
        }
        encoded = json.dumps(payload, sort_keys=True).encode("utf-8")
        return hashlib.sha256(encoded).hexdigest()

    def verify_integrity(self) -> bool:
        return self.package_hash == self.compute_package_hash()
