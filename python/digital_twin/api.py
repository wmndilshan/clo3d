"""
Digital Twin Public API Layer.
Provides high-level functions for creating, inspecting, updating, validating, and exporting digital twins.
"""

from typing import Dict, Any, Optional
from .digital_twin import GarmentDigitalTwin
from .dependency_graph import DigitalTwinDependencyGraph, DependencyNode
from .mesher import AdaptivePatternMesher
from .simulation_manager import PhysicsValidator


def create_digital_twin(name: str = "Digital Twin Garment") -> GarmentDigitalTwin:
    """Initialize a new empty digital twin garment."""
    twin = GarmentDigitalTwin(name=name)
    twin.update_all_hashes()
    return twin


def inspect_dependencies(twin: GarmentDigitalTwin) -> Dict[str, Any]:
    """Inspect state hashes and dependency graph status."""
    return twin.to_dict()


def rebuild_dirty_assets(twin: GarmentDigitalTwin, graph: DigitalTwinDependencyGraph) -> Dict[str, Any]:
    """Rebuild only assets flagged dirty in dependency graph."""
    rebuilt = []
    if graph.is_dirty(DependencyNode.PATTERN):
        twin.pattern_state.update_hash()
        graph.mark_clean(DependencyNode.PATTERN)
        rebuilt.append("Pattern")

    if graph.is_dirty(DependencyNode.TOPOLOGY):
        twin.topology_state.update_hash()
        graph.mark_clean(DependencyNode.TOPOLOGY)
        rebuilt.append("Topology")

    if graph.is_dirty(DependencyNode.SEAM_GRAPH):
        twin.sewing_state.update_hash()
        graph.mark_clean(DependencyNode.SEAM_GRAPH)
        rebuilt.append("Seam Graph")

    if graph.is_dirty(DependencyNode.PHYSICS_MESH):
        mesher = AdaptivePatternMesher()
        mesh_data = mesher.mesh_panel("front", [(0.0, 0.0), (100.0, 0.0), (100.0, 100.0), (0.0, 100.0)])
        twin.mesh_state.vertices = mesh_data["vertices"]
        twin.mesh_state.triangles = mesh_data["triangles"]
        twin.mesh_state.update_hash()
        graph.mark_clean(DependencyNode.PHYSICS_MESH)
        rebuilt.append("Physics Mesh")

    if graph.is_dirty(DependencyNode.SIMULATION):
        twin.simulation_state.positions = [list(v) for v in twin.mesh_state.vertices]
        twin.simulation_state.velocities = [[0.0, 0.0, 0.0] for _ in twin.mesh_state.vertices]
        twin.simulation_state.update_hash()
        graph.mark_clean(DependencyNode.SIMULATION)
        rebuilt.append("Simulation")

    if graph.is_dirty(DependencyNode.RENDER):
        twin.render_state.update_hash()
        graph.mark_clean(DependencyNode.RENDER)
        rebuilt.append("Render")

    return {"status": "success", "rebuilt_assets": rebuilt}


def validate_digital_twin(twin: GarmentDigitalTwin) -> Dict[str, Any]:
    """Run full validation checks across digital twin states."""
    valid, msg = PhysicsValidator.validate(twin.simulation_state.positions, twin.simulation_state.velocities)
    return {
        "valid": valid,
        "message": msg,
        "twin_id": twin.twin_id,
        "overall_hash": twin.get_overall_hash()
    }


def export_digital_twin_state(twin: GarmentDigitalTwin) -> Dict[str, Any]:
    """Export digital twin serializable representation."""
    return twin.to_dict()
