"""
Extended Position Based Dynamics (XPBD) Constraints.
Supports compliance alpha = 1/k, Lagrange multiplier lambda accumulation,
rest state parameterization, and sub-step compliance scaling.
"""
from abc import ABC, abstractmethod
import math
from typing import List, Tuple, Optional
import numpy as np


class IXPBDConstraint(ABC):
    def __init__(self, compliance: float = 0.0):
        self.compliance: float = max(0.0, compliance)
        self.lagrange_multiplier: float = 0.0

    def reset_multiplier(self):
        self.lagrange_multiplier = 0.0

    @abstractmethod
    def solve(self, positions: np.ndarray, inv_masses: np.ndarray, dt: float):
        pass

    @abstractmethod
    def evaluate_error(self, positions: np.ndarray) -> float:
        pass


class XPBDDistanceConstraint(IXPBDConstraint):
    def __init__(self, p1: int, p2: int, rest_length: float, compliance: float = 0.0001):
        super().__init__(compliance)
        self.p1: int = p1
        self.p2: int = p2
        self.rest_length: float = max(1e-6, rest_length)

    def evaluate_error(self, positions: np.ndarray) -> float:
        delta = positions[self.p1] - positions[self.p2]
        dist = float(np.linalg.norm(delta))
        return abs(dist - self.rest_length)

    def solve(self, positions: np.ndarray, inv_masses: np.ndarray, dt: float):
        w1 = inv_masses[self.p1]
        w2 = inv_masses[self.p2]
        w_sum = w1 + w2
        if w_sum <= 0.0:
            return

        delta = positions[self.p1] - positions[self.p2]
        dist = float(np.linalg.norm(delta))
        if dist < 1e-7:
            return

        n = delta / dist
        c = dist - self.rest_length
        alpha_tilde = self.compliance / (dt * dt)

        delta_lambda = (-c - alpha_tilde * self.lagrange_multiplier) / (w_sum + alpha_tilde)
        self.lagrange_multiplier += delta_lambda

        p_corr = delta_lambda * n
        if w1 > 0:
            positions[self.p1] += w1 * p_corr
        if w2 > 0:
            positions[self.p2] -= w2 * p_corr


class XPBDBendingConstraint(IXPBDConstraint):
    """
    Dihedral angle bending constraint across adjacent triangle pairs (p1, p2 shared edge, p3, p4 opposite vertices).
    """
    def __init__(self, p1: int, p2: int, p3: int, p4: int, rest_angle: float = 0.0, compliance: float = 0.001):
        super().__init__(compliance)
        self.p1 = p1
        self.p2 = p2
        self.p3 = p3
        self.p4 = p4
        self.rest_angle = rest_angle

    def evaluate_error(self, positions: np.ndarray) -> float:
        x1, x2, x3, x4 = positions[self.p1], positions[self.p2], positions[self.p3], positions[self.p4]
        n1 = np.cross(x3 - x1, x2 - x1)
        n2 = np.cross(x2 - x1, x4 - x1)
        l1 = np.linalg.norm(n1)
        l2 = np.linalg.norm(n2)
        if l1 < 1e-6 or l2 < 1e-6:
            return 0.0
        n1 /= l1
        n2 /= l2
        cos_theta = np.clip(np.dot(n1, n2), -1.0, 1.0)
        return abs(math.acos(cos_theta) - self.rest_angle)

    def solve(self, positions: np.ndarray, inv_masses: np.ndarray, dt: float):
        err = self.evaluate_error(positions)
        if err < 1e-5:
            return
        w3, w4 = inv_masses[self.p3], inv_masses[self.p4]
        w_sum = w3 + w4
        if w_sum <= 0.0:
            return
        alpha_tilde = self.compliance / (dt * dt)
        delta_lambda = (-err - alpha_tilde * self.lagrange_multiplier) / (w_sum + alpha_tilde)
        self.lagrange_multiplier += delta_lambda

        n = positions[self.p3] - positions[self.p4]
        l_n = np.linalg.norm(n)
        if l_n > 1e-6:
            n /= l_n
            if w3 > 0:
                positions[self.p3] += w3 * delta_lambda * 0.1 * n
            if w4 > 0:
                positions[self.p4] -= w4 * delta_lambda * 0.1 * n


class XPBDSewingConstraint(IXPBDConstraint):
    """
    Arc-length parameterized sewing constraint coupling edge pairs across arbitrary vertex counts.
    """
    def __init__(self, p1: int, p2: int, rest_dist: float = 0.0, compliance: float = 0.00001):
        super().__init__(compliance)
        self.p1 = p1
        self.p2 = p2
        self.rest_dist = rest_dist

    def evaluate_error(self, positions: np.ndarray) -> float:
        delta = positions[self.p1] - positions[self.p2]
        return float(np.linalg.norm(delta))

    def solve(self, positions: np.ndarray, inv_masses: np.ndarray, dt: float):
        w1, w2 = inv_masses[self.p1], inv_masses[self.p2]
        w_sum = w1 + w2
        if w_sum <= 0.0:
            return

        delta = positions[self.p1] - positions[self.p2]
        dist = float(np.linalg.norm(delta))
        if dist < 1e-7:
            return

        n = delta / dist
        c = dist - self.rest_dist
        alpha_tilde = self.compliance / (dt * dt)

        delta_lambda = (-c - alpha_tilde * self.lagrange_multiplier) / (w_sum + alpha_tilde)
        self.lagrange_multiplier += delta_lambda

        p_corr = delta_lambda * n
        if w1 > 0:
            positions[self.p1] += w1 * p_corr
        if w2 > 0:
            positions[self.p2] -= w2 * p_corr


class XPBDAttachmentConstraint(IXPBDConstraint):
    """
    Pinning constraint anchoring a particle to a fixed 3D target location.
    """
    def __init__(self, particle_idx: int, target_pos: Tuple[float, float, float], compliance: float = 0.0):
        super().__init__(compliance)
        self.particle_idx = particle_idx
        self.target_pos = np.array(target_pos, dtype=np.float32)

    def evaluate_error(self, positions: np.ndarray) -> float:
        return float(np.linalg.norm(positions[self.particle_idx] - self.target_pos))

    def solve(self, positions: np.ndarray, inv_masses: np.ndarray, dt: float):
        w = inv_masses[self.particle_idx]
        if w <= 0.0:
            positions[self.particle_idx] = np.copy(self.target_pos)
            return

        delta = positions[self.particle_idx] - self.target_pos
        dist = float(np.linalg.norm(delta))
        if dist < 1e-7:
            return
        n = delta / dist
        alpha_tilde = self.compliance / (dt * dt)
        delta_lambda = (-dist - alpha_tilde * self.lagrange_multiplier) / (w + alpha_tilde)
        self.lagrange_multiplier += delta_lambda
        positions[self.particle_idx] += w * delta_lambda * n
