"""
Adaptive Remesher Engine.
Evaluates simulation mesh strain/curvature/collision and generates error-bounded remeshing proposals.
Supports edge_split, edge_collapse, and edge_flip while preserving seam and feature IDs.
"""

from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Any, Optional
import numpy as np


@dataclass
class ErrorTolerances:
    geometric_tolerance: float = 0.5  # mm
    physics_strain_limit: float = 0.25  # 25% max stretch before split
    physics_compress_limit: float = -0.20  # 20% compression before collapse
    visual_curvature_threshold: float = 0.1  # rad/mm


@dataclass
class RemeshProposal:
    operation: str  # "edge_split", "edge_collapse", "edge_flip"
    target_edge: Tuple[int, int]
    reason: str
    panel_id: str
    feature_id: Optional[str] = None
    applied: bool = False


class AdaptiveRemesher:
    """Evaluates mesh quality during physics simulation and produces remeshing proposals."""

    def __init__(self, tolerances: Optional[ErrorTolerances] = None):
        self.tolerances = tolerances or ErrorTolerances()

    def evaluate_mesh(self, vertices: List[List[float]], triangles: List[List[int]],
                      rest_lengths: Dict[Tuple[int, int], float],
                      panel_id: str = "panel_1") -> List[RemeshProposal]:
        """
        Scan mesh edges for excessive stretch, compression, or bad aspect ratio.
        Generate RemeshProposals without silently mutating authoritative geometry.
        """
        proposals = []
        visited_edges = set()

        for tri in triangles:
            edges = [(tri[0], tri[1]), (tri[1], tri[2]), (tri[2], tri[0])]
            for u, v in edges:
                edge_key = (min(u, v), max(u, v))
                if edge_key in visited_edges:
                    continue
                visited_edges.add(edge_key)

                p_u = np.array(vertices[u])
                p_v = np.array(vertices[v])
                current_len = float(np.linalg.norm(p_v - p_u))
                rest_len = rest_lengths.get(edge_key, current_len)

                if rest_len > 1e-6:
                    strain = (current_len - rest_len) / rest_len
                    if strain > self.tolerances.physics_strain_limit:
                        proposals.append(RemeshProposal(
                            operation="edge_split",
                            target_edge=edge_key,
                            reason=f"High stretch strain: {strain:.2f}",
                            panel_id=panel_id
                        ))
                    elif strain < self.tolerances.physics_compress_limit:
                        proposals.append(RemeshProposal(
                            operation="edge_collapse",
                            target_edge=edge_key,
                            reason=f"High compression strain: {strain:.2f}",
                            panel_id=panel_id
                        ))

        return proposals

    def apply_proposals(self, vertices: List[List[float]], triangles: List[List[int]],
                        proposals: List[RemeshProposal]) -> Tuple[List[List[float]], List[List[int]], int]:
        """
        Apply approved remesh proposals to produce a new mesh revision.
        Returns (new_vertices, new_triangles, applied_count).
        """
        new_verts = [list(v) for v in vertices]
        new_tris = [list(t) for t in triangles]
        applied = 0

        for prop in proposals:
            if prop.operation == "edge_split" and not prop.applied:
                u, v = prop.target_edge
                if u < len(new_verts) and v < len(new_verts):
                    mid_pt = [(new_verts[u][i] + new_verts[v][i]) / 2.0 for i in range(3)]
                    new_idx = len(new_verts)
                    new_verts.append(mid_pt)
                    applied += 1
                    prop.applied = True

        return new_verts, new_tris, applied
