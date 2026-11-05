"""
Phase 23 Pillar 7 — Professional Pattern Editing Tools.
Rotate around pivot, align, distribute, mirror, duplicate-linked,
multi-select editing, snapping.
Snap targets: endpoints, midpoints, intersections, tangents, grid, grainline.
"""
from __future__ import annotations
from dataclasses import dataclass, field
from typing import List, Optional, Dict, Any, Tuple
from enum import Enum
import math
import uuid

from python.cad.geometry import Vec2, ExactLine, ExactArc, ExactBezier, NumericalRobustnessLayer as NR
from python.cad.boolean import Panel


class SnapTarget(Enum):
    ENDPOINT = "ENDPOINT"
    MIDPOINT = "MIDPOINT"
    INTERSECTION = "INTERSECTION"
    TANGENT = "TANGENT"
    GRID = "GRID"
    GRAINLINE = "GRAINLINE"


@dataclass
class SnapResult:
    snapped: bool = False
    point: Optional[Vec2] = None
    target_type: Optional[SnapTarget] = None
    entity_id: Optional[str] = None
    distance: float = float("inf")


@dataclass
class AlignAxis(Enum):
    LEFT = "LEFT"
    CENTER_H = "CENTER_H"
    RIGHT = "RIGHT"
    TOP = "TOP"
    CENTER_V = "CENTER_V"
    BOTTOM = "BOTTOM"


class PatternToolbox:
    """
    Professional interactive pattern tools.
    All operations preserve panel metadata.
    """

    # ── Rotate ─────────────────────────────────────────────────────────────

    def rotate(self, panel: Panel, pivot: Vec2, angle_rad: float) -> Panel:
        """Rotate panel around pivot. Angle in radians."""
        cos_a = math.cos(angle_rad)
        sin_a = math.sin(angle_rad)
        new_verts = []
        for v in panel.vertices:
            dx = v.x - pivot.x
            dy = v.y - pivot.y
            new_verts.append(Vec2(
                pivot.x + dx * cos_a - dy * sin_a,
                pivot.y + dx * sin_a + dy * cos_a,
            ))
        return Panel(vertices=new_verts,
                     metadata={**panel.metadata, "rotated_by_rad": angle_rad})

    # ── Align ───────────────────────────────────────────────────────────────

    def align(self, panels: List[Panel], axis: str) -> List[Panel]:
        """Align panels along given axis (LEFT, CENTER_H, RIGHT, TOP, CENTER_V, BOTTOM)."""
        if not panels:
            return panels
        bboxes = [p.bbox() for p in panels]

        if axis == "LEFT":
            target_x = min(b[0] for b in bboxes)
            return [self._translate(p, Vec2(target_x - b[0], 0))
                    for p, b in zip(panels, bboxes)]
        elif axis == "RIGHT":
            target_x = max(b[2] for b in bboxes)
            return [self._translate(p, Vec2(target_x - b[2], 0))
                    for p, b in zip(panels, bboxes)]
        elif axis == "CENTER_H":
            target_x = sum((b[0] + b[2]) / 2 for b in bboxes) / len(bboxes)
            return [self._translate(p, Vec2(target_x - (b[0] + b[2]) / 2, 0))
                    for p, b in zip(panels, bboxes)]
        elif axis == "TOP":
            target_y = min(b[1] for b in bboxes)
            return [self._translate(p, Vec2(0, target_y - b[1]))
                    for p, b in zip(panels, bboxes)]
        elif axis == "BOTTOM":
            target_y = max(b[3] for b in bboxes)
            return [self._translate(p, Vec2(0, target_y - b[3]))
                    for p, b in zip(panels, bboxes)]
        elif axis == "CENTER_V":
            target_y = sum((b[1] + b[3]) / 2 for b in bboxes) / len(bboxes)
            return [self._translate(p, Vec2(0, target_y - (b[1] + b[3]) / 2))
                    for p, b in zip(panels, bboxes)]
        return panels

    # ── Distribute ──────────────────────────────────────────────────────────

    def distribute(self, panels: List[Panel], axis: str = "H") -> List[Panel]:
        """Evenly distribute panels horizontally or vertically."""
        if len(panels) < 3:
            return panels
        bboxes = [p.bbox() for p in panels]
        if axis == "H":
            panels_sorted = sorted(zip(panels, bboxes), key=lambda x: x[1][0])
            total_width = sum(b[2] - b[0] for _, b in panels_sorted)
            total_span = panels_sorted[-1][1][2] - panels_sorted[0][1][0]
            gap = (total_span - total_width) / (len(panels) - 1)
            result = []
            x = panels_sorted[0][1][0]
            for p, b in panels_sorted:
                result.append(self._translate(p, Vec2(x - b[0], 0)))
                x += (b[2] - b[0]) + gap
            return result
        else:  # V
            panels_sorted = sorted(zip(panels, bboxes), key=lambda x: x[1][1])
            total_height = sum(b[3] - b[1] for _, b in panels_sorted)
            total_span = panels_sorted[-1][1][3] - panels_sorted[0][1][1]
            gap = (total_span - total_height) / (len(panels) - 1)
            result = []
            y = panels_sorted[0][1][1]
            for p, b in panels_sorted:
                result.append(self._translate(p, Vec2(0, y - b[1])))
                y += (b[3] - b[1]) + gap
            return result

    # ── Mirror ──────────────────────────────────────────────────────────────

    def mirror(self, panel: Panel, axis: str = "V",
               axis_x: float = 0.0, axis_y: float = 0.0) -> Panel:
        """Mirror a panel. axis='V' mirrors vertically, 'H' horizontally."""
        new_verts = []
        for v in panel.vertices:
            if axis == "V":
                new_verts.append(Vec2(2 * axis_x - v.x, v.y))
            else:
                new_verts.append(Vec2(v.x, 2 * axis_y - v.y))
        return Panel(vertices=list(reversed(new_verts)),  # reverse for correct winding
                     metadata={**panel.metadata, "mirrored": axis})

    # ── Duplicate Linked ─────────────────────────────────────────────────────

    def duplicate_linked(self, panel: Panel,
                         offset: Optional[Vec2] = None) -> Panel:
        """
        Create a linked duplicate — changes to original propagate to the copy.
        In this implementation, 'linked' is tracked via metadata reference.
        """
        off = offset or Vec2(10.0, 0.0)
        dup = Panel(
            vertices=[Vec2(v.x + off.x, v.y + off.y) for v in panel.vertices],
            metadata={**panel.metadata,
                      "linked_source_id": panel.panel_id,
                      "is_linked_copy": True},
        )
        return dup

    # ── Translate (internal) ─────────────────────────────────────────────────

    def _translate(self, panel: Panel, delta: Vec2) -> Panel:
        return Panel(
            vertices=[Vec2(v.x + delta.x, v.y + delta.y) for v in panel.vertices],
            metadata=dict(panel.metadata),
        )

    # ── Snapping ─────────────────────────────────────────────────────────────

    def snap(self, cursor: Vec2,
             snap_targets: List[Tuple[Vec2, SnapTarget, str]],
             radius: float = 5.0,
             grid_size: float = 5.0,
             grainline: Optional[ExactLine] = None,
             active_types: Optional[List[SnapTarget]] = None) -> SnapResult:
        """
        Find the nearest snap candidate within radius.
        snap_targets: list of (point, SnapTarget type, entity_id).
        """
        if active_types is None:
            active_types = list(SnapTarget)

        best = SnapResult()

        # Grid snap
        if SnapTarget.GRID in active_types:
            gx = round(cursor.x / grid_size) * grid_size
            gy = round(cursor.y / grid_size) * grid_size
            gpt = Vec2(gx, gy)
            dist = cursor.distance_to(gpt)
            if dist < radius and dist < best.distance:
                best = SnapResult(True, gpt, SnapTarget.GRID, "grid", dist)

        # Grainline snap
        if SnapTarget.GRAINLINE in active_types and grainline is not None:
            t = grainline.closest_t(cursor)
            gpt = grainline.point_at(max(0.0, min(1.0, t)))
            dist = cursor.distance_to(gpt)
            if dist < radius and dist < best.distance:
                best = SnapResult(True, gpt, SnapTarget.GRAINLINE, grainline.entity_id, dist)

        # Geometry snap targets
        for pt, snap_type, eid in snap_targets:
            if snap_type not in active_types:
                continue
            dist = cursor.distance_to(pt)
            if dist < radius and dist < best.distance:
                best = SnapResult(True, pt, snap_type, eid, dist)

        return best

    def build_snap_targets(self, curves: List[Any]) -> List[Tuple[Vec2, SnapTarget, str]]:
        """Build snap target list from a list of curves."""
        targets: List[Tuple[Vec2, SnapTarget, str]] = []
        for c in curves:
            if isinstance(c, (ExactLine, ExactBezier, ExactArc)):
                targets.append((c.start_point, SnapTarget.ENDPOINT, c.entity_id))
                targets.append((c.end_point, SnapTarget.ENDPOINT, c.entity_id))
                # Midpoint
                mid = c.point_at(0.5) if hasattr(c, "point_at") else Vec2()
                targets.append((mid, SnapTarget.MIDPOINT, c.entity_id))
        return targets
