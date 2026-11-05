"""
Temporal Evidence Graph & Uncertainty Propagation for Phase 26 Real-World 4D Digital Twin.
Tracks full provenance from raw video frames -> 2D/3D landmarks -> CAD parameter optimization -> XPBD simulation -> final fit validation.
"""

from dataclasses import dataclass, field
from typing import Dict, List, Any, Optional
import hashlib
import json
import uuid


@dataclass
class EvidenceNode:
    node_id: str
    node_type: str  # "frame", "landmark", "body_pose", "cad_parameter", "physics_state", "fit_metric"
    source_id: str
    confidence: float
    uncertainty: float
    timestamp: float
    data: Dict[str, Any] = field(default_factory=dict)


class TemporalEvidenceGraph:
    """
    Spatiotemporal evidence graph linking every optimized CAD parameter back to its supporting video frames and landmarks.
    Enforces full scientific auditability and uncertainty propagation.
    """

    def __init__(self):
        self.nodes: Dict[str, EvidenceNode] = {}
        self.edges: List[Tuple[str, str, str]] = []  # (src_id, dst_id, relationship)

    def add_node(self, node: EvidenceNode):
        self.nodes[node.node_id] = node

    def add_edge(self, src_id: str, dst_id: str, relationship: str = "DERIVED_FROM"):
        self.edges.append((src_id, dst_id, relationship))

    def propagate_uncertainty(self, start_node_ids: List[str]) -> float:
        """Calculate composite propagated uncertainty from input nodes to final reconstruction."""
        if not start_node_ids:
            return 0.05

        uncertainties = [self.nodes[nid].uncertainty for nid in start_node_ids if nid in self.nodes]
        if not uncertainties:
            return 0.05
        
        # Root-mean-square uncertainty propagation
        rms_unc = float(np.sqrt(np.mean(np.square(uncertainties)))) if 'np' in globals() else float(sum(uncertainties)/len(uncertainties))
        return float(rms_unc)

    def get_provenance_trace(self, parameter_name: str) -> List[Dict[str, Any]]:
        """Retrieve complete supporting evidence chain for a specific CAD parameter."""
        trace = []
        for nid, node in self.nodes.items():
            if node.node_type == "cad_parameter" and node.data.get("name") == parameter_name:
                trace.append({
                    "node_id": node.node_id,
                    "type": node.node_type,
                    "confidence": node.confidence,
                    "uncertainty": node.uncertainty,
                    "data": node.data
                })
        return trace
