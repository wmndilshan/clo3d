"""
IClothSimulationBackend interface, QualityLevel definitions, and SimulationDiagnostics model.
"""
from abc import ABC, abstractmethod
from enum import Enum
from dataclasses import dataclass, field
from typing import Dict, Any, Optional

from python.physics.simulation_state import ClothSimulationState


class QualityLevel(str, Enum):
    PREVIEW = "PREVIEW"
    STANDARD = "STANDARD"
    HIGH = "HIGH"
    ULTRA = "ULTRA"


@dataclass
class ClothSimulationDiagnostics:
    execution_time_ms: float = 0.0
    solver_iterations: int = 0
    substeps: int = 0
    max_penetration: float = 0.0
    mean_penetration: float = 0.0
    max_stretch: float = 0.0
    mean_stretch: float = 0.0
    seam_error: float = 0.0
    constraint_error: float = 0.0
    collision_count: int = 0
    self_collision_count: int = 0
    nan_count: int = 0
    unstable_flag: bool = False

    def to_dict(self) -> Dict[str, Any]:
        return {
            "execution_time_ms": round(self.execution_time_ms, 3),
            "solver_iterations": self.solver_iterations,
            "substeps": self.substeps,
            "max_penetration": round(self.max_penetration, 4),
            "mean_penetration": round(self.mean_penetration, 4),
            "max_stretch": round(self.max_stretch, 4),
            "mean_stretch": round(self.mean_stretch, 4),
            "seam_error": round(self.seam_error, 4),
            "constraint_error": round(self.constraint_error, 4),
            "collision_count": self.collision_count,
            "self_collision_count": self.self_collision_count,
            "nan_count": self.nan_count,
            "unstable_flag": self.unstable_flag
        }


class IClothSimulationBackend(ABC):
    @abstractmethod
    def initialize(self, state: ClothSimulationState, material_config: Optional[Dict[str, Any]] = None) -> bool:
        pass

    @abstractmethod
    def reset(self) -> bool:
        pass

    @abstractmethod
    def step(self, dt: float) -> ClothSimulationDiagnostics:
        pass

    @abstractmethod
    def simulate(self, duration: float, dt: float = 0.016) -> ClothSimulationDiagnostics:
        pass

    @abstractmethod
    def set_quality(self, quality: QualityLevel):
        pass

    @abstractmethod
    def get_state(self) -> ClothSimulationState:
        pass

    @abstractmethod
    def get_diagnostics(self) -> ClothSimulationDiagnostics:
        pass

    @abstractmethod
    def shutdown(self):
        pass
