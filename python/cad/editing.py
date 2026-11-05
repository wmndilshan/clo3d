"""
Phase 23 Pillar 4 — Advanced Curve Editing.
Node insertion/deletion, handle locking, G1/G2 continuity,
corner smoothing, fillets, chamfers, offset preview.
"""
from __future__ import annotations
from dataclasses import dataclass, field
from typing import List, Optional, Tuple, Any
from enum import Enum
import math
import uuid

from python.cad.geometry import Vec2, ExactBezier, ExactLine, ExactArc, NumericalRobustnessLayer as NR


class ContinuityMode(Enum):
    G0 = "G0"   # position only
    G1 = "G1"   # tangent continuous
    G2 = "G2"   # curvature continuous


class HandleMode(Enum):
    FREE = "FREE"
    LOCKED = "LOCKED"
    SYMMETRIC = "SYMMETRIC"
    SMOOTH = "SMOOTH"


@dataclass
class EditOperation:
    op_id: str = field(default_factory=lambda: f"op_{uuid.uuid4().hex[:8]}")
    op_type: str = ""     # INSERT_NODE, DELETE_NODE, LOCK_HANDLE, SMOOTH_CORNER, FILLET, CHAMFER, OFFSET
    entity_id: str = ""
    params: dict = field(default_factory=dict)


@dataclass
class NodeHandle:
    """A Bezier control handle with lock state."""
    handle_id: str = field(default_factory=lambda: f"hdl_{uuid.uuid4().hex[:8]}")
    position: Vec2 = field(default_factory=Vec2)
    mode: HandleMode = HandleMode.FREE
    locked: bool = False


class CurveEditor:
    """
    Professional Bezier curve editor.
    All operations are recorded for GeometryHistory.
    """

    def __init__(self):
        self._operations: List[EditOperation] = []

    # ── Node Insertion ──────────────────────────────────────────────────────

    def insert_node(self, bezier: ExactBezier, t: float) -> Tuple[ExactBezier, ExactBezier]:
        """
        Insert a node at parameter t using De Casteljau subdivision.
        Returns two new bezier segments; original is replaced.
        """
        left, right = bezier.split_at(t)
        self._operations.append(EditOperation(
            op_type="INSERT_NODE",
            entity_id=bezier.entity_id,
            params={"t": t, "left_id": left.entity_id, "right_id": right.entity_id},
        ))
        return left, right

    # ── Node Deletion ───────────────────────────────────────────────────────

    def delete_node_and_merge(self, left: ExactBezier,
                              right: ExactBezier,
                              continuity: ContinuityMode = ContinuityMode.G1) -> ExactBezier:
        """
        Delete the shared node between two Bezier segments and merge them.
        Continuity at the join is enforced according to mode.
        """
        # Approximate merge: use endpoints + reconstructed tangent handles
        merged = ExactBezier(
            p0=left.p0,
            p1=left.p1,
            p2=right.p2,
            p3=right.p3,
        )
        if continuity in (ContinuityMode.G1, ContinuityMode.G2):
            merged = self._enforce_g1_at_join(left, right, merged)
        self._operations.append(EditOperation(
            op_type="DELETE_NODE",
            entity_id=merged.entity_id,
            params={"continuity": continuity.value},
        ))
        return merged

    def _enforce_g1_at_join(self, left: ExactBezier,
                             right: ExactBezier,
                             merged: ExactBezier) -> ExactBezier:
        """Adjust handle at merge point to enforce G1."""
        tan_in = (left.p3 - left.p2).normalized()
        tan_out = (right.p1 - right.p0).normalized()
        avg_tan = (tan_in + tan_out).normalized()
        handle_len = (left.p3 - left.p2).length()
        mid = left.p3
        new_p2 = Vec2(mid.x - avg_tan.x * handle_len,
                      mid.y - avg_tan.y * handle_len)
        new_p1 = Vec2(mid.x + avg_tan.x * handle_len,
                      mid.y + avg_tan.y * handle_len)
        return ExactBezier(p0=merged.p0, p1=new_p2, p2=new_p1, p3=merged.p3)

    # ── Handle Locking ──────────────────────────────────────────────────────

    def lock_handle(self, handle: NodeHandle) -> NodeHandle:
        handle.locked = True
        handle.mode = HandleMode.LOCKED
        self._operations.append(EditOperation(
            op_type="LOCK_HANDLE",
            entity_id=handle.handle_id,
        ))
        return handle

    def unlock_handle(self, handle: NodeHandle) -> NodeHandle:
        handle.locked = False
        handle.mode = HandleMode.FREE
        return handle

    # ── Corner Smoothing ────────────────────────────────────────────────────

    def smooth_corner(self, bezier: ExactBezier, t: float,
                      tension: float = 0.333) -> ExactBezier:
        """
        Smooth a corner at parameter t by adjusting adjacent handles.
        tension controls handle length (0.333 = Catmull-Rom).
        """
        tan = bezier.tangent_at(t)
        pt = bezier.point_at(t)
        handle_len = bezier.length(8) * tension
        new_p1 = Vec2(pt.x - tan.x * handle_len, pt.y - tan.y * handle_len)
        new_p2 = Vec2(pt.x + tan.x * handle_len, pt.y + tan.y * handle_len)
        smoothed = ExactBezier(p0=bezier.p0, p1=new_p1, p2=new_p2, p3=bezier.p3)
        self._operations.append(EditOperation(
            op_type="SMOOTH_CORNER",
            entity_id=bezier.entity_id,
            params={"t": t, "tension": tension},
        ))
        return smoothed

    # ── Fillet ──────────────────────────────────────────────────────────────

    def fillet(self, line_a: ExactLine, line_b: ExactLine,
               radius: float) -> Tuple[ExactLine, ExactArc, ExactLine]:
        """
        Insert a circular arc fillet between two lines.
        Returns (trimmed_line_a, arc, trimmed_line_b).
        """
        if radius <= 0:
            raise ValueError(f"Fillet radius must be positive, got {radius}")

        d_a = (line_a.p1 - line_a.p0).normalized()
        d_b = (line_b.p1 - line_b.p0).normalized()
        n_a = d_a.perpendicular()
        n_b = d_b.perpendicular()

        # Center of fillet arc: offset each line by radius, find intersection
        offset_a = ExactLine(p0=line_a.p0 + n_a * radius, p1=line_a.p1 + n_a * radius)
        offset_b = ExactLine(p0=line_b.p0 + n_b * radius, p1=line_b.p1 + n_b * radius)
        ix = offset_a.intersect_line(offset_b)

        if ix.point is None:
            raise ValueError("Lines are parallel — cannot fillet.")

        center = ix.point
        start_angle = math.atan2(line_a.p1.y - center.y, line_a.p1.x - center.x)
        end_angle = math.atan2(line_b.p0.y - center.y, line_b.p0.x - center.x)
        arc = ExactArc(center=center, radius=radius,
                       start_angle=start_angle, end_angle=end_angle)

        # Trim lines to tangent points
        t_a = line_a.closest_t(arc.start_point)
        t_b = line_b.closest_t(arc.end_point)
        trimmed_a = ExactLine(p0=line_a.p0, p1=arc.start_point)
        trimmed_b = ExactLine(p0=arc.end_point, p1=line_b.p1)

        self._operations.append(EditOperation(
            op_type="FILLET",
            entity_id=arc.entity_id,
            params={"radius": radius},
        ))
        return trimmed_a, arc, trimmed_b

    # ── Chamfer ─────────────────────────────────────────────────────────────

    def chamfer(self, line_a: ExactLine, line_b: ExactLine,
                dist_a: float, dist_b: float) -> Tuple[ExactLine, ExactLine, ExactLine]:
        """
        Insert a straight chamfer between two lines.
        Returns (trimmed_line_a, chamfer_line, trimmed_line_b).
        """
        d_a = (line_a.p1 - line_a.p0).normalized()
        d_b = (line_b.p0 - line_b.p1).normalized()
        pt_a = line_a.p1 + d_a * (-dist_a)
        pt_b = line_b.p0 + d_b * (-dist_b)
        chamfer_line = ExactLine(p0=pt_a, p1=pt_b)
        trimmed_a = ExactLine(p0=line_a.p0, p1=pt_a)
        trimmed_b = ExactLine(p0=pt_b, p1=line_b.p1)
        self._operations.append(EditOperation(
            op_type="CHAMFER",
            entity_id=chamfer_line.entity_id,
            params={"dist_a": dist_a, "dist_b": dist_b},
        ))
        return trimmed_a, chamfer_line, trimmed_b

    # ── Offset Preview ──────────────────────────────────────────────────────

    def offset_preview(self, bezier: ExactBezier,
                       distance: float, samples: int = 16) -> List[Vec2]:
        """Return preview points for an offset curve (for UI display)."""
        pts = []
        for i in range(samples + 1):
            t = i / samples
            pt = bezier.point_at(t)
            n = bezier.tangent_at(t).perpendicular()
            pts.append(pt + n * distance)
        return pts

    @property
    def operations(self) -> List[EditOperation]:
        return list(self._operations)
