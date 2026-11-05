"""
Design Parameter Dependency Graph.
Tracks functional dependencies between design parameters, pattern dimensions,
CAD curves, physics mesh, simulation, and render objectives.
Supports fine-grained dirty region invalidation for gradient computation.
"""

from enum import Enum, auto
from typing import Dict, Set, List, Any


class ParameterNode(Enum):
    BODY = auto()
    CAMERA = auto()
    GARMENT_GLOBAL = auto()
    PANEL_DIMENSIONS = auto()
    CURVE_CONTROLS = auto()
    SEAM_ALLOWANCE = auto()
    DARTS_PLEATS = auto()
    MATERIAL = auto()
    POSE = auto()
    CAD_GEOMETRY = auto()
    SEAM_CONSTRAINTS = auto()
    PHYSICS_MESH = auto()
    SIMULATION = auto()
    RENDER = auto()


class DesignParameterGraph:
    """DAG managing parameter dependency hierarchy and dirty state invalidation."""

    def __init__(self):
        self.adj_list: Dict[ParameterNode, Set[ParameterNode]] = {node: set() for node in ParameterNode}
        self.dirty_nodes: Set[ParameterNode] = set()
        self._build_default_dependencies()

    def _build_default_dependencies(self):
        # Body affects Garment Global & Pose
        self.add_dependency(ParameterNode.BODY, ParameterNode.GARMENT_GLOBAL)
        self.add_dependency(ParameterNode.BODY, ParameterNode.SIMULATION)
        self.add_dependency(ParameterNode.POSE, ParameterNode.SIMULATION)

        # Camera affects Render only
        self.add_dependency(ParameterNode.CAMERA, ParameterNode.RENDER)

        # Garment Global & Panel Dimensions affect CAD Geometry
        self.add_dependency(ParameterNode.GARMENT_GLOBAL, ParameterNode.PANEL_DIMENSIONS)
        self.add_dependency(ParameterNode.PANEL_DIMENSIONS, ParameterNode.CAD_GEOMETRY)
        self.add_dependency(ParameterNode.CURVE_CONTROLS, ParameterNode.CAD_GEOMETRY)
        self.add_dependency(ParameterNode.DARTS_PLEATS, ParameterNode.CAD_GEOMETRY)
        self.add_dependency(ParameterNode.SEAM_ALLOWANCE, ParameterNode.CAD_GEOMETRY)

        # CAD Geometry affects Physics Mesh & Seam Constraints
        self.add_dependency(ParameterNode.CAD_GEOMETRY, ParameterNode.PHYSICS_MESH)
        self.add_dependency(ParameterNode.CAD_GEOMETRY, ParameterNode.SEAM_CONSTRAINTS)

        # Physics Mesh, Seam Constraints, Material affect Simulation
        self.add_dependency(ParameterNode.PHYSICS_MESH, ParameterNode.SIMULATION)
        self.add_dependency(ParameterNode.SEAM_CONSTRAINTS, ParameterNode.SIMULATION)
        self.add_dependency(ParameterNode.MATERIAL, ParameterNode.SIMULATION)

        # Simulation affects Render
        self.add_dependency(ParameterNode.SIMULATION, ParameterNode.RENDER)

    def add_dependency(self, src: ParameterNode, dst: ParameterNode):
        self.adj_list[src].add(dst)

    def invalidate(self, node: ParameterNode):
        """Recursively invalidate node and all downstream dependent nodes."""
        if node in self.dirty_nodes:
            return
        self.dirty_nodes.add(node)
        for child in self.adj_list[node]:
            self.invalidate(child)

    def mark_clean(self, node: ParameterNode):
        if node in self.dirty_nodes:
            self.dirty_nodes.remove(node)

    def clear_all_dirty(self):
        self.dirty_nodes.clear()

    def is_dirty(self, node: ParameterNode) -> bool:
        return node in self.dirty_nodes

    def get_dirty_nodes(self) -> List[ParameterNode]:
        return list(self.dirty_nodes)
