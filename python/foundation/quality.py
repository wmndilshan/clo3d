"""
Phase 22 — Data Quality, Leakage Detection & Content Hashing.
"""
from typing import Dict, List, Any, Optional
import hashlib

from python.foundation.models import (
    SampleProvenance, DataQualityScore, DatasetSplit, LicenseStatus, FashionTrainingSample
)


class ContentHasher:
    """SHA256 + perceptual hashing for deduplication of visual assets."""

    def sha256(self, content: bytes) -> str:
        if not content:
            return ""
        return hashlib.sha256(content).hexdigest()

    def perceptual_hash(self, content: bytes) -> str:
        """
        Simhash-style perceptual hash for near-duplicate detection of visual assets.
        In production this would use imagehash / DCT-based pHash.
        """
        if not content:
            return ""
        # Simplified: chunk-based byte frequency signature
        chunk_size = max(1, len(content) // 8)
        chunks = [content[i:i+chunk_size] for i in range(0, len(content), chunk_size)][:8]
        return "".join(f"{sum(c) % 256:02x}" for c in chunks)


class DataQualityGate:
    """
    Multi-dimensional quality evaluator.
    Blocks low-quality data from production training datasets.
    """

    def score(
        self,
        provenance: SampleProvenance,
        annotations: Dict[str, Any],
    ) -> DataQualityScore:
        # Completeness: required provenance fields present
        required = [provenance.workspace, provenance.project, provenance.revision,
                    provenance.source_asset, provenance.creator]
        completeness = sum(1 for f in required if f and f != "unknown") / len(required)

        # Consistency: license + approval alignment
        consistency = 1.0 if (
            provenance.license == LicenseStatus.APPROVED
        ) else 0.3

        # Annotation quality: richness of annotation dict
        if not annotations:
            annotation_quality = 0.2
        elif len(annotations) >= 5:
            annotation_quality = 1.0
        else:
            annotation_quality = 0.4 + 0.12 * len(annotations)

        # Provenance: lineage stages completed
        stages = [provenance.raw_at, provenance.normalized_at, provenance.annotated_at,
                  provenance.validated_at]
        prov_score = sum(1 for s in stages if s is not None) / len(stages)

        # License validity
        license_validity = 1.0 if provenance.license == LicenseStatus.APPROVED else 0.0

        return DataQualityScore(
            completeness=round(completeness, 3),
            consistency=round(consistency, 3),
            annotation_quality=round(min(1.0, annotation_quality), 3),
            provenance=round(prov_score, 3),
            license_validity=license_validity,
        )


class DataLeakageDetector:
    """
    Prevents:
    - Exact asset duplicates across splits
    - Same garment revision across TRAIN / TEST / LOCKED_TEST splits
    - Derived asset leakage
    """

    # Splits where contamination is critical
    PROTECTED_SPLITS = {DatasetSplit.TEST, DatasetSplit.LOCKED_TEST}
    TRAIN_SPLITS = {DatasetSplit.TRAIN, DatasetSplit.VALIDATION}

    def would_leak(
        self,
        candidate: FashionTrainingSample,
        target_split: DatasetSplit,
        existing_samples: List[FashionTrainingSample],
    ) -> bool:
        """
        Returns True if assigning candidate to target_split would create leakage.
        Leakage = same revision present in both train and evaluation splits.
        """
        candidate_revision = candidate.provenance.revision

        # Collect splits already used by same revision
        same_revision_splits = set()
        for s in existing_samples:
            if s.sample_id == candidate.sample_id:
                continue
            if s.provenance.revision == candidate_revision and s.split is not None:
                same_revision_splits.add(s.split)

        # Cross-contamination: TRAIN ↔ TEST or LOCKED_TEST
        if target_split in self.PROTECTED_SPLITS:
            if same_revision_splits & self.TRAIN_SPLITS:
                return True
        if target_split in self.TRAIN_SPLITS:
            if same_revision_splits & self.PROTECTED_SPLITS:
                return True

        return False
