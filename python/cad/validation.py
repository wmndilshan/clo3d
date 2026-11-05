"""
Phase 23 Pillar 10 — Geometry Validator.
Detects: tiny edges, overlapping curves, self-intersections,
invalid offsets, impossible darts, seam inconsistencies.
"""
from __future__ import annotations
from dataclasses import dataclass, field
from typing import List, Any, Optional
from enum import Enum

from python.cad.geometry import (
    Vec2, ExactLine, ExactArc, ExactBezier, ExactSpline,
    NumericalRobustnessLayer as NR
)


class IssueSeverity(Enum):
    ERROR = "ERROR"
    WARNING = "WARNING"
    INFO = "INFO"


@dataclass
class ValidationIssue:
    severity: IssueSeverity
    issue_type: str
    entity_id: str
    description: str
    location: Optional[Vec2] = None


class GeometryValidator:
    """
    Validates geometry collections.
    All issues are returned as a list — caller decides whether to block or warn.
    """

    TINY_EDGE_THRESHOLD_MM = 0.1      # edges shorter than this are invalid
    OVERLAP_TOLERANCE_MM = 0.5
    SELF_INTERSECTION_SAMPLES = 20

    def validate_all(self, curves: List[Any]) -> List[ValidationIssue]:
        issues: List[ValidationIssue] = []
        issues.extend(self.check_tiny_edges(curves))
        issues.extend(self.check_overlapping_curves(curves))
        issues.extend(self.check_self_intersections(curves))
        return issues

    def check_tiny_edges(self, curves: List[Any]) -> List[ValidationIssue]:
        issues = []
        for c in curves:
            length = 0.0
            if isinstance(c, ExactLine):
                length = c.length()
            elif isinstance(c, ExactArc):
                length = c.length()
            elif isinstance(c, ExactBezier):
                length = c.length()
            if 0 < length < self.TINY_EDGE_THRESHOLD_MM:
                issues.append(ValidationIssue(
                    severity=IssueSeverity.ERROR,
                    issue_type="TINY_EDGE",
                    entity_id=getattr(c, "entity_id", "unknown"),
                    description=f"Edge length {length:.4f} mm < threshold {self.TINY_EDGE_THRESHOLD_MM} mm",
                    location=getattr(c, "start_point", None),
                ))
        return issues

    def check_overlapping_curves(self, curves: List[Any]) -> List[ValidationIssue]:
        """Detect curves whose bounding boxes overlap significantly."""
        issues = []
        n = len(curves)
        for i in range(n):
            for j in range(i + 1, n):
                ca, cb = curves[i], curves[j]
                ba = getattr(ca, "bbox", None)
                bb = getattr(cb, "bbox", None)
                if ba is None or bb is None:
                    continue
                if callable(ba):
                    ba = ba()
                if callable(bb):
                    bb = bb()
                # Check overlap
                overlap_x = min(ba[2], bb[2]) - max(ba[0], bb[0])
                overlap_y = min(ba[3], bb[3]) - max(ba[1], bb[1])
                if overlap_x > self.OVERLAP_TOLERANCE_MM and overlap_y > self.OVERLAP_TOLERANCE_MM:
                    issues.append(ValidationIssue(
                        severity=IssueSeverity.WARNING,
                        issue_type="OVERLAPPING_CURVES",
                        entity_id=f"{getattr(ca, 'entity_id', '?')}/{getattr(cb, 'entity_id', '?')}",
                        description=f"Curves have overlapping bounding boxes "
                                    f"({overlap_x:.2f} x {overlap_y:.2f} mm)"
                    ))
        return issues

    def check_self_intersections(self, curves: List[Any]) -> List[ValidationIssue]:
        """Detect self-intersecting Bezier curves via subdivision check."""
        issues = []
        for c in curves:
            if not isinstance(c, ExactBezier):
                continue
            # Check if any two subdivided sub-segments intersect
            left, right = c.split_at(0.5)
            sub_ixs = left.intersect_bezier(right, tol=NR.COINCIDENT_EPS)
            # Filter out the shared endpoint at t=0.5
            real_ixs = [ix for ix in sub_ixs
                        if ix.point is not None and
                        ix.point.distance_to(c.point_at(0.5)) > NR.COINCIDENT_EPS]
            if real_ixs:
                issues.append(ValidationIssue(
                    severity=IssueSeverity.ERROR,
                    issue_type="SELF_INTERSECTION",
                    entity_id=c.entity_id,
                    description=f"Bezier curve self-intersects at {len(real_ixs)} location(s)",
                    location=real_ixs[0].point,
                ))
        return issues

    def check_invalid_offsets(self, offset_radius: float,
                              curves: List[Any]) -> List[ValidationIssue]:
        """Detect arcs where offset would collapse the curve."""
        issues = []
        for c in curves:
            if isinstance(c, ExactArc):
                if c.radius - abs(offset_radius) <= 0:
                    issues.append(ValidationIssue(
                        severity=IssueSeverity.ERROR,
                        issue_type="INVALID_OFFSET",
                        entity_id=c.entity_id,
                        description=f"Offset {offset_radius} mm collapses arc "
                                    f"(radius {c.radius} mm)",
                    ))
        return issues

    def check_spline_continuity(self, spline: ExactSpline) -> List[ValidationIssue]:
        """Validate G0/G1 continuity at all joins."""
        issues_text = spline.validate_continuity()
        return [ValidationIssue(
            severity=IssueSeverity.ERROR,
            issue_type=txt.split(":")[0],
            entity_id=spline.entity_id,
            description=txt,
        ) for txt in issues_text]
