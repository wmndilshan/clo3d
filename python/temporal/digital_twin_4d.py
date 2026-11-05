"""
4D Garment Digital Twin Representation for Phase 26.
Extends GarmentDigitalTwin to track space-time states (Garment4DState) across frame revisions while preserving pattern CAD authority.
"""

from dataclasses import dataclass, field
from typing import Dict, List, Any, Optional
import hashlib
import uuid

from python.digital_twin.digital_twin import (
    GarmentDigitalTwin, PatternState, TopologyState, SewingState,
    MeshState, SimulationState, AvatarState, RenderState, compute_hash
)


@dataclass
class TemporalState:
    """Tracks sequence revision, active frame, FPS, and temporal state metadata."""
    revision_id: str = field(default_factory=lambda: str(uuid.uuid4())[:8])
    source_revision: Optional[str] = None
    dependency_hash: str = ""
    sequence_id: str = ""
    total_frames: int = 0
    current_frame_id: int = 0
    fps: float = 30.0
    temporal_jitter_score: float = 0.0

    def update_hash(self):
        self.dependency_hash = compute_hash({
            "sequence_id": self.sequence_id,
            "total_frames": self.total_frames,
            "frame_id": self.current_frame_id,
            "fps": self.fps,
            "jitter": self.temporal_jitter_score
        })


@dataclass
class Garment4DState:
    """
    Derived 4D Spatiotemporal mesh & simulation trajectory representation [X, Y, Z, t].
    Note: Garment4DState stores derived transient simulation dynamics across frames;
    authoritative garment design parameters remain stored in PatternState.
    """
    state_id: str = field(default_factory=lambda: f"state4d_{str(uuid.uuid4())[:8]}")
    sequence_id: str = ""
    frame_positions: Dict[int, List[List[float]]] = field(default_factory=dict)  # frame_id -> [num_vertices x 3]
    frame_velocities: Dict[int, List[List[float]]] = field(default_factory=dict) # frame_id -> [num_vertices x 3]
    frame_strains: Dict[int, List[float]] = field(default_factory=dict)          # frame_id -> [num_vertices]
    frame_clearance: Dict[int, List[float]] = field(default_factory=dict)        # frame_id -> [num_vertices]

    def record_frame(
        self,
        frame_id: int,
        positions: List[List[float]],
        velocities: Optional[List[List[float]]] = None,
        strains: Optional[List[float]] = None,
        clearance: Optional[List[float]] = None
    ):
        """Record positions, velocities, strain, and clearance for a specific frame."""
        self.frame_positions[frame_id] = positions
        if velocities:
            self.frame_velocities[frame_id] = velocities
        if strains:
            self.frame_strains[frame_id] = strains
        if clearance:
            self.frame_clearance[frame_id] = clearance


class TemporalDigitalTwinState(GarmentDigitalTwin):
    """
    Extends GarmentDigitalTwin with TemporalState and Garment4DState trajectory management.
    The parametric CAD pattern state remains the single authoritative source of truth.
    """

    def __init__(self, twin_id: Optional[str] = None, name: str = "4D Digital Twin Garment"):
        super().__init__(twin_id=twin_id, name=name)
        self.temporal_state = TemporalState()
        self.state_4d = Garment4DState()

    def update_all_hashes(self):
        super().update_all_hashes()
        self.temporal_state.update_hash()

    def get_overall_hash(self) -> str:
        base_hash = super().get_overall_hash()
        self.temporal_state.update_hash()
        combined = base_hash + self.temporal_state.dependency_hash
        return hashlib.sha256(combined.encode('utf-8')).hexdigest()[:16]

    def record_sequence_state(self, sequence):
        self.temporal_state.sequence_id = sequence.sequence_id
        self.temporal_state.total_frames = len(sequence.frames)
        self.temporal_state.fps = sequence.fps
        self.state_4d.sequence_id = sequence.sequence_id
        for idx, f in enumerate(sequence.frames):
            self.state_4d.record_frame(idx, [[0.0, 1.0, 0.0]])
        self.update_all_hashes()

    def to_dict(self) -> Dict[str, Any]:
        d = super().to_dict()
        d.update({
            "temporal_revision": self.temporal_state.revision_id,
            "sequence_id": self.temporal_state.sequence_id,
            "total_frames_recorded": len(self.state_4d.frame_positions),
            "overall_4d_hash": self.get_overall_hash()
        })
        return d
