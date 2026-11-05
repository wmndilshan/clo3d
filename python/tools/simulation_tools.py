"""
AI Semantic Simulation Tools for high-level transactional simulation management.
Provides clean APIs for quality level selection, fabric material assignment, environmental parameters,
diagnostics inspection, and simulation reset without direct GPU memory manipulation.
"""
from typing import Dict, Any, Optional

from python.physics.simulation_backend import QualityLevel, ClothSimulationDiagnostics
from python.physics.fabric_material import FABRIC_PRESETS, FabricPresetType, FabricMaterial
from python.physics.cpu_xpbd_solver import CPUXPBDSolver


# Global active solver instance for simulation tools
_ACTIVE_SIMULATION_SOLVER: CPUXPBDSolver = CPUXPBDSolver()


def set_simulation_quality(quality: str) -> Dict[str, Any]:
    """
    Sets simulation quality tier: PREVIEW, STANDARD, HIGH, or ULTRA.
    """
    try:
        q_enum = QualityLevel[quality.upper()]
        _ACTIVE_SIMULATION_SOLVER.set_quality(q_enum)
        return {"status": "SUCCESS", "quality": q_enum.value}
    except Exception as e:
        return {"status": "ERROR", "message": str(e)}


def set_fabric_material(preset_name: str) -> Dict[str, Any]:
    """
    Applies a fabric material preset (COTTON, DENIM, SILK, WOOL, POLYESTER, JERSEY).
    """
    try:
        preset_key = FabricPresetType[preset_name.upper()]
        material = FABRIC_PRESETS[preset_key]
        valid, errors = material.validate()
        if not valid:
            return {"status": "ERROR", "errors": errors}
        return {"status": "SUCCESS", "preset": material.name, "properties": material.__dict__}
    except Exception as e:
        return {"status": "ERROR", "message": str(e)}


def set_gravity(gx: float = 0.0, gy: float = -9.81, gz: float = 0.0) -> Dict[str, Any]:
    """
    Sets global gravity acceleration vector.
    """
    import numpy as np
    _ACTIVE_SIMULATION_SOLVER.gravity = np.array([gx, gy, gz], dtype=np.float32)
    return {"status": "SUCCESS", "gravity": [gx, gy, gz]}


def set_wind(wx: float = 0.0, wy: float = 0.0, wz: float = 0.0) -> Dict[str, Any]:
    """
    Sets environmental wind velocity vector.
    """
    import numpy as np
    _ACTIVE_SIMULATION_SOLVER.wind = np.array([wx, wy, wz], dtype=np.float32)
    return {"status": "SUCCESS", "wind": [wx, wy, wz]}


def simulate_garment_high_quality(duration: float = 1.0) -> Dict[str, Any]:
    """
    Triggers a high-quality simulation run for the specified duration in seconds.
    """
    _ACTIVE_SIMULATION_SOLVER.set_quality(QualityLevel.HIGH)
    diag = _ACTIVE_SIMULATION_SOLVER.simulate(duration=duration)
    return {"status": "SUCCESS", "diagnostics": diag.to_dict()}


def inspect_simulation_diagnostics() -> Dict[str, Any]:
    """
    Returns diagnostic metrics for the current simulation state.
    """
    diag = _ACTIVE_SIMULATION_SOLVER.get_diagnostics()
    return {"status": "SUCCESS", "diagnostics": diag.to_dict()}


def reset_simulation() -> Dict[str, Any]:
    """
    Resets cloth particles to initial valid pattern state.
    """
    success = _ACTIVE_SIMULATION_SOLVER.reset()
    return {"status": "SUCCESS" if success else "FAILED"}
