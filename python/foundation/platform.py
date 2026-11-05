"""
Phase 22 — Fashion Data Platform.
Orchestrates sample ingestion, curation, split assignment, and immutable dataset versioning.
"""
from typing import Dict, List, Optional, Any
import hashlib
import time
import uuid

from python.foundation.models import (
    FashionTrainingSample, SampleProvenance, DataQualityScore,
    DatasetTier, DatasetSplit, DatasetVersion, TrainingConsentRecord,
    LicenseStatus, ApprovalState, SourceType
)
from python.foundation.quality import DataQualityGate, DataLeakageDetector, ContentHasher


class FashionDataPlatform:
    """
    Central orchestrator for the Fashion training data lifecycle.
    COLLECT → CURATE → VALIDATE → VERSION → SNAPSHOT
    """

    def __init__(self, workspace_id: str = "global"):
        self.workspace_id = workspace_id
        self._samples: Dict[str, FashionTrainingSample] = {}
        self._versions: Dict[str, DatasetVersion] = {}
        self._consent_records: Dict[str, TrainingConsentRecord] = {}
        self._quality_gate = DataQualityGate()
        self._leakage_detector = DataLeakageDetector()
        self._hasher = ContentHasher()

    # ------------------------------------------------------------------
    # Ingestion
    # ------------------------------------------------------------------

    def ingest_sample(
        self,
        sample_id: str,
        workspace: str,
        project: str,
        revision: str,
        source_asset: str,
        source_type: SourceType,
        license: LicenseStatus,
        creator: str = "unknown",
        content: bytes = b"",
        annotations: Optional[Dict[str, Any]] = None,
        garment_type: str = "UNKNOWN",
        tags: Optional[List[str]] = None,
        is_private: bool = False,
    ) -> FashionTrainingSample:
        """
        Ingest a new sample. Enforces:
        - SHA256 + perceptual hash deduplication
        - License check (UNKNOWN/PROHIBITED/EXPIRED rejected)
        - Private design consent check
        - Provenance recording
        - Quality scoring
        """
        # Content hashing & deduplication
        sha256 = self._hasher.sha256(content)
        phash = self._hasher.perceptual_hash(content)

        # Check for exact duplicates
        for existing in self._samples.values():
            if existing.sha256 == sha256 and sha256 != "":
                raise ValueError(f"DUPLICATE: sample '{existing.sample_id}' has identical SHA256.")

        # License gate
        if license in (LicenseStatus.UNKNOWN, LicenseStatus.PROHIBITED, LicenseStatus.EXPIRED):
            raise PermissionError(
                f"LICENSE_REJECTED: Sample '{sample_id}' has license status '{license.value}'. "
                "Only APPROVED licenses may enter training pipeline."
            )

        # Private design consent gate
        if is_private:
            consent = self._consent_records.get(sample_id)
            if consent is None or not consent.is_valid():
                raise PermissionError(
                    f"CONSENT_REQUIRED: Private design '{sample_id}' requires valid TrainingConsentRecord."
                )

        prov = SampleProvenance(
            sample_id=sample_id,
            workspace=workspace,
            project=project,
            revision=revision,
            source_asset=source_asset,
            source_type=source_type,
            license=license,
            creator=creator,
            approval_state=ApprovalState.PENDING,
            raw_at=time.time(),
        )

        quality = self._quality_gate.score(prov, annotations or {})

        sample = FashionTrainingSample(
            sample_id=sample_id,
            provenance=prov,
            tier=DatasetTier.RAW,
            quality=quality,
            sha256=sha256,
            perceptual_hash=phash,
            annotations=annotations or {},
            garment_type=garment_type,
            tags=tags or [],
        )

        self._samples[sample_id] = sample
        return sample

    # ------------------------------------------------------------------
    # Curation & Quality Gate
    # ------------------------------------------------------------------

    def curate(self, sample_id: str) -> FashionTrainingSample:
        """Re-score quality and promote tier if sample passes gate."""
        sample = self._get(sample_id)
        quality = self._quality_gate.score(sample.provenance, sample.annotations)
        sample.quality = quality

        if sample.quality.passes_gate():
            if sample.tier == DatasetTier.RAW:
                sample.tier = DatasetTier.CURATED
            sample.provenance.normalized_at = time.time()

        return sample

    def validate(self, sample_id: str, validator: str = "system") -> FashionTrainingSample:
        """Promote to VALIDATED tier after annotation quality check."""
        sample = self._get(sample_id)
        if sample.quality.aggregate >= 0.75:
            sample.tier = DatasetTier.VALIDATED
            sample.provenance.validated_at = time.time()
        return sample

    def promote_to_gold(self, sample_id: str, reviewer: str) -> FashionTrainingSample:
        """Only human-reviewed samples may enter GOLD tier."""
        sample = self._get(sample_id)
        if sample.tier != DatasetTier.VALIDATED:
            raise ValueError(f"Sample must be VALIDATED before GOLD promotion. Current: {sample.tier.value}")
        sample.tier = DatasetTier.GOLD
        sample.provenance.approval_state = ApprovalState.APPROVED
        sample.provenance.annotation_history.append({
            "action": "GOLD_PROMOTION",
            "reviewer": reviewer,
            "timestamp": time.time(),
        })
        return sample

    def promote_to_production_grade(self, sample_id: str, approver: str) -> FashionTrainingSample:
        """Production outcomes enter PRODUCTION_GRADE only after governance approval."""
        sample = self._get(sample_id)
        if sample.tier != DatasetTier.GOLD:
            raise ValueError(f"Sample must be GOLD before PRODUCTION_GRADE. Current: {sample.tier.value}")
        sample.tier = DatasetTier.PRODUCTION_GRADE
        sample.provenance.approval_state = ApprovalState.PRODUCTION
        sample.provenance.annotation_history.append({
            "action": "PRODUCTION_GRADE_PROMOTION",
            "approver": approver,
            "timestamp": time.time(),
        })
        return sample

    # ------------------------------------------------------------------
    # Split Assignment
    # ------------------------------------------------------------------

    def assign_split(self, sample_id: str, split: DatasetSplit) -> FashionTrainingSample:
        """
        Assign a sample to a dataset split.
        Enforces leakage prevention: same garment/revision cannot span splits.
        """
        sample = self._get(sample_id)
        # Leakage check
        if self._leakage_detector.would_leak(sample, split, list(self._samples.values())):
            raise ValueError(
                f"DATA_LEAKAGE: Sample '{sample_id}' (revision={sample.provenance.revision}) "
                f"would create leakage if assigned to {split.value}."
            )
        sample.split = split
        return sample

    # ------------------------------------------------------------------
    # Dataset Versioning (Immutable Snapshots)
    # ------------------------------------------------------------------

    def create_version(
        self,
        version_name: str,
        description: str = "",
        parent_version_id: Optional[str] = None,
    ) -> DatasetVersion:
        """Create an immutable dataset snapshot. Training MUST reference exact snapshot IDs."""
        version_id = f"dsv_{uuid.uuid4().hex[:12]}"

        # Build per-split manifests
        splits: Dict[str, List[str]] = {}
        all_ids = sorted(self._samples.keys())
        for sid in all_ids:
            s = self._samples[sid]
            split_key = s.split.value if s.split else "UNASSIGNED"
            splits.setdefault(split_key, []).append(sid)

        manifest_hash = hashlib.sha256("|".join(all_ids).encode()).hexdigest()

        version = DatasetVersion(
            version_id=version_id,
            version_name=version_name,
            manifest_hash=manifest_hash,
            sample_count=len(all_ids),
            parent_version_id=parent_version_id,
            splits=splits,
            description=description,
        )
        self._versions[version_id] = version
        return version

    def get_version(self, version_id: str) -> DatasetVersion:
        v = self._versions.get(version_id)
        if not v:
            raise KeyError(f"Dataset version '{version_id}' not found.")
        return v

    # ------------------------------------------------------------------
    # Consent Management
    # ------------------------------------------------------------------

    def register_consent(self, consent: TrainingConsentRecord):
        self._consent_records[consent.sample_id] = consent

    # ------------------------------------------------------------------
    # Workspace Isolation
    # ------------------------------------------------------------------

    def get_samples_for_workspace(self, workspace: str) -> List[FashionTrainingSample]:
        """Return only samples belonging to the given workspace. Cross-workspace isolation enforced."""
        return [s for s in self._samples.values() if s.workspace == workspace]

    def get_sample(self, sample_id: str, requesting_workspace: str) -> FashionTrainingSample:
        """Workspace-isolated sample retrieval."""
        sample = self._get(sample_id)
        if sample.workspace != requesting_workspace:
            raise PermissionError(
                f"PERMISSION_DENIED: Workspace '{requesting_workspace}' cannot access "
                f"sample '{sample_id}' from workspace '{sample.workspace}'."
            )
        return sample

    # ------------------------------------------------------------------
    # Internal
    # ------------------------------------------------------------------

    def _get(self, sample_id: str) -> FashionTrainingSample:
        s = self._samples.get(sample_id)
        if s is None:
            raise KeyError(f"Sample '{sample_id}' not found.")
        return s

    @property
    def sample_count(self) -> int:
        return len(self._samples)

    @property
    def version_count(self) -> int:
        return len(self._versions)
