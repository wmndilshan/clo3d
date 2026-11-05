"""
Phase 24 — Unified CAD-to-Cloth Digital Twin Module.
"""

from .digital_twin import (
    GarmentDigitalTwin,
    PatternState,
    TopologyState,
    SewingState,
    MeshState,
    SimulationState,
    AvatarState,
    RenderState,
)
from .dependency_graph import DigitalTwinDependencyGraph, DependencyNode
from .mesher import AdaptivePatternMesher, MeshingConfig
from .remeshing import AdaptiveRemesher, RemeshProposal, ErrorTolerances
from .collision import AdvancedCollisionEngine, ContactManifold, CollisionPriority
from .material_bridge import MaterialBridge, PhysicalMaterial, VisualMaterial, FabricAnisotropy
from .sewing_physics import SewingPhysicsCoupler, EasingProfile
from .simulation_manager import (
    SimulationQualityManager,
    SimulationQualityTier,
    SimulationReplayEngine,
    SimulationCheckpoint,
    SimulationCache,
    SimulationGeometryDiff,
    PhysicsValidator,
    AsyncSimulationRunner,
)
from .avatar_coupling import AvatarDeformationCoupler
from .api import (
    create_digital_twin,
    inspect_dependencies,
    rebuild_dirty_assets,
    validate_digital_twin,
    export_digital_twin_state,
)
from .ai_tools import DigitalTwinAITools

__all__ = [
    "GarmentDigitalTwin",
    "PatternState",
    "TopologyState",
    "SewingState",
    "MeshState",
    "SimulationState",
    "AvatarState",
    "RenderState",
    "DigitalTwinDependencyGraph",
    "DependencyNode",
    "AdaptivePatternMesher",
    "MeshingConfig",
    "AdaptiveRemesher",
    "RemeshProposal",
    "ErrorTolerances",
    "AdvancedCollisionEngine",
    "ContactManifold",
    "CollisionPriority",
    "MaterialBridge",
    "PhysicalMaterial",
    "VisualMaterial",
    "FabricAnisotropy",
    "SewingPhysicsCoupler",
    "EasingProfile",
    "SimulationQualityManager",
    "SimulationQualityTier",
    "SimulationReplayEngine",
    "SimulationCheckpoint",
    "SimulationCache",
    "SimulationGeometryDiff",
    "PhysicsValidator",
    "AsyncSimulationRunner",
    "AvatarDeformationCoupler",
    "create_digital_twin",
    "inspect_dependencies",
    "rebuild_dirty_assets",
    "validate_digital_twin",
    "export_digital_twin_state",
    "DigitalTwinAITools",
]
