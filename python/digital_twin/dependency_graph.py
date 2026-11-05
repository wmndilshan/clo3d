"""
Digital Twin Dependency Graph.
Tracks pipeline dependencies: Pattern -> Topology -> Seam Graph -> Physics Mesh -> Simulation -> Render Mesh.
Supports dirty-region invalidation to avoid unnecessary full garment rebuilds.
"""

from typing import Dict, List, Set, Any, Optional
import hashlib
from enum import Enum


class DependencyNode(Enum):
    PATTERN = "Pattern"
    TOPOLOGY = "Topology"
    SEAM_GRAPH = "Seam Graph"
    PHYSICS_MESH = "Physics Mesh"
    SIMULATION = "Simulation"
    RENDER = "Render"


# Directed edges: Node -> downstream dependent nodes
GRAPH_EDGES = {
    DependencyNode.PATTERN: [DependencyNode.TOPOLOGY, DependencyNode.SEAM_GRAPH],
    DependencyNode.TOPOLOGY: [DependencyNode.PHYSICS_MESH],
    DependencyNode.SEAM_GRAPH: [DependencyNode.PHYSICS_MESH],
    DependencyNode.PHYSICS_MESH: [DependencyNode.SIMULATION],
    DependencyNode.SIMULATION: [DependencyNode.RENDER],
    DependencyNode.RENDER: [],
}


class DigitalTwinDependencyGraph:
    """Directed Acyclic Graph managing asset dependencies and invalidation flags."""

    def __init__(self):
        self._dirty_flags: Dict[DependencyNode, bool] = {node: False for node in DependencyNode}
        self._node_hashes: Dict[DependencyNode, str] = {node: "" for node in DependencyNode}
        self._revision_history: List[Dict[str, Any]] = []

    def set_node_hash(self, node: DependencyNode, content_hash: str):
        """Set the content hash for a node. If hash changed, invalidate downstream nodes."""
        if self._node_hashes[node] != content_hash:
            self._node_hashes[node] = content_hash
            self.invalidate_downstream(node)

    def invalidate_downstream(self, node: DependencyNode):
        """Recursively mark node and all its downstream dependencies as dirty."""
        self._dirty_flags[node] = True
        for child in GRAPH_EDGES.get(node, []):
            self.invalidate_downstream(child)

    def is_dirty(self, node: DependencyNode) -> bool:
        return self._dirty_flags[node]

    def mark_clean(self, node: DependencyNode):
        self._dirty_flags[node] = False

    def get_dirty_nodes(self) -> List[DependencyNode]:
        return [node for node, dirty in self._dirty_flags.items() if dirty]

    def invalidate_pattern_region(self, panel_id: Optional[str] = None):
        """Invisibly invalidate downstream assets specifically triggered by CAD pattern mutation."""
        self.invalidate_downstream(DependencyNode.PATTERN)
        self._revision_history.append({
            "event": "pattern_mutation",
            "panel_id": panel_id,
            "invalidated_nodes": [n.value for n in self.get_dirty_nodes()]
        })

    def validate_graph(self) -> bool:
        """Check if all nodes are consistent and clean."""
        return not any(self._dirty_flags.values())
