"""
PBD/XPBD Sewing and Bending Physics Constraints for Phase 9.
Implements arc-length parameterization edge resampling, EasingProfile distribution,
and dihedral angle bending constraints for fabric folds and pleats.
"""
from enum import Enum
from typing import List, Tuple, Optional
from pydantic import BaseModel, Field


class ConstraintPriority(int, Enum):
    DISTANCE    = 1
    SEWING      = 2
    COLLISION   = 3
    BENDING     = 4


class PBDSewingConstraint(BaseModel):
    id: str
    source_panel: str
    source_edge: str
    target_panel: str
    target_edge: str
    stiffness: float = 0.95
    compliance: float = 1e-6 # XPBD Compliance parameter
    rest_distance: float = 0.0
    source_vertices: List[int] = Field(default_factory=list)
    target_vertices: List[int] = Field(default_factory=list)
    correspondence_weights: List[Tuple[float, float]] = Field(default_factory=list)
    priority: ConstraintPriority = ConstraintPriority.SEWING

    def generate_resampled_correspondence(
        self,
        src_arc_lengths: List[float],
        tgt_arc_lengths: List[float]
    ) -> List[Tuple[int, int, float]]:
        """
        Map vertices on source edge to target edge via arc-length parameterization [0, 1].
        Does NOT require identical vertex counts.
        """
        correspondences = []
        if not src_arc_lengths or not tgt_arc_lengths:
            return correspondences

        total_src = max(1e-6, src_arc_lengths[-1])
        total_tgt = max(1e-6, tgt_arc_lengths[-1])

        for i, s_len in enumerate(src_arc_lengths):
            s_t = s_len / total_src
            # Find closest corresponding target segment
            best_j = 0
            min_diff = 1e9
            for j, t_len in enumerate(tgt_arc_lengths):
                t_t = t_len / total_tgt
                diff = abs(s_t - t_t)
                if diff < min_diff:
                    min_diff = diff
                    best_j = j
            correspondences.append((i, best_j, s_t))
        return correspondences


class PBDBendingConstraint(BaseModel):
    id: str
    vertex_0: int
    vertex_1: int
    vertex_2: int # Shared edge v0-v1 with opposite vertices v2, v3
    vertex_3: int
    rest_angle_rad: float = 0.0
    stiffness: float = 0.1
    compliance: float = 1e-4

    def is_fold_line(self) -> bool:
        return abs(self.rest_angle_rad) > 0.1
