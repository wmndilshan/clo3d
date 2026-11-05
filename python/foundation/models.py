"""
Phase 22 — Foundation Data Models.
Defines the core data contracts for the Fashion Foundation Model & Continuous Learning Platform.

Engineering Rules:
- DATA IS NOT AUTOMATICALLY TRUTH.
- MODEL PREDICTIONS ARE NOT MEASUREMENTS.
- APPROVED PRODUCTION DATA IS IMMUTABLE.
- DATASET VERSIONS ARE IMMUTABLE.
- MODEL VERSIONS ARE IMMUTABLE.
"""
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Any
from enum import Enum
import hashlib
import time
import uuid


# ---------------------------------------------------------------------------
# Enumerations
# ---------------------------------------------------------------------------

class LicenseStatus(Enum):
    APPROVED = "APPROVED"
    UNKNOWN = "UNKNOWN"
    PROHIBITED = "PROHIBITED"
    EXPIRED = "EXPIRED"


class ApprovalState(Enum):
    PENDING = "PENDING"
    APPROVED = "APPROVED"
    REJECTED = "REJECTED"
    PRODUCTION = "PRODUCTION"


class DatasetTier(Enum):
    RAW = "RAW"
    CURATED = "CURATED"
    VALIDATED = "VALIDATED"
    GOLD = "GOLD"
    PRODUCTION_GRADE = "PRODUCTION_GRADE"


class DatasetSplit(Enum):
    TRAIN = "TRAIN"
    VALIDATION = "VALIDATION"
    TEST = "TEST"
    LOCKED_TEST = "LOCKED_TEST"
    PRODUCTION_OBSERVATION = "PRODUCTION_OBSERVATION"


class SourceType(Enum):
    IMAGE = "IMAGE"
    SKETCH = "SKETCH"
    TEXT = "TEXT"
    PATTERN = "PATTERN"
    THREE_D = "3D"
    AVATAR = "AVATAR"
    MATERIAL = "MATERIAL"
    SIMULATION = "SIMULATION"
    RENDER = "RENDER"
    COLLECTION = "COLLECTION"
    PRODUCTION = "PRODUCTION"


class ModelDeploymentState(Enum):
    EXPERIMENTAL = "EXPERIMENTAL"
    VALIDATED = "VALIDATED"
    SHADOW = "SHADOW"
    PRODUCTION = "PRODUCTION"
    DEPRECATED = "DEPRECATED"


class RevalidationState(Enum):
    OK = "OK"
    REVALIDATION_REQUIRED = "REVALIDATION_REQUIRED"


# ---------------------------------------------------------------------------
# Data Quality
# ---------------------------------------------------------------------------

@dataclass
class DataQualityScore:
    """Multi-dimensional quality evaluation for a training sample."""
    completeness: float = 0.0        # 0.0–1.0: required fields present
    consistency: float = 0.0         # 0.0–1.0: cross-modal consistency
    annotation_quality: float = 0.0  # 0.0–1.0: annotation richness & accuracy
    provenance: float = 0.0          # 0.0–1.0: lineage traceability
    license_validity: float = 0.0    # 0.0 or 1.0: license approved

    @property
    def aggregate(self) -> float:
        return (self.completeness + self.consistency + self.annotation_quality +
                self.provenance + self.license_validity) / 5.0

    def passes_gate(self, min_aggregate: float = 0.6) -> bool:
        return self.aggregate >= min_aggregate and self.license_validity == 1.0


# ---------------------------------------------------------------------------
# Sample Provenance & Lineage
# ---------------------------------------------------------------------------

@dataclass
class SampleProvenance:
    """Full lineage chain from raw ingestion to training use."""
    sample_id: str
    workspace: str
    project: str
    revision: str
    source_asset: str
    source_type: SourceType
    license: LicenseStatus
    timestamp: float = field(default_factory=time.time)
    creator: str = "unknown"
    approval_state: ApprovalState = ApprovalState.PENDING
    # Lineage stages: records timestamp of each stage transition
    raw_at: Optional[float] = None
    normalized_at: Optional[float] = None
    annotated_at: Optional[float] = None
    validated_at: Optional[float] = None
    training_at: Optional[float] = None
    evaluation_at: Optional[float] = None
    # Annotator audit trail
    annotation_history: List[Dict[str, Any]] = field(default_factory=list)


# ---------------------------------------------------------------------------
# Training Sample
# ---------------------------------------------------------------------------

@dataclass
class FashionTrainingSample:
    """Unified cross-modal training record. Every sample carries full provenance."""
    sample_id: str
    provenance: SampleProvenance
    tier: DatasetTier = DatasetTier.RAW
    split: Optional[DatasetSplit] = None
    quality: DataQualityScore = field(default_factory=DataQualityScore)
    # Multimodal payload keys — actual data stored externally by reference
    modality_refs: Dict[str, str] = field(default_factory=dict)
    # Content hashes for deduplication
    sha256: str = ""
    perceptual_hash: str = ""
    # Annotation data
    annotations: Dict[str, Any] = field(default_factory=dict)
    # Training metadata
    garment_type: str = "UNKNOWN"
    tags: List[str] = field(default_factory=list)

    @property
    def workspace(self) -> str:
        return self.provenance.workspace

    @property
    def license(self) -> LicenseStatus:
        return self.provenance.license


# ---------------------------------------------------------------------------
# Consent
# ---------------------------------------------------------------------------

@dataclass
class TrainingConsentRecord:
    """Explicit consent record required before private design enters training."""
    consent_id: str
    sample_id: str
    workspace: str
    granted_by: str
    granted_at: float = field(default_factory=time.time)
    expires_at: Optional[float] = None
    scope: str = "TRAINING"  # TRAINING, EVALUATION, BOTH
    revoked: bool = False

    def is_valid(self) -> bool:
        if self.revoked:
            return False
        if self.expires_at and time.time() > self.expires_at:
            return False
        return True


# ---------------------------------------------------------------------------
# Dataset Version (Immutable Snapshot)
# ---------------------------------------------------------------------------

@dataclass
class DatasetVersion:
    """Immutable dataset snapshot. Training MUST reference exact snapshot IDs."""
    version_id: str
    version_name: str
    manifest_hash: str           # SHA256 of sorted sample_id list
    sample_count: int
    creation_time: float = field(default_factory=time.time)
    parent_version_id: Optional[str] = None
    splits: Dict[str, List[str]] = field(default_factory=dict)   # split → [sample_ids]
    description: str = ""
    locked: bool = True          # Immutable once created


# ---------------------------------------------------------------------------
# Multimodal Example
# ---------------------------------------------------------------------------

@dataclass
class FashionMultimodalExample:
    """Represents relationships between modalities for a single garment design."""
    example_id: str
    sample_id: str
    # References to data by modality
    image_ref: Optional[str] = None
    text_description: Optional[str] = None
    pattern_params: Optional[Dict[str, float]] = None
    construction_graph_ref: Optional[str] = None
    mesh_3d_ref: Optional[str] = None
    material_params: Optional[Dict[str, Any]] = None
    fit_diagnostics: Optional[Dict[str, Any]] = None
    # Pair types present in this example
    pair_types: List[str] = field(default_factory=list)


# ---------------------------------------------------------------------------
# Dataset Impact Report
# ---------------------------------------------------------------------------

@dataclass
class DatasetImpactReport:
    """Impact assessment when a sample or dataset is removed/revoked."""
    report_id: str
    trigger: str           # sample_id or dataset_version_id that was removed
    affected_dataset_versions: List[str] = field(default_factory=list)
    affected_model_versions: List[str] = field(default_factory=list)
    models_requiring_revalidation: List[str] = field(default_factory=list)
    generated_at: float = field(default_factory=time.time)
    summary: str = ""
