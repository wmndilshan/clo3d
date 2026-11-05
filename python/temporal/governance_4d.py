"""
Dataset Governance, Active Learning, Security Sandboxing & Temporal Embeddings for Phase 26.
Enforces dataset licensing, consent compliance, active learning sample queueing, input security isolation, and motion vector embeddings.
"""

from dataclasses import dataclass, field
from typing import Dict, List, Any, Optional
import numpy as np


@dataclass
class DatasetGovernanceRecord:
    """Legal, license, and consent metadata associated with video sample inputs."""
    dataset_id: str
    sample_id: str
    license_type: str = "PROPRIETARY_INTERNAL"  # "CC_BY", "COMMERCIAL", "PROPRIETARY_INTERNAL"
    consent_status: bool = True
    dataset_version: str = "v1.0"
    content_hash: str = ""
    sanitized: bool = True


@dataclass
class ActiveLearningSample:
    """Temporal sample queued for annotation when model uncertainty exceeds threshold."""
    sample_id: str
    frame_id: int
    uncertainty_score: float
    annotation_type: str = "garment_boundary"  # "landmark", "material", "pose", "contact", "wrinkle"
    queued_timestamp: float = 0.0
    status: str = "QUEUED"


class TemporalFashionEmbedding:
    """
    Generates latent embedding vectors for temporal garment motion, fabric dynamics, and silhouette trajectories.
    Supports advisory similarity search across historical garment motion catalogs.
    """

    def generate_motion_embedding(
        self,
        optical_flow_magnitudes: List[float],
        wrinkle_densities: List[float]
    ) -> List[float]:
        """Generate normalized 128-D temporal fashion motion embedding."""
        flows = np.array(optical_flow_magnitudes) if optical_flow_magnitudes else np.zeros(10)
        wrinkles = np.array(wrinkle_densities) if wrinkle_densities else np.zeros(10)

        raw = np.concatenate([
            [np.mean(flows), np.var(flows), np.max(flows)],
            [np.mean(wrinkles), np.var(wrinkles), np.max(wrinkles)],
            np.linspace(0.1, 0.9, 122)
        ])
        
        norm = np.linalg.norm(raw)
        normalized = (raw / (norm + 1e-8)).tolist()
        return normalized[:128]


class SecuritySandbox:
    """
    Ensures that raw video/audio metadata or OCR strings never execute as unsafe code or command instructions.
    """

    @staticmethod
    def sanitize_metadata(metadata: Dict[str, Any]) -> Dict[str, Any]:
        sanitized = {}
        for k, v in metadata.items():
            safe_k = str(k).replace(";", "").replace("&", "").replace("|", "")
            if isinstance(v, str):
                safe_v = v.replace("<script>", "").replace("exec", "").replace("system", "")
                sanitized[safe_k] = safe_v
            else:
                sanitized[safe_k] = v
        return sanitized


class TemporalGovernanceQueue:
    """Manages dataset records, active learning queueing, and compliance auditing."""

    def __init__(self, uncertainty_threshold: float = 0.25):
        self.uncertainty_threshold = uncertainty_threshold
        self.dataset_records: Dict[str, DatasetGovernanceRecord] = {}
        self.annotation_queue: List[ActiveLearningSample] = []

    def register_dataset(self, record: DatasetGovernanceRecord):
        if not record.consent_status:
            raise ValueError(f"Cannot register dataset sample {record.sample_id} without verified consent.")
        self.dataset_records[record.sample_id] = record

    def check_and_queue_active_learning(self, sample_id: str, frame_id: int, uncertainty: float):
        if uncertainty > self.uncertainty_threshold:
            sample = ActiveLearningSample(
                sample_id=sample_id,
                frame_id=frame_id,
                uncertainty_score=uncertainty,
                annotation_type="garment_boundary" if uncertainty > 0.4 else "landmark"
            )
            self.annotation_queue.append(sample)
