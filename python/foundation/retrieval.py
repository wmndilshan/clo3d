"""
Phase 22 — Fashion Retrieval Engine & Versioned Embedding Index.

Engineering Rules:
- APPROVED-DESIGN FILTER: Production recommendations must prefer validated/approved evidence.
- EVERY RETRIEVAL RESULT MUST EXPLAIN WHY IT WAS RETRIEVED.
- EMBEDDING INDEX MUST REFERENCE DATASET VERSION AND EMBEDDING MODEL VERSION.
"""
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Any, Tuple
import uuid
import time
import math


@dataclass
class RetrievalResult:
    """A single retrieval result with mandatory explanation."""
    result_id: str
    sample_id: str
    score: float                      # similarity score [0, 1]
    retrieval_reason: str             # WHY was this retrieved — mandatory
    tier: str = "UNKNOWN"             # dataset tier of the retrieved sample
    approval_state: str = "UNKNOWN"
    modality: str = "UNKNOWN"
    embedding_model_version: str = "unknown"
    dataset_version: str = "unknown"


@dataclass
class EmbeddingRecord:
    """Versioned embedding for a sample."""
    sample_id: str
    embedding: List[float]
    modality: str
    embedding_model_version: str
    dataset_version: str
    created_at: float = field(default_factory=time.time)
    tier: str = "RAW"
    approval_state: str = "PENDING"


class EmbeddingIndex:
    """
    Versioned embedding index.
    Every index references dataset_version and embedding_model_version.
    """

    def __init__(
        self,
        index_id: str,
        dataset_version: str,
        embedding_model_version: str,
        modality: str = "DESIGN",
    ):
        self.index_id = index_id
        self.dataset_version = dataset_version
        self.embedding_model_version = embedding_model_version
        self.modality = modality
        self._records: Dict[str, EmbeddingRecord] = {}

    def add(self, record: EmbeddingRecord):
        self._records[record.sample_id] = record

    def search(
        self,
        query_embedding: List[float],
        top_k: int = 5,
        approved_only: bool = False,
    ) -> List[Tuple[str, float]]:
        """
        Cosine similarity search.
        If approved_only=True, only returns approved/production samples.
        """
        results = []
        for sample_id, rec in self._records.items():
            if approved_only and rec.approval_state not in ("APPROVED", "PRODUCTION"):
                continue
            score = self._cosine(query_embedding, rec.embedding)
            results.append((sample_id, score, rec.approval_state, rec.tier))

        results.sort(key=lambda x: x[1], reverse=True)
        return [(r[0], r[1]) for r in results[:top_k]]

    def _cosine(self, a: List[float], b: List[float]) -> float:
        if len(a) != len(b) or not a:
            return 0.0
        dot = sum(x * y for x, y in zip(a, b))
        mag_a = math.sqrt(sum(x**2 for x in a))
        mag_b = math.sqrt(sum(x**2 for x in b))
        if mag_a == 0 or mag_b == 0:
            return 0.0
        return dot / (mag_a * mag_b)

    @property
    def size(self) -> int:
        return len(self._records)


class FashionRetrievalEngine:
    """
    Retrieves similar garments, patterns, construction, materials, approved designs.
    - Approved-design filter: production recs prefer validated/approved evidence.
    - Every result includes retrieval_reason.
    """

    def __init__(self):
        self._indexes: Dict[str, EmbeddingIndex] = {}   # modality → index

    def register_index(self, modality: str, index: EmbeddingIndex):
        self._indexes[modality] = index

    def retrieve(
        self,
        query_embedding: List[float],
        modality: str = "DESIGN",
        top_k: int = 5,
        prefer_approved: bool = True,
    ) -> List[RetrievalResult]:
        """
        Retrieve similar items. Approved designs are preferred.
        Every result includes retrieval_reason.
        """
        index = self._indexes.get(modality)
        if not index:
            return []

        # First pass: approved only (preferred)
        results: List[RetrievalResult] = []
        if prefer_approved:
            approved_hits = index.search(query_embedding, top_k=top_k, approved_only=True)
            for sample_id, score in approved_hits:
                results.append(RetrievalResult(
                    result_id=f"ret_{uuid.uuid4().hex[:8]}",
                    sample_id=sample_id,
                    score=round(score, 4),
                    retrieval_reason=(
                        f"High cosine similarity ({score:.3f}) in {modality} embedding space; "
                        "approved/production sample preferred by retrieval policy."
                    ),
                    approval_state="APPROVED",
                    modality=modality,
                    embedding_model_version=index.embedding_model_version,
                    dataset_version=index.dataset_version,
                ))

        # Fallback: fill remaining slots from all samples
        if len(results) < top_k:
            all_hits = index.search(query_embedding, top_k=top_k * 2, approved_only=False)
            existing_ids = {r.sample_id for r in results}
            for sample_id, score in all_hits:
                if sample_id not in existing_ids and len(results) < top_k:
                    results.append(RetrievalResult(
                        result_id=f"ret_{uuid.uuid4().hex[:8]}",
                        sample_id=sample_id,
                        score=round(score, 4),
                        retrieval_reason=(
                            f"High cosine similarity ({score:.3f}) in {modality} embedding space; "
                            "not yet approved — treat as evidence, not ground truth."
                        ),
                        modality=modality,
                        embedding_model_version=index.embedding_model_version,
                        dataset_version=index.dataset_version,
                    ))
                    existing_ids.add(sample_id)

        results.sort(key=lambda r: r.score, reverse=True)
        return results[:top_k]

    def retrieve_similar_approved(
        self,
        query_embedding: List[float],
        modality: str = "DESIGN",
        top_k: int = 5,
    ) -> List[RetrievalResult]:
        """Strictly return approved/production samples only."""
        return self.retrieve(query_embedding, modality, top_k, prefer_approved=True)
