"""
Phase 26 Real-World 4D Garment Digital Twin & Temporal Inverse Design Package API.
"""

from python.temporal.model import (
    TemporalLandmarkTrack, TemporalBodyObservation, TemporalGarmentObservation,
    FrameObservation, TemporalSequence
)
from python.temporal.hashing import (
    compute_content_hash, compute_perceptual_hash, compute_sequence_hash, TemporalFrameHasher
)
from python.temporal.ingestion import VideoIngestionPipeline
from python.temporal.tracker import TemporalLandmarkTracker
from python.temporal.segmentation import TemporalSegmentationConsistency, TemporalMaskConsistencyObjective
from python.temporal.motion_estimation import (
    CameraMotionEstimator, BodyMotionEstimator, GarmentMotionEstimator, TemporalDecouplingEngine
)
from python.temporal.digital_twin_4d import TemporalState, Garment4DState, TemporalDigitalTwinState
from python.temporal.xpbd_temporal import WrinkleField, TemporalXPBDSimulator
from python.temporal.objectives import (
    WrinkleConsistencyObjective, TemporalSmoothnessObjective, TemporalInverseDesignObjective
)
from python.temporal.system_id import FabricSystemIdentificationEngine
from python.temporal.virtual_tryon_2d import (
    DynamicFitScore, DynamicFitReport, MotionRestrictionAnalyzer, ComfortProxyEvaluator, DynamicVirtualTryOnEngine2
)
from python.temporal.evidence_4d import EvidenceNode, TemporalEvidenceGraph
from python.temporal.agent_integration_4d import TemporalAgentInterface
from python.temporal.governance_4d import (
    DatasetGovernanceRecord, ActiveLearningSample, TemporalFashionEmbedding, SecuritySandbox, TemporalGovernanceQueue
)

__all__ = [
    "TemporalLandmarkTrack", "TemporalBodyObservation", "TemporalGarmentObservation",
    "FrameObservation", "TemporalSequence",
    "compute_content_hash", "compute_perceptual_hash", "compute_sequence_hash", "TemporalFrameHasher",
    "VideoIngestionPipeline", "TemporalLandmarkTracker",
    "TemporalSegmentationConsistency", "TemporalMaskConsistencyObjective",
    "CameraMotionEstimator", "BodyMotionEstimator", "GarmentMotionEstimator", "TemporalDecouplingEngine",
    "TemporalState", "Garment4DState", "TemporalDigitalTwinState",
    "WrinkleField", "TemporalXPBDSimulator",
    "WrinkleConsistencyObjective", "TemporalSmoothnessObjective", "TemporalInverseDesignObjective",
    "FabricSystemIdentificationEngine",
    "DynamicFitScore", "DynamicFitReport", "MotionRestrictionAnalyzer", "ComfortProxyEvaluator", "DynamicVirtualTryOnEngine2",
    "EvidenceNode", "TemporalEvidenceGraph",
    "TemporalAgentInterface",
    "DatasetGovernanceRecord", "ActiveLearningSample", "TemporalFashionEmbedding", "SecuritySandbox", "TemporalGovernanceQueue"
]
