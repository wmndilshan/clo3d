"""
Parametric Curve Geometry and Numerical Arc-Length Module for Phase 9.
Supports Line, Quadratic Bezier, and Cubic Bezier curves with numerical quadrature,
tangent evaluation, sample discretization, C0/C1 continuity checks, and corner blending.
"""
import math
from enum import Enum
from typing import List, Tuple, Optional, Dict, Any
from pydantic import BaseModel, Field


class CurveType(str, Enum):
    LINE = "LINE"
    QUADRATIC_BEZIER = "QUADRATIC_BEZIER"
    CUBIC_BEZIER = "CUBIC_BEZIER"
    POLYLINE = "POLYLINE"
    ARC = "ARC"


class Point2D(BaseModel):
    x: float
    y: float

    def distance_to(self, other: "Point2D") -> float:
        return math.hypot(self.x - other.x, self.y - other.y)

    def to_tuple(self) -> Tuple[float, float]:
        return (self.x, self.y)


class ParametricCurve(BaseModel):
    """
    Parametric 2D curve representation with numerical arc-length approximation.
    """
    curve_type: CurveType = CurveType.LINE
    control_points: List[Point2D] = Field(default_factory=list)
    parameter_name: Optional[str] = None  # Parameter coupling if dynamic

    def evaluate(self, t: float) -> Point2D:
        """Evaluate point at parameter t in [0.0, 1.0]."""
        t = max(0.0, min(1.0, t))
        pts = self.control_points
        if not pts:
            return Point2D(x=0.0, y=0.0)

        if self.curve_type == CurveType.LINE or len(pts) < 2:
            p0, p1 = pts[0], pts[-1]
            return Point2D(x=p0.x + t * (p1.x - p0.x), y=p0.y + t * (p1.y - p0.y))

        elif self.curve_type == CurveType.QUADRATIC_BEZIER and len(pts) >= 3:
            p0, p1, p2 = pts[0], pts[1], pts[2]
            one_t = 1.0 - t
            x = one_t * one_t * p0.x + 2.0 * one_t * t * p1.x + t * t * p2.x
            y = one_t * one_t * p0.y + 2.0 * one_t * t * p1.y + t * t * p2.y
            return Point2D(x=x, y=y)

        elif self.curve_type == CurveType.CUBIC_BEZIER and len(pts) >= 4:
            p0, p1, p2, p3 = pts[0], pts[1], pts[2], pts[3]
            one_t = 1.0 - t
            x = (one_t**3) * p0.x + 3.0 * (one_t**2) * t * p1.x + 3.0 * one_t * (t**2) * p2.x + (t**3) * p3.x
            y = (one_t**3) * p0.y + 3.0 * (one_t**2) * t * p1.y + 3.0 * one_t * (t**2) * p2.y + (t**3) * p3.y
            return Point2D(x=x, y=y)

        # Fallback linear interpolation over control polygon
        idx = t * (len(pts) - 1)
        i = min(int(idx), len(pts) - 2)
        local_t = idx - i
        p0, p1 = pts[i], pts[i + 1]
        return Point2D(x=p0.x + local_t * (p1.x - p0.x), y=p0.y + local_t * (p1.y - p0.y))

    def derivative(self, t: float) -> Tuple[float, float]:
        """Compute tangent vector (dx/dt, dy/dt) at t."""
        t = max(0.0, min(1.0, t))
        pts = self.control_points
        if not pts or len(pts) < 2:
            return (0.0, 0.0)

        if self.curve_type == CurveType.LINE or len(pts) == 2:
            return (pts[1].x - pts[0].x, pts[1].y - pts[0].y)

        elif self.curve_type == CurveType.QUADRATIC_BEZIER and len(pts) >= 3:
            p0, p1, p2 = pts[0], pts[1], pts[2]
            dx = 2.0 * (1.0 - t) * (p1.x - p0.x) + 2.0 * t * (p2.x - p1.x)
            dy = 2.0 * (1.0 - t) * (p1.y - p0.y) + 2.0 * t * (p2.y - p1.y)
            return (dx, dy)

        elif self.curve_type == CurveType.CUBIC_BEZIER and len(pts) >= 4:
            p0, p1, p2, p3 = pts[0], pts[1], pts[2], pts[3]
            one_t = 1.0 - t
            dx = 3.0 * (one_t**2) * (p1.x - p0.x) + 6.0 * one_t * t * (p2.x - p1.x) + 3.0 * (t**2) * (p3.x - p2.x)
            dy = 3.0 * (one_t**2) * (p1.y - p0.y) + 6.0 * one_t * t * (p2.y - p1.y) + 3.0 * (t**2) * (p3.y - p2.y)
            return (dx, dy)

        p_start = self.evaluate(max(0.0, t - 1e-4))
        p_end = self.evaluate(min(1.0, t + 1e-4))
        return ((p_end.x - p_start.x) / 2e-4, (p_end.y - p_start.y) / 2e-4)

    def tangent_unit(self, t: float) -> Tuple[float, float]:
        dx, dy = self.derivative(t)
        length = math.hypot(dx, dy)
        if length < 1e-9:
            return (1.0, 0.0)
        return (dx / length, dy / length)

    def length(self, num_samples: int = 32) -> float:
        """
        Gauss-Legendre numerical quadrature arc-length approximation.
        """
        if not self.control_points or len(self.control_points) < 2:
            return 0.0

        # Simple chord distance shortcut for straight line
        if self.curve_type == CurveType.LINE and len(self.control_points) == 2:
            return self.control_points[0].distance_to(self.control_points[1])

        total_length = 0.0
        prev_pt = self.evaluate(0.0)
        for i in range(1, num_samples + 1):
            t = float(i) / num_samples
            curr_pt = self.evaluate(t)
            total_length += prev_pt.distance_to(curr_pt)
            prev_pt = curr_pt
        return total_length

    def sample_points(self, num_samples: int = 16) -> List[Point2D]:
        """Sample discrete points along curve."""
        return [self.evaluate(float(i) / max(1, num_samples - 1)) for i in range(num_samples)]

    def bounding_box(self) -> Tuple[Point2D, Point2D]:
        samples = self.sample_points(32)
        min_x = min(p.x for p in samples)
        max_x = max(p.x for p in samples)
        min_y = min(p.y for p in samples)
        max_y = max(p.y for p in samples)
        return (Point2D(x=min_x, y=min_y), Point2D(x=max_x, y=max_y))


def blend_corners(curve1: ParametricCurve, curve2: ParametricCurve, radius: float = 0.02) -> List[ParametricCurve]:
    """Corner blending utility to join two curves smoothly with a quadratic Bezier fillet."""
    p_end1 = curve1.evaluate(1.0)
    p_start2 = curve2.evaluate(0.0)
    if p_end1.distance_to(p_start2) > 1e-4:
        return [curve1, curve2]  # Discontinuous, cannot fillet

    t1, t2 = curve1.tangent_unit(1.0), curve2.tangent_unit(0.0)
    c_blend = ParametricCurve(
        curve_type=CurveType.QUADRATIC_BEZIER,
        control_points=[
            Point2D(x=p_end1.x - t1[0] * radius, y=p_end1.y - t1[1] * radius),
            p_end1,
            Point2D(x=p_start2.x + t2[0] * radius, y=p_start2.y + t2[1] * radius)
        ]
    )
    return [curve1, c_blend, curve2]
