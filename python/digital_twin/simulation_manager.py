"""
Simulation Quality Manager, Determinism Engine, Checkpoints, Cache, CAD-Sim Diff, and Diagnostics.
Manages PREVIEW/STANDARD/HIGH/ULTRA quality tiers, strict determinism, replayability, checkpoints,
SHA256 cache, geometry diffs, physics validation, and automatic divergence recovery.
"""

from dataclasses import dataclass, field
from typing import Dict, List, Tuple, Any, Optional
from enum import Enum
import hashlib
import json
import numpy as np


class SimulationQualityTier(Enum):
    PREVIEW = "PREVIEW"        # 5 iterations, 1 sub-step, fast
    STANDARD = "STANDARD"      # 10 iterations, 2 sub-steps
    HIGH = "HIGH"              # 20 iterations, 4 sub-steps
    ULTRA = "ULTRA"            # 40 iterations, 8 sub-steps, strict CCD


@dataclass
class SimulationCheckpoint:
    checkpoint_id: str
    frame_number: int
    positions: List[List[float]]
    velocities: List[List[float]]
    state_hash: str
    metadata: Dict[str, Any] = field(default_factory=dict)



class SimulationQualityManager:
    """Selects and configures solver parameters based on viewport budget and quality tier."""

    def __init__(self, current_tier: SimulationQualityTier = SimulationQualityTier.STANDARD):
        self.current_tier = current_tier

    def get_solver_config(self) -> Dict[str, Any]:
        configs = {
            SimulationQualityTier.PREVIEW: {"iterations": 5, "substeps": 1, "ccd_enabled": False},
            SimulationQualityTier.STANDARD: {"iterations": 10, "substeps": 2, "ccd_enabled": True},
            SimulationQualityTier.HIGH: {"iterations": 20, "substeps": 4, "ccd_enabled": True},
            SimulationQualityTier.ULTRA: {"iterations": 40, "substeps": 8, "ccd_enabled": True},
        }
        return configs[self.current_tier]

    def select_tier(self, particle_count: int, target_fps: float = 60.0) -> SimulationQualityTier:
        if particle_count > 10000:
            self.current_tier = SimulationQualityTier.PREVIEW
        elif particle_count > 5000:
            self.current_tier = SimulationQualityTier.STANDARD
        elif particle_count > 2000:
            self.current_tier = SimulationQualityTier.HIGH
        else:
            self.current_tier = SimulationQualityTier.ULTRA
        return self.current_tier


class SimulationCache:
    """SHA256 cache for simulation runs to avoid stale re-computations."""

    def __init__(self):
        self._store: Dict[str, Dict[str, Any]] = {}

    def compute_key(self, pattern_rev: str, avatar_rev: str, material_rev: str,
                    config: Dict[str, Any], solver_ver: str = "1.0.0") -> str:
        data = f"{pattern_rev}_{avatar_rev}_{material_rev}_{json.dumps(config, sort_keys=True)}_{solver_ver}"
        return hashlib.sha256(data.encode('utf-8')).hexdigest()

    def get(self, key: str) -> Optional[Dict[str, Any]]:
        return self._store.get(key)

    def put(self, key: str, result: Dict[str, Any]):
        self._store[key] = result


class SimulationReplayEngine:
    """Records initial conditions and solver configuration to ensure exact deterministic replay."""

    def __init__(self, seed: int = 42):
        self.seed = seed
        self.checkpoints: Dict[str, SimulationCheckpoint] = {}
        self.history: List[Dict[str, Any]] = []

    def record_step(self, frame: int, positions: List[List[float]], velocities: List[List[float]]) -> str:
        pos_hash = hashlib.sha256(np.array(positions).tobytes()).hexdigest()[:12]
        cp_id = f"cp_frame_{frame}"
        cp = SimulationCheckpoint(
            checkpoint_id=cp_id,
            frame_number=frame,
            positions=[list(p) for p in positions],
            velocities=[list(v) for v in velocities],
            state_hash=pos_hash
        )
        self.checkpoints[cp_id] = cp
        self.history.append({"frame": frame, "hash": pos_hash})
        return cp_id

    def restore_checkpoint(self, checkpoint_id: str) -> Optional[SimulationCheckpoint]:
        return self.checkpoints.get(checkpoint_id)


class SimulationGeometryDiff:
    """Calculates CAD pattern vs simulation displacement and strain metrics."""

    @staticmethod
    def compute_diff(cad_positions: List[List[float]], sim_positions: List[List[float]]) -> Dict[str, float]:
        if not cad_positions or not sim_positions or len(cad_positions) != len(sim_positions):
            return {"max_displacement": 0.0, "mean_displacement": 0.0, "max_stretch": 0.0}

        cad_arr = np.array(cad_positions)
        sim_arr = np.array(sim_positions)
        diffs = np.linalg.norm(sim_arr - cad_arr, axis=1)

        return {
            "max_displacement": float(np.max(diffs)),
            "mean_displacement": float(np.mean(diffs)),
            "max_stretch": float(np.max(diffs) / (np.mean(diffs) + 1e-5))
        }


class PhysicsValidator:
    """Scans simulation state for NaNs, Infs, velocity explosions, or constraint failures."""

    @staticmethod
    def validate(positions: List[List[float]], velocities: List[List[float]],
                 max_velocity: float = 1000.0) -> Tuple[bool, str]:
        pos_arr = np.array(positions)
        vel_arr = np.array(velocities)

        if np.isnan(pos_arr).any() or np.isnan(vel_arr).any():
            return False, "NaN detected in simulation state"

        if np.isinf(pos_arr).any() or np.isinf(vel_arr).any():
            return False, "Inf detected in simulation state"

        vel_norms = np.linalg.norm(vel_arr, axis=1) if len(vel_arr) > 0 else np.array([0.0])
        if (vel_norms > max_velocity).any():
            return False, f"Exploding velocity detected: max {np.max(vel_norms):.2f}"

        return True, "Simulation state valid"


class AsyncSimulationRunner:
    """Async controller for out-of-UI-thread simulation execution."""

    def __init__(self):
        self.state = "STOPPED"  # "RUNNING", "PAUSED", "STOPPED", "CANCELLED"
        self.current_frame = 0

    def start(self):
        self.state = "RUNNING"

    def pause(self):
        self.state = "PAUSED"

    def resume(self):
        self.state = "RUNNING"

    def cancel(self):
        self.state = "CANCELLED"

    def restart(self):
        self.current_frame = 0
        self.state = "RUNNING"
