"""
Unified Digital Twin State Container.
Maintains authoritative pattern state and all derived simulation, topology, sewing, and rendering states.
Every state carries revision_id, source_revision, and dependency_hash.
"""

from dataclasses import dataclass, field
from typing import Dict, List, Any, Optional
import hashlib
import json
import uuid


def compute_hash(data: Any) -> str:
    """Compute deterministic SHA-256 hash of a serializable structure."""
    if isinstance(data, dict):
        serialized = json.dumps(data, sort_keys=True, default=str)
    elif isinstance(data, (list, tuple)):
        serialized = json.dumps([str(x) for x in data], sort_keys=True)
    else:
        serialized = str(data)
    return hashlib.sha256(serialized.encode('utf-8')).hexdigest()[:16]


@dataclass
class PatternState:
    revision_id: str = field(default_factory=lambda: str(uuid.uuid4())[:8])
    source_revision: Optional[str] = None
    dependency_hash: str = ""
    panels: Dict[str, Dict[str, Any]] = field(default_factory=dict)
    metadata: Dict[str, Any] = field(default_factory=dict)

    def update_hash(self):
        self.dependency_hash = compute_hash({"panels": self.panels, "metadata": self.metadata})


@dataclass
class TopologyState:
    revision_id: str = field(default_factory=lambda: str(uuid.uuid4())[:8])
    source_revision: Optional[str] = None
    dependency_hash: str = ""
    euler_characteristic: int = 1
    entities: Dict[str, Dict[str, Any]] = field(default_factory=dict)

    def update_hash(self):
        self.dependency_hash = compute_hash({"euler": self.euler_characteristic, "entities": self.entities})


@dataclass
class SewingState:
    revision_id: str = field(default_factory=lambda: str(uuid.uuid4())[:8])
    source_revision: Optional[str] = None
    dependency_hash: str = ""
    seams: List[Dict[str, Any]] = field(default_factory=list)
    notches: List[Dict[str, Any]] = field(default_factory=list)

    def update_hash(self):
        self.dependency_hash = compute_hash({"seams": self.seams, "notches": self.notches})


@dataclass
class MeshState:
    revision_id: str = field(default_factory=lambda: str(uuid.uuid4())[:8])
    source_revision: Optional[str] = None
    dependency_hash: str = ""
    vertices: List[List[float]] = field(default_factory=list)
    triangles: List[List[int]] = field(default_factory=list)
    feature_ids: Dict[int, str] = field(default_factory=dict)
    panel_ids: List[str] = field(default_factory=list)

    def update_hash(self):
        self.dependency_hash = compute_hash({
            "vertex_count": len(self.vertices),
            "triangle_count": len(self.triangles),
            "feature_count": len(self.feature_ids)
        })


@dataclass
class SimulationState:
    revision_id: str = field(default_factory=lambda: str(uuid.uuid4())[:8])
    source_revision: Optional[str] = None
    dependency_hash: str = ""
    positions: List[List[float]] = field(default_factory=list)
    velocities: List[List[float]] = field(default_factory=list)
    frame_number: int = 0
    converged: bool = True
    energy: float = 0.0

    def update_hash(self):
        self.dependency_hash = compute_hash({
            "frame": self.frame_number,
            "pos_count": len(self.positions),
            "energy": self.energy
        })


@dataclass
class AvatarState:
    revision_id: str = field(default_factory=lambda: str(uuid.uuid4())[:8])
    source_revision: Optional[str] = None
    dependency_hash: str = ""
    pose: str = "T-Pose"
    bone_transforms: Dict[str, List[float]] = field(default_factory=dict)
    vertices: List[List[float]] = field(default_factory=list)

    def update_hash(self):
        self.dependency_hash = compute_hash({"pose": self.pose, "bones": self.bone_transforms})


@dataclass
class RenderState:
    revision_id: str = field(default_factory=lambda: str(uuid.uuid4())[:8])
    source_revision: Optional[str] = None
    dependency_hash: str = ""
    visual_material: Dict[str, Any] = field(default_factory=dict)
    uv_coordinates: List[List[float]] = field(default_factory=list)

    def update_hash(self):
        self.dependency_hash = compute_hash({"visual_material": self.visual_material})


class GarmentDigitalTwin:
    """
    Unified Digital Twin representation combining CAD Pattern, Topology, Sewing, Mesh, Simulation, Avatar, and Render states.
    Parametric CAD pattern is the single authoritative source of truth.
    """

    def __init__(self, twin_id: Optional[str] = None, name: str = "Digital Twin Garment"):
        self.twin_id = twin_id or str(uuid.uuid4())
        self.name = name
        self.pattern_state = PatternState()
        self.topology_state = TopologyState()
        self.sewing_state = SewingState()
        self.mesh_state = MeshState()
        self.simulation_state = SimulationState()
        self.avatar_state = AvatarState()
        self.render_state = RenderState()

    def update_all_hashes(self):
        self.pattern_state.update_hash()
        self.topology_state.update_hash()
        self.sewing_state.update_hash()
        self.mesh_state.update_hash()
        self.simulation_state.update_hash()
        self.avatar_state.update_hash()
        self.render_state.update_hash()

    def get_overall_hash(self) -> str:
        self.update_all_hashes()
        combined = (
            self.pattern_state.dependency_hash +
            self.topology_state.dependency_hash +
            self.sewing_state.dependency_hash +
            self.mesh_state.dependency_hash +
            self.simulation_state.dependency_hash +
            self.avatar_state.dependency_hash +
            self.render_state.dependency_hash
        )
        return hashlib.sha256(combined.encode('utf-8')).hexdigest()[:16]

    def to_dict(self) -> Dict[str, Any]:
        return {
            "twin_id": self.twin_id,
            "name": self.name,
            "overall_hash": self.get_overall_hash(),
            "pattern_revision": self.pattern_state.revision_id,
            "topology_revision": self.topology_state.revision_id,
            "sewing_revision": self.sewing_state.revision_id,
            "mesh_revision": self.mesh_state.revision_id,
            "simulation_revision": self.simulation_state.revision_id,
            "avatar_revision": self.avatar_state.revision_id,
            "render_revision": self.render_state.revision_id,
        }
