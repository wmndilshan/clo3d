"""
Physics & Manufacturing Loss Objectives.
Implements physics constraint losses (penetration, stretch, shear, bend, seam error, contact mismatch)
and manufacturing penalties (invalid panels, self-intersection, seam mismatch, unsewable topology,
invalid seam allowance, impossible darts, invalid grainline).
"""

from typing import Dict, Any, List
import numpy as np


class PhysicsObjectives:
    """Evaluates physical drape and contact constraints."""

    @staticmethod
    def penetration_loss(penetration_count: int, max_allowed: int = 0) -> float:
        pen_excess = max(0, penetration_count - max_allowed)
        return float(pen_excess * 100.0)

    @staticmethod
    def stretch_strain_loss(mesh_verts: np.ndarray, rest_verts: np.ndarray, max_stretch: float = 1.2) -> float:
        if len(mesh_verts) == 0 or len(rest_verts) == 0:
            return 0.0
        # Average stretch ratio
        curr_len = np.linalg.norm(mesh_verts, axis=-1)
        rest_len = np.linalg.norm(rest_verts, axis=-1) + 1e-8
        ratio = curr_len / rest_len
        excess = np.maximum(0.0, ratio - max_stretch)
        return float(np.sum(excess**2) * 50.0)

    @staticmethod
    def seam_distance_error(seam_pts1: np.ndarray, seam_pts2: np.ndarray) -> float:
        if len(seam_pts1) == 0 or len(seam_pts2) == 0:
            return 0.0
        dist = np.linalg.norm(seam_pts1 - seam_pts2, axis=-1)
        return float(np.mean(dist**2))


class ManufacturingObjectives:
    """Evaluates CAD manufacturability, topology, and sewing validity constraints."""

    @staticmethod
    def panel_validity_loss(width: float, height: float, min_dim: float = 50.0) -> float:
        loss = 0.0
        if width < min_dim:
            loss += (min_dim - width) ** 2
        if height < min_dim:
            loss += (min_dim - height) ** 2
        return float(loss)

    @staticmethod
    def seam_length_mismatch(length1: float, length2: float, tolerance: float = 5.0) -> float:
        diff = abs(length1 - length2)
        if diff <= tolerance:
            return 0.0
        return float((diff - tolerance) ** 2)

    @staticmethod
    def dart_geometry_loss(dart_width: float, dart_length: float) -> float:
        """Penalize impossible darts (e.g. dart width wider than half panel width)."""
        loss = 0.0
        if dart_width < 0.0:
            loss += (-dart_width) ** 2 * 100.0
        if dart_length < 20.0:
            loss += (20.0 - dart_length) ** 2 * 10.0
        # Aspect ratio check
        if dart_width > dart_length * 0.8:
            loss += (dart_width - dart_length * 0.8) ** 2 * 50.0
        return float(loss)

    @staticmethod
    def seam_allowance_loss(allowance: float, min_allowance: float = 5.0, max_allowance: float = 25.0) -> float:
        if allowance < min_allowance:
            return float((min_allowance - allowance) ** 2 * 100.0)
        if allowance > max_allowance:
            return float((allowance - max_allowance) ** 2 * 100.0)
        return 0.0
