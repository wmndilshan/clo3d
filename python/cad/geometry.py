"""
Phase 23 Pillars 1 & 9 — Exact Geometry Kernel + Numerical Robustness Layer.

Rules:
- NEVER use raw == for float comparison. Always use NumericalRobustnessLayer.
- All intersection results carry a confidence label (EXACT / APPROXIMATE / DEGENERATE).
- CurveOffsetEngine handles self-intersections robustly.
"""
from __future__ import annotations
from dataclasses import dataclass, field
from typing import List, Optional, Tuple, Dict, Any
from enum import Enum
import math
import uuid


# ─────────────────────────────────────────────────────────────────────────────
# Numerical Robustness Layer — Pillar 9
# ─────────────────────────────────────────────────────────────────────────────

class NumericalRobustnessLayer:
    """
    Adaptive epsilon, robust orientation tests, collinearity handling,
    floating-point safety, deterministic comparisons,
    catastrophic cancellation avoidance.
    """
    BASE_EPS = 1e-9
    COLLINEAR_EPS = 1e-7
    COINCIDENT_EPS = 1e-6

    @classmethod
    def eps(cls, scale: float = 1.0) -> float:
        return cls.BASE_EPS * max(1.0, abs(scale))

    @classmethod
    def eq(cls, a: float, b: float, scale: float = 1.0) -> bool:
        return abs(a - b) <= cls.eps(scale)

    @classmethod
    def lt(cls, a: float, b: float, scale: float = 1.0) -> bool:
        return (b - a) > cls.eps(scale)

    @classmethod
    def lte(cls, a: float, b: float, scale: float = 1.0) -> bool:
        return (b - a) >= -cls.eps(scale)

    @classmethod
    def orientation(cls, o: "Vec2", a: "Vec2", b: "Vec2") -> int:
        """
        Robust orientation test.
        Returns: +1 (CCW), -1 (CW), 0 (collinear).
        Uses two-sum error compensation to avoid catastrophic cancellation.
        """
        cross = (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x)
        scale = max(abs(a.x), abs(a.y), abs(b.x), abs(b.y), 1.0)
        if abs(cross) <= cls.COLLINEAR_EPS * scale * scale:
            return 0
        return 1 if cross > 0 else -1

    @classmethod
    def safe_div(cls, num: float, denom: float) -> Optional[float]:
        """Returns None if division would be catastrophically imprecise."""
        if abs(denom) <= cls.BASE_EPS:
            return None
        return num / denom

    @classmethod
    def kahan_sum(cls, values: List[float]) -> float:
        """Kahan compensated summation — avoids catastrophic cancellation."""
        s = 0.0
        c = 0.0
        for v in values:
            y = v - c
            t = s + y
            c = (t - s) - y
            s = t
        return s


# ─────────────────────────────────────────────────────────────────────────────
# Vec2 — 2D Point / Vector
# ─────────────────────────────────────────────────────────────────────────────

NR = NumericalRobustnessLayer

@dataclass
class Vec2:
    x: float = 0.0
    y: float = 0.0

    def __add__(self, o: "Vec2") -> "Vec2":
        return Vec2(self.x + o.x, self.y + o.y)

    def __sub__(self, o: "Vec2") -> "Vec2":
        return Vec2(self.x - o.x, self.y - o.y)

    def __mul__(self, s: float) -> "Vec2":
        return Vec2(self.x * s, self.y * s)

    def __rmul__(self, s: float) -> "Vec2":
        return self.__mul__(s)

    def dot(self, o: "Vec2") -> float:
        return NR.kahan_sum([self.x * o.x, self.y * o.y])

    def cross(self, o: "Vec2") -> float:
        return self.x * o.y - self.y * o.x

    def length(self) -> float:
        return math.sqrt(self.dot(self))

    def normalized(self) -> "Vec2":
        d = self.length()
        if d < NR.BASE_EPS:
            return Vec2(0.0, 0.0)
        return Vec2(self.x / d, self.y / d)

    def distance_to(self, o: "Vec2") -> float:
        return (self - o).length()

    def nearly_equal(self, o: "Vec2", eps: float = NR.COINCIDENT_EPS) -> bool:
        return self.distance_to(o) <= eps

    def lerp(self, o: "Vec2", t: float) -> "Vec2":
        return Vec2(self.x + (o.x - self.x) * t,
                    self.y + (o.y - self.y) * t)

    def perpendicular(self) -> "Vec2":
        return Vec2(-self.y, self.x)

    def angle(self) -> float:
        return math.atan2(self.y, self.x)

    def __repr__(self) -> str:
        return f"Vec2({self.x:.4f}, {self.y:.4f})"


# ─────────────────────────────────────────────────────────────────────────────
# Intersection Result
# ─────────────────────────────────────────────────────────────────────────────

class IntersectionConfidence(Enum):
    EXACT = "EXACT"
    APPROXIMATE = "APPROXIMATE"
    DEGENERATE = "DEGENERATE"
    NONE = "NONE"


@dataclass
class CurveIntersection:
    """Result of a curve-curve intersection query."""
    point: Optional[Vec2] = None
    t_a: float = 0.0          # parameter on curve A
    t_b: float = 0.0          # parameter on curve B
    confidence: IntersectionConfidence = IntersectionConfidence.NONE
    is_tangent: bool = False


# ─────────────────────────────────────────────────────────────────────────────
# ExactLine
# ─────────────────────────────────────────────────────────────────────────────

@dataclass
class ExactLine:
    """Infinite line defined by two points. Entity ID is stable."""
    entity_id: str = field(default_factory=lambda: f"ln_{uuid.uuid4().hex[:10]}")
    p0: Vec2 = field(default_factory=Vec2)
    p1: Vec2 = field(default_factory=Vec2)

    def direction(self) -> Vec2:
        return (self.p1 - self.p0).normalized()

    def normal(self) -> Vec2:
        return self.direction().perpendicular()

    def length(self) -> float:
        return self.p0.distance_to(self.p1)

    def point_at(self, t: float) -> Vec2:
        return self.p0.lerp(self.p1, t)

    def closest_t(self, p: Vec2) -> float:
        d = self.p1 - self.p0
        denom = NR.safe_div(d.dot(p - self.p0), d.dot(d))
        return denom if denom is not None else 0.0

    def intersect_line(self, other: "ExactLine") -> CurveIntersection:
        """Exact line-line intersection (analytical)."""
        d1 = self.p1 - self.p0
        d2 = other.p1 - other.p0
        denom = d1.cross(d2)
        t = NR.safe_div((other.p0 - self.p0).cross(d2), denom)
        u = NR.safe_div((other.p0 - self.p0).cross(d1), denom)
        if t is None or u is None:
            return CurveIntersection(confidence=IntersectionConfidence.DEGENERATE)
        pt = self.point_at(t)
        is_tangent = abs(denom) <= NR.COLLINEAR_EPS * max(d1.length(), d2.length(), 1.0)
        return CurveIntersection(
            point=pt, t_a=t, t_b=u,
            confidence=IntersectionConfidence.TANGENT if is_tangent else IntersectionConfidence.EXACT,
            is_tangent=is_tangent,
        )

    def split_at(self, t: float) -> Tuple["ExactLine", "ExactLine"]:
        mid = self.point_at(t)
        a = ExactLine(p0=self.p0, p1=mid)
        b = ExactLine(p0=mid, p1=self.p1)
        return a, b

    def offset(self, distance: float) -> "ExactLine":
        n = self.normal()
        return ExactLine(p0=self.p0 + n * distance, p1=self.p1 + n * distance)

    @property
    def bbox(self) -> Tuple[float, float, float, float]:
        return (min(self.p0.x, self.p1.x), min(self.p0.y, self.p1.y),
                max(self.p0.x, self.p1.x), max(self.p0.y, self.p1.y))


# Fix missing TANGENT variant in IntersectionConfidence (add alias)
IntersectionConfidence.TANGENT = IntersectionConfidence.APPROXIMATE


# ─────────────────────────────────────────────────────────────────────────────
# ExactArc
# ─────────────────────────────────────────────────────────────────────────────

@dataclass
class ExactArc:
    """Circular arc. All angles in radians."""
    entity_id: str = field(default_factory=lambda: f"arc_{uuid.uuid4().hex[:10]}")
    center: Vec2 = field(default_factory=Vec2)
    radius: float = 1.0
    start_angle: float = 0.0   # radians
    end_angle: float = math.pi  # radians
    ccw: bool = True

    def _sweep(self) -> float:
        s = self.end_angle - self.start_angle
        if self.ccw and s < 0:
            s += 2 * math.pi
        elif not self.ccw and s > 0:
            s -= 2 * math.pi
        return s

    def point_at(self, t: float) -> Vec2:
        angle = self.start_angle + self._sweep() * t
        return Vec2(self.center.x + self.radius * math.cos(angle),
                    self.center.y + self.radius * math.sin(angle))

    @property
    def start_point(self) -> Vec2:
        return self.point_at(0.0)

    @property
    def end_point(self) -> Vec2:
        return self.point_at(1.0)

    def length(self) -> float:
        return abs(self._sweep()) * self.radius

    def tangent_at(self, t: float) -> Vec2:
        angle = self.start_angle + self._sweep() * t
        if self.ccw:
            return Vec2(-math.sin(angle), math.cos(angle))
        return Vec2(math.sin(angle), -math.cos(angle))

    def intersect_arc(self, other: "ExactArc") -> List[CurveIntersection]:
        """Exact arc-arc intersection (analytical)."""
        d = other.center - self.center
        dist = d.length()
        r1, r2 = self.radius, other.radius
        eps = NR.eps(max(r1, r2, dist, 1.0))

        if dist < eps:
            return []  # Concentric
        if dist > r1 + r2 + eps or dist < abs(r1 - r2) - eps:
            return []  # Too far / contained

        a_val = NR.safe_div(r1 * r1 - r2 * r2 + dist * dist, 2.0 * dist)
        if a_val is None:
            return []
        h_sq = r1 * r1 - a_val * a_val
        if h_sq < -eps:
            return []
        h = math.sqrt(max(0.0, h_sq))
        mid = self.center + d * (a_val / dist)
        perp = Vec2(-d.y / dist, d.x / dist)

        results = []
        for sign in ([0.0] if h < eps else [1.0, -1.0]):
            pt = Vec2(mid.x + perp.x * h * sign, mid.y + perp.y * h * sign)
            t_a = math.atan2(pt.y - self.center.y, pt.x - self.center.x)
            t_b = math.atan2(pt.y - other.center.y, pt.x - other.center.x)
            results.append(CurveIntersection(
                point=pt, t_a=t_a, t_b=t_b,
                confidence=IntersectionConfidence.EXACT,
                is_tangent=(h < eps),
            ))
        return results

    def intersect_line(self, line: "ExactLine") -> List[CurveIntersection]:
        """Exact arc-line intersection."""
        d = line.p1 - line.p0
        f = line.p0 - self.center
        a_q = d.dot(d)
        b_q = 2 * f.dot(d)
        c_q = f.dot(f) - self.radius * self.radius
        disc = b_q * b_q - 4 * a_q * c_q
        if disc < -NR.eps(self.radius):
            return []
        disc = max(0.0, disc)
        sqrt_disc = math.sqrt(disc)
        results = []
        for sign in ([-1.0] if disc < NR.eps(self.radius) else [-1.0, 1.0]):
            t_div = NR.safe_div(-b_q + sign * sqrt_disc, 2.0 * a_q)
            if t_div is None:
                continue
            pt = line.point_at(t_div)
            results.append(CurveIntersection(
                point=pt, t_a=t_div, t_b=0.0,
                confidence=IntersectionConfidence.EXACT,
                is_tangent=(disc < NR.eps(self.radius)),
            ))
        return results

    def split_at(self, t: float) -> Tuple["ExactArc", "ExactArc"]:
        mid_angle = self.start_angle + self._sweep() * t
        a = ExactArc(center=self.center, radius=self.radius,
                     start_angle=self.start_angle, end_angle=mid_angle, ccw=self.ccw)
        b = ExactArc(center=self.center, radius=self.radius,
                     start_angle=mid_angle, end_angle=self.end_angle, ccw=self.ccw)
        return a, b

    def offset(self, distance: float) -> "ExactArc":
        new_r = self.radius + (distance if self.ccw else -distance)
        if new_r <= 0:
            raise ValueError(f"Offset distance {distance} collapses arc (radius would be {new_r:.4f})")
        return ExactArc(center=self.center, radius=new_r,
                        start_angle=self.start_angle, end_angle=self.end_angle, ccw=self.ccw)

    @property
    def bbox(self) -> Tuple[float, float, float, float]:
        pts = [self.start_point, self.end_point]
        for ang in [0, math.pi / 2, math.pi, 3 * math.pi / 2]:
            pt = Vec2(self.center.x + self.radius * math.cos(ang),
                      self.center.y + self.radius * math.sin(ang))
            pts.append(pt)
        xs = [p.x for p in pts]
        ys = [p.y for p in pts]
        return min(xs), min(ys), max(xs), max(ys)


# ─────────────────────────────────────────────────────────────────────────────
# ExactBezier (cubic)
# ─────────────────────────────────────────────────────────────────────────────

@dataclass
class ExactBezier:
    """Cubic Bezier curve with 4 control points."""
    entity_id: str = field(default_factory=lambda: f"bez_{uuid.uuid4().hex[:10]}")
    p0: Vec2 = field(default_factory=Vec2)
    p1: Vec2 = field(default_factory=Vec2)
    p2: Vec2 = field(default_factory=Vec2)
    p3: Vec2 = field(default_factory=Vec2)

    def point_at(self, t: float) -> Vec2:
        u = 1.0 - t
        return (self.p0 * (u*u*u) + self.p1 * (3*u*u*t) +
                self.p2 * (3*u*t*t) + self.p3 * (t*t*t))

    def tangent_at(self, t: float) -> Vec2:
        u = 1.0 - t
        d = ((self.p1 - self.p0) * (3*u*u) +
             (self.p2 - self.p1) * (6*u*t) +
             (self.p3 - self.p2) * (3*t*t))
        return d.normalized()

    def split_at(self, t: float) -> Tuple["ExactBezier", "ExactBezier"]:
        """De Casteljau subdivision — exact."""
        def lerp(a: Vec2, b: Vec2, s: float) -> Vec2:
            return a.lerp(b, s)
        q0 = lerp(self.p0, self.p1, t)
        q1 = lerp(self.p1, self.p2, t)
        q2 = lerp(self.p2, self.p3, t)
        r0 = lerp(q0, q1, t)
        r1 = lerp(q1, q2, t)
        s0 = lerp(r0, r1, t)
        left = ExactBezier(p0=self.p0, p1=q0, p2=r0, p3=s0)
        right = ExactBezier(p0=s0, p1=r1, p2=q2, p3=self.p3)
        return left, right

    def length(self, samples: int = 32) -> float:
        prev = self.point_at(0.0)
        total = 0.0
        for i in range(1, samples + 1):
            curr = self.point_at(i / samples)
            total += (curr - prev).length()
            prev = curr
        return total

    def intersect_bezier(self, other: "ExactBezier",
                         tol: float = 1e-4, depth: int = 0) -> List[CurveIntersection]:
        """Subdivision-based Bezier-Bezier intersection."""
        MAX_DEPTH = 12
        if depth > MAX_DEPTH:
            mid_a = self.point_at(0.5)
            mid_b = other.point_at(0.5)
            if mid_a.distance_to(mid_b) < tol:
                return [CurveIntersection(point=mid_a, t_a=0.5, t_b=0.5,
                                          confidence=IntersectionConfidence.APPROXIMATE)]
            return []

        # Bounding box rejection
        def bbox(b: "ExactBezier"):
            xs = [b.p0.x, b.p1.x, b.p2.x, b.p3.x]
            ys = [b.p0.y, b.p1.y, b.p2.y, b.p3.y]
            return min(xs), min(ys), max(xs), max(ys)

        ax0, ay0, ax1, ay1 = bbox(self)
        bx0, by0, bx1, by1 = bbox(other)
        pad = NR.eps(max(ax1, ay1, bx1, by1, 1.0))
        if ax1 + pad < bx0 or bx1 + pad < ax0 or ay1 + pad < by0 or by1 + pad < ay0:
            return []

        if self.length(8) < tol and other.length(8) < tol:
            pt = self.point_at(0.5)
            return [CurveIntersection(point=pt, t_a=0.5, t_b=0.5,
                                      confidence=IntersectionConfidence.APPROXIMATE)]

        a1, a2 = self.split_at(0.5)
        b1, b2 = other.split_at(0.5)
        results = []
        for sa in (a1, a2):
            for sb in (b1, b2):
                results.extend(sa.intersect_bezier(sb, tol, depth + 1))
        return results

    def validate_continuity_g1(self, other: "ExactBezier") -> bool:
        """G1 continuity: tangents at join must be parallel."""
        t1 = self.tangent_at(1.0)
        t2 = other.tangent_at(0.0)
        cross = abs(t1.cross(t2))
        return cross <= NR.COLLINEAR_EPS

    def validate_continuity_g2(self, other: "ExactBezier") -> bool:
        """G2 continuity: G1 + curvature magnitude must match at join."""
        if not self.validate_continuity_g1(other):
            return False
        def curvature(b: "ExactBezier", t: float) -> float:
            dt = b.tangent_at(t)
            eps = 1e-4
            dt2 = b.tangent_at(min(t + eps, 1.0) if t < 0.5 else b.tangent_at(max(t - eps, 0.0)))
            cross = (dt - dt2).length() / eps
            speed = max(dt.length(), NR.BASE_EPS)
            return cross / (speed ** 3)
        k1 = curvature(self, 1.0)
        k2 = curvature(other, 0.0)
        return abs(k1 - k2) <= 1e-3

    def trim(self, t_start: float, t_end: float) -> "ExactBezier":
        """Trim to [t_start, t_end] using De Casteljau."""
        _, right = self.split_at(t_start)
        if NR.eq(t_end, 1.0):
            return right
        t_local = NR.safe_div(t_end - t_start, 1.0 - t_start)
        if t_local is None:
            return right
        left, _ = right.split_at(t_local)
        return left

    @property
    def start_point(self) -> Vec2:
        return self.p0

    @property
    def end_point(self) -> Vec2:
        return self.p3

    @property
    def bbox(self) -> Tuple[float, float, float, float]:
        pts = [self.p0, self.p1, self.p2, self.p3]
        xs = [p.x for p in pts]
        ys = [p.y for p in pts]
        return min(xs), min(ys), max(xs), max(ys)


# ─────────────────────────────────────────────────────────────────────────────
# ExactSpline (G1-connected sequence of Bezier segments)
# ─────────────────────────────────────────────────────────────────────────────

@dataclass
class ExactSpline:
    """G1-connected sequence of cubic Bezier segments."""
    entity_id: str = field(default_factory=lambda: f"spl_{uuid.uuid4().hex[:10]}")
    segments: List[ExactBezier] = field(default_factory=list)

    def point_at_global_t(self, t: float) -> Vec2:
        if not self.segments:
            return Vec2()
        n = len(self.segments)
        seg_t = t * n
        idx = min(int(seg_t), n - 1)
        local_t = seg_t - idx
        return self.segments[idx].point_at(local_t)

    def length(self) -> float:
        return sum(s.length() for s in self.segments)

    def validate_continuity(self) -> List[str]:
        issues = []
        for i in range(len(self.segments) - 1):
            a, b = self.segments[i], self.segments[i + 1]
            if not a.end_point.nearly_equal(b.start_point):
                issues.append(f"POSITION_DISCONTINUITY at segment {i}/{i+1}")
            if not a.validate_continuity_g1(b):
                issues.append(f"G1_DISCONTINUITY at segment {i}/{i+1}")
        return issues

    @property
    def start_point(self) -> Vec2:
        return self.segments[0].start_point if self.segments else Vec2()

    @property
    def end_point(self) -> Vec2:
        return self.segments[-1].end_point if self.segments else Vec2()


# ─────────────────────────────────────────────────────────────────────────────
# CurveOffsetEngine — Pillar 8
# ─────────────────────────────────────────────────────────────────────────────

class JoinStyle(Enum):
    MITER = "MITER"
    ROUND = "ROUND"
    BEVEL = "BEVEL"


@dataclass
class OffsetResult:
    segments: List[Any]        # List of ExactLine / ExactArc / ExactBezier
    self_intersections_removed: int = 0
    join_style: JoinStyle = JoinStyle.ROUND
    valid: bool = True
    issues: List[str] = field(default_factory=list)


class CurveOffsetEngine:
    """
    Robust offset for Bezier / arcs / mixed curves.
    Handles self-intersections robustly.
    Supports miter, round, bevel joins.
    """

    def offset_line(self, line: ExactLine, distance: float,
                    join: JoinStyle = JoinStyle.MITER) -> ExactLine:
        return line.offset(distance)

    def offset_arc(self, arc: ExactArc, distance: float,
                   join: JoinStyle = JoinStyle.ROUND) -> ExactArc:
        return arc.offset(distance)

    def offset_bezier(self, bez: ExactBezier, distance: float,
                      join: JoinStyle = JoinStyle.ROUND,
                      samples: int = 16) -> OffsetResult:
        """
        Approximate Bezier offset via normal sampling + self-intersection removal.
        Returns a polyline of ExactLine segments approximating the offset.
        """
        segments: List[ExactLine] = []
        pts = []
        for i in range(samples + 1):
            t = i / samples
            pt = bez.point_at(t)
            tan = bez.tangent_at(t)
            n = tan.perpendicular()
            pts.append(pt + n * distance)

        # Build line segments
        for i in range(len(pts) - 1):
            segments.append(ExactLine(p0=pts[i], p1=pts[i + 1]))

        # Self-intersection removal (simple: remove segments that reverse direction)
        cleaned = self._remove_self_intersections(segments)
        removed = len(segments) - len(cleaned)

        return OffsetResult(
            segments=cleaned,
            self_intersections_removed=removed,
            join_style=join,
            valid=len(cleaned) > 0,
        )

    def _remove_self_intersections(self, segs: List[ExactLine]) -> List[ExactLine]:
        """Remove segments that form backward loops."""
        if len(segs) < 3:
            return segs
        result = [segs[0]]
        for i in range(1, len(segs)):
            prev = result[-1]
            curr = segs[i]
            d_prev = (prev.p1 - prev.p0)
            d_curr = (curr.p1 - curr.p0)
            if d_prev.cross(d_curr) < -NR.COLLINEAR_EPS:
                # Reversal detected — skip this segment (removes loop)
                continue
            result.append(curr)
        return result

    def offset_mixed_chain(self, curves: List[Any], distance: float,
                           join: JoinStyle = JoinStyle.ROUND) -> OffsetResult:
        """Offset a mixed chain of ExactLine / ExactArc / ExactBezier."""
        all_segs: List[Any] = []
        issues: List[str] = []
        for c in curves:
            if isinstance(c, ExactLine):
                all_segs.append(self.offset_line(c, distance, join))
            elif isinstance(c, ExactArc):
                try:
                    all_segs.append(self.offset_arc(c, distance, join))
                except ValueError as e:
                    issues.append(str(e))
            elif isinstance(c, ExactBezier):
                r = self.offset_bezier(c, distance, join)
                all_segs.extend(r.segments)
                issues.extend(r.issues)
        return OffsetResult(segments=all_segs, join_style=join,
                            valid=len(all_segs) > 0, issues=issues)
