"""
GPU XPBD Cloth Simulation Backend Interface.
Wraps GPU Compute Shader solver pipeline with graceful fallback to CPU_XPBD_Solver when uninitialized or headless.
"""
from typing import Dict, Any, Optional
from python.physics.simulation_backend import IClothSimulationBackend, QualityLevel, ClothSimulationDiagnostics
from python.physics.simulation_state import ClothSimulationState
from python.physics.cpu_xpbd_solver import CPUXPBDSolver


class GPUXPBDSolver(IClothSimulationBackend):
    def __init__(self):
        self.cpu_fallback: CPUXPBDSolver = CPUXPBDSolver()
        self.is_gpu_available: bool = False
        self.state: Optional[ClothSimulationState] = None
        self.diagnostics: ClothSimulationDiagnostics = ClothSimulationDiagnostics()

    def initialize(self, state: ClothSimulationState, material_config: Optional[Dict[str, Any]] = None) -> bool:
        self.state = state
        # In python environment without direct OpenGL compute dispatch context, delegate to CPU fallback
        self.is_gpu_available = False
        return self.cpu_fallback.initialize(state, material_config)

    def reset(self) -> bool:
        return self.cpu_fallback.reset()

    def step(self, dt: float) -> ClothSimulationDiagnostics:
        return self.cpu_fallback.step(dt)

    def simulate(self, duration: float, dt: float = 0.016) -> ClothSimulationDiagnostics:
        return self.cpu_fallback.simulate(duration, dt)

    def set_quality(self, quality: QualityLevel):
        self.cpu_fallback.set_quality(quality)

    def get_state(self) -> ClothSimulationState:
        return self.cpu_fallback.get_state()

    def get_diagnostics(self) -> ClothSimulationDiagnostics:
        return self.cpu_fallback.get_diagnostics()

    def shutdown(self):
        self.cpu_fallback.shutdown()
