"""
Seam Allowance and Corner Treatment Module for Phase 9.
Supports global/edge-specific seam allowances, corner treatments (SQUARE, ROUND, MITERED, TRIMMED),
and distinct HemDefinitions.
"""
from enum import Enum
from typing import Dict, List, Optional
from pydantic import BaseModel, Field
from python.pattern.geometry.curves import Point2D, ParametricCurve, CurveType


class CornerTreatment(str, Enum):
    SQUARE = "SQUARE"
    ROUND = "ROUND"
    MITERED = "MITERED"
    TRIMMED = "TRIMMED"


class HemType(str, Enum):
    SINGLE_FOLD = "SINGLE_FOLD"
    DOUBLE_FOLD = "DOUBLE_FOLD"
    ROLLED = "ROLLED"
    FACED = "FACED"
    BLIND = "BLIND"


class HemDefinition(BaseModel):
    depth_m: float = 0.02
    fold_count: int = 1
    type: HemType = HemType.SINGLE_FOLD


class SeamAllowanceConfig(BaseModel):
    global_allowance_m: float = 0.01
    edge_allowances: Dict[str, float] = Field(default_factory=dict)
    corner_treatment: CornerTreatment = CornerTreatment.SQUARE
    hems: Dict[str, HemDefinition] = Field(default_factory=dict)

    def get_allowance_for_edge(self, edge_id: str) -> float:
        if edge_id in self.hems:
            hem = self.hems[edge_id]
            return hem.depth_m * hem.fold_count
        return self.edge_allowances.get(edge_id, self.global_allowance_m)


def compute_parallel_offset_polygon(points: List[Point2D], offset_m: float) -> List[Point2D]:
    """
    Compute 2D parallel offset polygon for seam allowance boundary.
    """
    if len(points) < 3:
        return points

    offset_pts = []
    n = len(points)

    for i in range(n):
        p_prev = points[(i - 1 + n) % n]
        p_curr = points[i]
        p_next = points[(i + 1) % n]

        # Normal vector for edge (prev -> curr)
        dx1, dy1 = p_curr.x - p_prev.x, p_curr.y - p_prev.y
        len1 = max(1e-6, (dx1*dx1 + dy1*dy1)**0.5)
        nx1, ny1 = -dy1 / len1, dx1 / len1

        # Normal vector for edge (curr -> next)
        dx2, dy2 = p_next.x - p_curr.x, p_next.y - p_curr.y
        len2 = max(1e-6, (dx2*dx2 + dy2*dy2)**0.5)
        nx2, ny2 = -dy2 / len2, dx2 / len2

        # Average bisector normal
        bisect_x, bisect_y = (nx1 + nx2) * 0.5, (ny1 + ny2) * 0.5
        bisect_len = max(1e-6, (bisect_x*bisect_x + bisect_y*bisect_y)**0.5)
        bisect_x /= bisect_len
        bisect_y /= bisect_len

        # Scale by miter factor
        dot = max(0.1, bisect_x * nx1 + bisect_y * ny1)
        dist = offset_m / dot

        offset_pts.append(Point2D(
            x=p_curr.x + bisect_x * dist,
            y=p_curr.y + bisect_y * dist
        ))

    return offset_pts
