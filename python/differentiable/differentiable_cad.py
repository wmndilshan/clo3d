"""
Differentiable CAD Primitives & Geometry Derivatives.
Provides differentiable functions for lines, Bezier curves, arc length, panel offsets,
panel dimensions, and seam lengths, with analytic gradients and numerical fallbacks.
"""

from typing import Tuple, List, Dict, Any, Callable
import numpy as np


class DifferentiableCAD:
    """Analytical and Numerical Differentiable CAD Engine."""

    @staticmethod
    def line_length(p1: np.ndarray, p2: np.ndarray) -> float:
        return float(np.linalg.norm(p2 - p1))

    @staticmethod
    def grad_line_length(p1: np.ndarray, p2: np.ndarray) -> Tuple[np.ndarray, np.ndarray]:
        """Returns (dLength/dp1, dLength/dp2)."""
        diff = p1 - p2
        dist = np.linalg.norm(diff)
        if dist < 1e-8:
            return np.zeros_like(p1), np.zeros_like(p2)
        unit = diff / dist
        return unit, -unit

    @staticmethod
    def bezier_point(p0: np.ndarray, p1: np.ndarray, p2: np.ndarray, p3: np.ndarray, t: float) -> np.ndarray:
        """Cubic Bezier curve point evaluation B(t)."""
        u = 1.0 - t
        return (u**3) * p0 + 3 * (u**2) * t * p1 + 3 * u * (t**2) * p2 + (t**3) * p3

    @staticmethod
    def bezier_tangent(p0: np.ndarray, p1: np.ndarray, p2: np.ndarray, p3: np.ndarray, t: float) -> np.ndarray:
        """Tangent B'(t) of cubic Bezier curve."""
        u = 1.0 - t
        return 3 * (u**2) * (p1 - p0) + 6 * u * t * (p2 - p1) + 3 * (t**2) * (p3 - p2)

    @classmethod
    def bezier_arc_length(cls, p0: np.ndarray, p1: np.ndarray, p2: np.ndarray, p3: np.ndarray, num_samples: int = 20) -> float:
        """Computes approximate arc length by sampling numerical quadrature."""
        ts = np.linspace(0.0, 1.0, num_samples)
        length = 0.0
        prev_pt = cls.bezier_point(p0, p1, p2, p3, 0.0)
        for t in ts[1:]:
            curr_pt = cls.bezier_point(p0, p1, p2, p3, float(t))
            length += float(np.linalg.norm(curr_pt - prev_pt))
            prev_pt = curr_pt
        return length

    @classmethod
    def grad_bezier_arc_length(cls, p0: np.ndarray, p1: np.ndarray, p2: np.ndarray, p3: np.ndarray, eps: float = 1e-4) -> Dict[str, np.ndarray]:
        """Computes gradients of Bezier arc length w.r.t control points using central finite differences."""
        grads = {}
        for name, pt in [("p0", p0), ("p1", p1), ("p2", p2), ("p3", p3)]:
            g = np.zeros_like(pt)
            for i in range(len(pt)):
                pt_plus = pt.copy()
                pt_plus[i] += eps
                pt_minus = pt.copy()
                pt_minus[i] -= eps

                pts_plus = {"p0": p0, "p1": p1, "p2": p2, "p3": p3}
                pts_plus[name] = pt_plus
                pts_minus = {"p0": p0, "p1": p1, "p2": p2, "p3": p3}
                pts_minus[name] = pt_minus

                l_plus = cls.bezier_arc_length(pts_plus["p0"], pts_plus["p1"], pts_plus["p2"], pts_plus["p3"])
                l_minus = cls.bezier_arc_length(pts_minus["p0"], pts_minus["p1"], pts_minus["p2"], pts_minus["p3"])
                g[i] = (l_plus - l_minus) / (2.0 * eps)
            grads[name] = g
        return grads

    @staticmethod
    def panel_rectangle(width: float, height: float) -> Tuple[np.ndarray, np.ndarray]:
        """
        Generates 2D vertices and triangles for a rectangular panel.
        Vertices: 4 corner points, Triangles: 2 faces.
        """
        w2, h2 = width / 2.0, height / 2.0
        verts = np.array([
            [-w2, -h2],
            [ w2, -h2],
            [ w2,  h2],
            [-w2,  h2]
        ], dtype=np.float64)
        tris = np.array([[0, 1, 2], [0, 2, 3]], dtype=np.int32)
        return verts, tris

    @classmethod
    def seam_mismatch_loss(cls, seam1_length: float, seam2_length: float) -> float:
        return float((seam1_length - seam2_length) ** 2)

    @classmethod
    def grad_seam_mismatch_loss(cls, seam1_length: float, seam2_length: float) -> Tuple[float, float]:
        diff = seam1_length - seam2_length
        return 2.0 * diff, -2.0 * diff
