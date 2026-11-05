"""
Cloth Simulation State and Revision Management.
Isolates transient particle/mesh physical simulation state from editable pattern state.
Tracks revision hierarchy to systematically invalidate caches.
"""
from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Optional
import numpy as np


@dataclass
class SimulationRevisionTracker:
    pattern_revision: int = 0
    topology_revision: int = 0
    mesh_revision: int = 0
    sewing_revision: int = 0
    simulation_revision: int = 0
    render_revision: int = 0

    def bump_pattern(self):
        self.pattern_revision += 1
        self.topology_revision += 1
        self.mesh_revision += 1
        self.simulation_revision += 1

    def bump_topology(self):
        self.topology_revision += 1
        self.mesh_revision += 1
        self.simulation_revision += 1

    def bump_sewing(self):
        self.sewing_revision += 1
        self.simulation_revision += 1

    def bump_simulation(self):
        self.simulation_revision += 1
        self.render_revision += 1

    def is_compatible(self, other: 'SimulationRevisionTracker') -> bool:
        return (
            self.pattern_revision == other.pattern_revision and
            self.topology_revision == other.topology_revision and
            self.sewing_revision == other.sewing_revision
        )


class ClothSimulationState:
    """
    Isolated physical state for cloth particles, masses, velocities, and topology.
    """
    def __init__(self, num_particles: int = 0):
        self.num_particles: int = num_particles
        self.positions: np.ndarray = np.zeros((num_particles, 3), dtype=np.float32)
        self.previous_positions: np.ndarray = np.zeros((num_particles, 3), dtype=np.float32)
        self.velocities: np.ndarray = np.zeros((num_particles, 3), dtype=np.float32)
        self.accelerations: np.ndarray = np.zeros((num_particles, 3), dtype=np.float32)
        self.inverse_masses: np.ndarray = np.ones(num_particles, dtype=np.float32)
        self.pinned: np.ndarray = np.zeros(num_particles, dtype=bool)

        self.indices: np.ndarray = np.zeros((0, 3), dtype=np.int32)
        self.normals: np.ndarray = np.zeros((num_particles, 3), dtype=np.float32)

        self.simulation_time: float = 0.0
        self.revisions: SimulationRevisionTracker = SimulationRevisionTracker()
        self.quality_level: str = "STANDARD"

    def initialize_from_mesh(self, vertices: List[List[float]], triangles: List[List[int]], default_mass: float = 0.1):
        num_v = len(vertices)
        self.num_particles = num_v
        self.positions = np.array(vertices, dtype=np.float32)
        self.previous_positions = np.copy(self.positions)
        self.velocities = np.zeros((num_v, 3), dtype=np.float32)
        self.accelerations = np.zeros((num_v, 3), dtype=np.float32)

        inv_m = 1.0 / max(default_mass, 1e-4)
        self.inverse_masses = np.full(num_v, inv_m, dtype=np.float32)
        self.pinned = np.zeros(num_v, dtype=bool)
        self.indices = np.array(triangles, dtype=np.int32)
        self.normals = np.zeros((num_v, 3), dtype=np.float32)
        self.compute_normals()

    def pin_particle(self, idx: int):
        if 0 <= idx < self.num_particles:
            self.pinned[idx] = True
            self.inverse_masses[idx] = 0.0

    def unpin_particle(self, idx: int, mass: float = 0.1):
        if 0 <= idx < self.num_particles:
            self.pinned[idx] = False
            self.inverse_masses[idx] = 1.0 / max(mass, 1e-4)

    def compute_normals(self):
        if self.indices.shape[0] == 0:
            return
        norms = np.zeros((self.num_particles, 3), dtype=np.float32)
        v0 = self.positions[self.indices[:, 0]]
        v1 = self.positions[self.indices[:, 1]]
        v2 = self.positions[self.indices[:, 2]]

        cross = np.cross(v1 - v0, v2 - v0)
        np.add.at(norms, self.indices[:, 0], cross)
        np.add.at(norms, self.indices[:, 1], cross)
        np.add.at(norms, self.indices[:, 2], cross)

        lengths = np.linalg.norm(norms, axis=1, keepdims=True)
        lengths[lengths < 1e-6] = 1.0
        self.normals = norms / lengths
