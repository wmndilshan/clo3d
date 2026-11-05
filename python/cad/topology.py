"""
Phase 23 Pillar 2 — Robust Topology.
Persistent topological entities (Vertex, Edge, Face, Seam, Dart).
All IDs are stable UUIDs that survive editing.
TopologyGraph: Euler characteristic, duplicate/dangling/inverted/non-manifold detection.
"""
from __future__ import annotations
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Set, Any
import uuid


def _new_id(prefix: str) -> str:
    return f"{prefix}_{uuid.uuid4().hex[:10]}"


@dataclass
class Vertex:
    vertex_id: str = field(default_factory=lambda: _new_id("vtx"))
    x: float = 0.0
    y: float = 0.0
    metadata: Dict[str, Any] = field(default_factory=dict)


@dataclass
class Edge:
    edge_id: str = field(default_factory=lambda: _new_id("edg"))
    start_vertex_id: str = ""
    end_vertex_id: str = ""
    face_ids: List[str] = field(default_factory=list)   # faces sharing this edge
    is_seam: bool = False
    metadata: Dict[str, Any] = field(default_factory=dict)

    @property
    def is_boundary(self) -> bool:
        return len(self.face_ids) == 1

    @property
    def is_manifold(self) -> bool:
        return len(self.face_ids) <= 2

    @property
    def is_dangling(self) -> bool:
        return len(self.face_ids) == 0


@dataclass
class Face:
    face_id: str = field(default_factory=lambda: _new_id("fce"))
    edge_ids: List[str] = field(default_factory=list)   # ordered loop
    is_inverted: bool = False
    area: float = 0.0
    metadata: Dict[str, Any] = field(default_factory=dict)


@dataclass
class Seam:
    seam_id: str = field(default_factory=lambda: _new_id("sem"))
    edge_a_id: str = ""
    edge_b_id: str = ""
    offset_a: float = 0.0
    offset_b: float = 0.0
    metadata: Dict[str, Any] = field(default_factory=dict)


@dataclass
class Dart:
    """Half-edge in a half-edge mesh structure."""
    dart_id: str = field(default_factory=lambda: _new_id("drt"))
    edge_id: str = ""
    vertex_id: str = ""
    face_id: str = ""
    next_dart_id: Optional[str] = None
    twin_dart_id: Optional[str] = None


@dataclass
class TopologyIssue:
    issue_type: str   # DUPLICATE_EDGE, DANGLING_EDGE, INVERTED_LOOP, NON_MANIFOLD
    entity_id: str
    description: str


class TopologyGraph:
    """
    Persistent topological graph.
    IDs are stable — survive all edit operations.
    """

    def __init__(self):
        self._vertices: Dict[str, Vertex] = {}
        self._edges: Dict[str, Edge] = {}
        self._faces: Dict[str, Face] = {}
        self._seams: Dict[str, Seam] = {}
        self._darts: Dict[str, Dart] = {}

    # ── Vertex ─────────────────────────────────────────────────────────────

    def add_vertex(self, x: float, y: float,
                   metadata: Optional[Dict] = None) -> Vertex:
        v = Vertex(x=x, y=y, metadata=metadata or {})
        self._vertices[v.vertex_id] = v
        return v

    def get_vertex(self, vid: str) -> Vertex:
        v = self._vertices.get(vid)
        if not v:
            raise KeyError(f"Vertex '{vid}' not found.")
        return v

    def move_vertex(self, vid: str, x: float, y: float):
        """Move vertex — ID is preserved."""
        self.get_vertex(vid).x = x
        self.get_vertex(vid).y = y

    # ── Edge ───────────────────────────────────────────────────────────────

    def add_edge(self, start_vid: str, end_vid: str,
                 is_seam: bool = False) -> Edge:
        e = Edge(start_vertex_id=start_vid, end_vertex_id=end_vid, is_seam=is_seam)
        self._edges[e.edge_id] = e
        return e

    def get_edge(self, eid: str) -> Edge:
        e = self._edges.get(eid)
        if not e:
            raise KeyError(f"Edge '{eid}' not found.")
        return e

    # ── Face ───────────────────────────────────────────────────────────────

    def add_face(self, edge_ids: List[str], area: float = 0.0) -> Face:
        f = Face(edge_ids=list(edge_ids), area=area)
        self._faces[f.face_id] = f
        for eid in edge_ids:
            if eid in self._edges:
                self._edges[eid].face_ids.append(f.face_id)
        return f

    def get_face(self, fid: str) -> Face:
        f = self._faces.get(fid)
        if not f:
            raise KeyError(f"Face '{fid}' not found.")
        return f

    # ── Seam ───────────────────────────────────────────────────────────────

    def add_seam(self, edge_a_id: str, edge_b_id: str) -> Seam:
        s = Seam(edge_a_id=edge_a_id, edge_b_id=edge_b_id)
        self._seams[s.seam_id] = s
        if edge_a_id in self._edges:
            self._edges[edge_a_id].is_seam = True
        if edge_b_id in self._edges:
            self._edges[edge_b_id].is_seam = True
        return s

    # ── Dart ───────────────────────────────────────────────────────────────

    def add_dart(self, edge_id: str, vertex_id: str, face_id: str) -> Dart:
        d = Dart(edge_id=edge_id, vertex_id=vertex_id, face_id=face_id)
        self._darts[d.dart_id] = d
        return d

    # ── Euler Characteristic ───────────────────────────────────────────────

    def euler_characteristic(self) -> int:
        """χ = V − E + F. For a topological disk: χ = 1."""
        V = len(self._vertices)
        E = len(self._edges)
        F = len(self._faces)
        return V - E + F

    # ── Validation ─────────────────────────────────────────────────────────

    def validate(self) -> List[TopologyIssue]:
        issues: List[TopologyIssue] = []

        # Duplicate edges: same vertex pair
        seen_pairs: Dict[tuple, str] = {}
        for eid, e in self._edges.items():
            key = (min(e.start_vertex_id, e.end_vertex_id),
                   max(e.start_vertex_id, e.end_vertex_id))
            if key in seen_pairs:
                issues.append(TopologyIssue(
                    "DUPLICATE_EDGE", eid,
                    f"Duplicate edge between {e.start_vertex_id} and {e.end_vertex_id}"
                    f" (original: {seen_pairs[key]})"
                ))
            else:
                seen_pairs[key] = eid

        # Dangling edges
        for eid, e in self._edges.items():
            if e.is_dangling:
                issues.append(TopologyIssue(
                    "DANGLING_EDGE", eid,
                    f"Edge '{eid}' belongs to no face."
                ))

        # Non-manifold edges
        for eid, e in self._edges.items():
            if not e.is_manifold:
                issues.append(TopologyIssue(
                    "NON_MANIFOLD", eid,
                    f"Edge '{eid}' belongs to {len(e.face_ids)} faces (max 2 allowed)."
                ))

        # Inverted loops (face with is_inverted flag set)
        for fid, f in self._faces.items():
            if f.is_inverted:
                issues.append(TopologyIssue(
                    "INVERTED_LOOP", fid,
                    f"Face '{fid}' has inverted winding order."
                ))

        # Orphaned vertices (no edges reference them)
        referenced_vids: Set[str] = set()
        for e in self._edges.values():
            referenced_vids.add(e.start_vertex_id)
            referenced_vids.add(e.end_vertex_id)
        for vid in self._vertices:
            if vid not in referenced_vids:
                issues.append(TopologyIssue(
                    "DANGLING_VERTEX", vid,
                    f"Vertex '{vid}' is not referenced by any edge."
                ))

        return issues

    @property
    def vertex_count(self) -> int:
        return len(self._vertices)

    @property
    def edge_count(self) -> int:
        return len(self._edges)

    @property
    def face_count(self) -> int:
        return len(self._faces)

    @property
    def vertices(self) -> Dict[str, Vertex]:
        return dict(self._vertices)

    @property
    def edges(self) -> Dict[str, Edge]:
        return dict(self._edges)

    @property
    def faces(self) -> Dict[str, Face]:
        return dict(self._faces)
