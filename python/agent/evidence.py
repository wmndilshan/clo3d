"""Evidence records used by the canonical LangGraph agent and copilot tools."""

from dataclasses import dataclass, field
from typing import Any, List, Optional, Tuple
import time


@dataclass
class EvidenceRecord:
    evidence_id: str
    source: str
    evidence_type: str
    claim: str
    value: Any
    confidence: float = 1.0
    revision_id: str = "R01"
    timestamp: float = field(default_factory=time.time)


class EvidenceEngine:
    def __init__(self) -> None:
        self.records: List[EvidenceRecord] = []

    def add_evidence(self, record: EvidenceRecord) -> None:
        self.records.append(record)

    def get_evidence_for_claim(self, claim_text: str) -> Optional[EvidenceRecord]:
        for record in self.records:
            if claim_text.lower() in record.claim.lower():
                return record
        return None

    def validate_claim(self, claim_text: str) -> Tuple[str, Optional[EvidenceRecord]]:
        evidence = self.get_evidence_for_claim(claim_text)
        if evidence is None:
            return "INSUFFICIENT_EVIDENCE", None
        return "VALIDATED", evidence
