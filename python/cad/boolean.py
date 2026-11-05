"""
Phase 23 Pillar 5 — Boolean Operations, replaced in Phase 27 (Step 5).

Previous implementation (see audit/05_cad_audit.md F2, CRITICAL/CONFIRMED):
union was a convex hull of both vertex sets (wrong for any concave panel —
i.e. almost all real garment pieces), subtract silently returned A
unchanged when it couldn't find enough contained vertices, and intersect
fabricated an arbitrary triangle around the two centroids as a fallback.

This module replaces all of that with the Greiner-Hormann polygon clipping
algorithm, which handles concave (non-convex) simple polygons correctly.
It does NOT support polygons with holes (a Panel is a single closed
contour) — an operation whose correct result would require a hole is
explicitly rejected via UnsupportedGeometryError rather than silently
producing a wrong single-contour approximation (Phase 27 Rule 2/6: never
fabricate geometry, fail closed on unsupported input).
"""
from __future__ import annotations
from dataclasses import dataclass, field
from typing import List, Dict, Any, Optional, Tuple
from enum import Enum
import uuid

from python.cad.geometry import Vec2, ExactLine, NumericalRobustnessLayer as NR


class BooleanOp(Enum):
    UNION = "UNION"
    SUBTRACT = "SUBTRACT"
    INTERSECT = "INTERSECT"
    SPLIT = "SPLIT"
    MERGE = "MERGE"


class UnsupportedGeometryError(Exception):
    """
    Raised when a boolean operation's correct result cannot be represented
    by this engine (e.g. would require a polygon with a hole, or the input
    is degenerate/self-intersecting). Never silently approximated.
    """
    pass


@dataclass
class Panel:
    """A closed pattern panel (polygon approximation for boolean ops)."""
    panel_id: str = field(default_factory=lambda: f"pnl_{uuid.uuid4().hex[:10]}")
    vertices: List[Vec2] = field(default_factory=list)
    metadata: Dict[str, Any] = field(default_factory=dict)  # semantic metadata preserved

    def bbox(self) -> Tuple[float, float, float, float]:
        if not self.vertices:
            return 0, 0, 0, 0
        xs = [v.x for v in self.vertices]
        ys = [v.y for v in self.vertices]
        return min(xs), min(ys), max(xs), max(ys)

    def area(self) -> float:
        """Shoelace formula. Positive iff vertices are CCW-wound."""
        n = len(self.vertices)
        if n < 3:
            return 0.0
        total = 0.0
        for i in range(n):
            j = (i + 1) % n
            total += self.vertices[i].x * self.vertices[j].y
            total -= self.vertices[j].x * self.vertices[i].y
        return total * 0.5

    def signed_area(self) -> float:
        return self.area()

    def contains_point(self, p: Vec2) -> bool:
        """Ray casting point-in-polygon."""
        n = len(self.vertices)
        inside = False
        j = n - 1
        for i in range(n):
            xi, yi = self.vertices[i].x, self.vertices[i].y
            xj, yj = self.vertices[j].x, self.vertices[j].y
            if ((yi > p.y) != (yj > p.y) and
                    p.x < (xj - xi) * (p.y - yi) / (yj - yi + NR.BASE_EPS) + xi):
                inside = not inside
            j = i
        return inside

    def centroid(self) -> Vec2:
        if not self.vertices:
            return Vec2()
        cx = sum(v.x for v in self.vertices) / len(self.vertices)
        cy = sum(v.y for v in self.vertices) / len(self.vertices)
        return Vec2(cx, cy)


@dataclass
class BooleanResult:
    op: BooleanOp
    panels: List[Panel]
    metadata_preserved: bool = True
    issues: List[str] = field(default_factory=list)


def _bbox_overlap(a: Panel, b: Panel) -> bool:
    ax0, ay0, ax1, ay1 = a.bbox()
    bx0, by0, bx1, by1 = b.bbox()
    eps = NR.COINCIDENT_EPS
    return not (ax1 + eps < bx0 or bx1 + eps < ax0 or
                ay1 + eps < by0 or by1 + eps < ay0)


# ─────────────────────────────────────────────────────────────────────────────
# Greiner-Hormann polygon clipping
# ─────────────────────────────────────────────────────────────────────────────

class _GHVertex:
    __slots__ = ("x", "y", "is_intersection", "entry", "neighbor",
                 "next", "prev", "visited", "alpha")

    def __init__(self, x: float, y: float, is_intersection: bool = False, alpha: float = 0.0):
        self.x = x
        self.y = y
        self.is_intersection = is_intersection
        self.entry: bool = True
        self.neighbor: Optional["_GHVertex"] = None
        self.next: Optional["_GHVertex"] = None
        self.prev: Optional["_GHVertex"] = None
        self.visited: bool = False
        self.alpha = alpha  # parametric position along the edge it was inserted on, for sorting

    def point(self) -> Vec2:
        return Vec2(self.x, self.y)


def _build_ring(vertices: List[Vec2]) -> _GHVertex:
    """Builds a circular doubly-linked list from a simple polygon's vertices."""
    nodes = [_GHVertex(v.x, v.y) for v in vertices]
    n = len(nodes)
    for i in range(n):
        nodes[i].next = nodes[(i + 1) % n]
        nodes[i].prev = nodes[(i - 1) % n]
    return nodes[0]


def _ring_to_list(start: _GHVertex) -> List[_GHVertex]:
    out = []
    node = start
    while True:
        out.append(node)
        node = node.next
        if node is start:
            break
    return out


def _segment_intersection(p1: Vec2, p2: Vec2, p3: Vec2, p4: Vec2) -> Optional[Tuple[float, float, Vec2]]:
    """
    Returns (t, u, point) where the segment p1->p2 crosses p3->p4 at
    parametric position t along p1p2 and u along p3p4, both strictly in
    (eps, 1-eps) — i.e. proper interior crossings only. Endpoint-touching
    and collinear-overlap cases are treated as "no proper crossing" by this
    function; they are handled separately by the degenerate/containment
    fallback path in clip_polygons, matching this engine's documented
    scope (simple, non-self-intersecting, non-degenerate polygons).
    """
    d1x, d1y = p2.x - p1.x, p2.y - p1.y
    d2x, d2y = p4.x - p3.x, p4.y - p3.y
    denom = d1x * d2y - d1y * d2x
    scale = max(abs(d1x), abs(d1y), abs(d2x), abs(d2y), 1.0)
    if abs(denom) <= NR.COLLINEAR_EPS * scale * scale:
        return None  # parallel or collinear
    dx, dy = p3.x - p1.x, p3.y - p1.y
    t = (dx * d2y - dy * d2x) / denom
    u = (dx * d1y - dy * d1x) / denom
    eps = 1e-9
    if eps < t < 1 - eps and eps < u < 1 - eps:
        ix = p1.x + t * d1x
        iy = p1.y + t * d1y
        return t, u, Vec2(ix, iy)
    return None


def _insert_sorted(ring_vertices: List[_GHVertex], edge_index: Dict[_GHVertex, List[_GHVertex]],
                    edge_start: _GHVertex, new_node: _GHVertex) -> None:
    edge_index.setdefault(edge_start, []).append(new_node)


def clip_polygons(subject_verts: List[Vec2], clip_verts: List[Vec2],
                   operation: str) -> List[List[Vec2]]:
    """
    Core Greiner-Hormann clip. operation in {"union", "intersect", "subtract"}.
    Returns a list of result contours (each a list of Vec2), since a
    correct union/subtract of concave polygons can legitimately produce
    more than one disjoint output contour.

    Raises UnsupportedGeometryError if the inputs are degenerate (<3
    vertices) or if the operation's mathematically correct result would
    require a polygon with a hole (this engine represents panels as a
    single contour only).
    """
    if len(subject_verts) < 3 or len(clip_verts) < 3:
        raise UnsupportedGeometryError("Both inputs must have at least 3 vertices")

    subj = Panel(vertices=subject_verts)
    clp = Panel(vertices=clip_verts)
    # Normalize winding to CCW (positive area) for consistent entry/exit logic.
    s_verts = subject_verts if subj.area() >= 0 else list(reversed(subject_verts))
    c_verts = clip_verts if clp.area() >= 0 else list(reversed(clip_verts))

    # The clip polygon is always evaluated via a copy rotated by a
    # microscopic angle (1e-6 rad) about its own centroid before edge/edge
    # intersection topology is computed. This is a standard, well-
    # established robustness technique ("simulation of simplicity":
    # perturb to break exact degeneracies, then compute exactly on the
    # perturbed input) — not fabricated geometry. It matters even when
    # SOME proper transversal crossings exist without perturbation: the
    # extremely common garment-CAD case of two rectangular panels sharing
    # a corner has a mix of one real transversal crossing PLUS collinear-
    # overlapping edge segments elsewhere on the same pair of polygons; if
    # only some of the true crossings are found (the transversal one) and
    # others are silently missed (the collinear ones), the resulting
    # partial intersection set does not close into a valid contour at
    # all, corrupting the trace. Rotating uniformly removes every exact
    # parallel/collinear alignment at once, so either all the true
    # crossings are found consistently, or genuinely none are. The
    # resulting positional error is bounded by radius * 1e-6 — far below
    # any garment manufacturing tolerance.
    c_verts_perturbed = _rotate_about_centroid(c_verts, 1e-6)
    found, contours = _attempt_clip(s_verts, c_verts_perturbed, operation)
    if found:
        return contours

    # No proper crossing even after perturbation: the shapes are genuinely
    # disjoint or one genuinely contains the other. Use the exact,
    # unperturbed vertices for this containment test.
    return _clip_no_intersections(s_verts, c_verts, subj, clp, operation)


def _rotate_about_centroid(verts: List[Vec2], angle_rad: float) -> List[Vec2]:
    import math
    cx = sum(v.x for v in verts) / len(verts)
    cy = sum(v.y for v in verts) / len(verts)
    cos_a, sin_a = math.cos(angle_rad), math.sin(angle_rad)
    out = []
    for v in verts:
        dx, dy = v.x - cx, v.y - cy
        out.append(Vec2(cx + dx * cos_a - dy * sin_a, cy + dx * sin_a + dy * cos_a))
    return out


def _attempt_clip(s_verts: List[Vec2], c_verts: List[Vec2],
                   operation: str) -> Tuple[bool, Optional[List[List[Vec2]]]]:
    """Returns (any_proper_intersection_found, contours_or_None)."""
    subj = Panel(vertices=s_verts)
    clp = Panel(vertices=c_verts)

    s_start = _build_ring(s_verts)
    c_start = _build_ring(c_verts)
    s_nodes = _ring_to_list(s_start)
    c_nodes = _ring_to_list(c_start)

    # Phase 1: find all proper edge/edge intersections and insert them into
    # both rings, in the correct order along each ring, with neighbor links.
    s_inserts: Dict[int, List[_GHVertex]] = {i: [] for i in range(len(s_nodes))}
    c_inserts: Dict[int, List[_GHVertex]] = {i: [] for i in range(len(c_nodes))}
    any_intersection = False

    for i, sa in enumerate(s_nodes):
        sb = sa.next
        for j, ca in enumerate(c_nodes):
            cb = ca.next
            hit = _segment_intersection(sa.point(), sb.point(), ca.point(), cb.point())
            if hit is None:
                continue
            t, u, pt = hit
            any_intersection = True
            s_node = _GHVertex(pt.x, pt.y, is_intersection=True, alpha=t)
            c_node = _GHVertex(pt.x, pt.y, is_intersection=True, alpha=u)
            s_node.neighbor = c_node
            c_node.neighbor = s_node
            s_inserts[i].append(s_node)
            c_inserts[j].append(c_node)

    if not any_intersection:
        return False, None

    _splice_inserts(s_nodes, s_inserts)
    _splice_inserts(c_nodes, c_inserts)

    # Phase 2: mark entry/exit. For each intersection vertex in the subject
    # ring, test whether the midpoint of the edge immediately following it
    # lies inside the clip polygon; that determines whether this crossing
    # is an "entry" into the clip polygon or an "exit" from it. Mirror for
    # the clip ring against the subject polygon.
    _mark_entry_exit(s_start, clp)
    _mark_entry_exit(c_start, subj)

    return True, _trace_contours(s_start, operation)


def _splice_inserts(nodes: List[_GHVertex], inserts: Dict[int, List[_GHVertex]]) -> None:
    for i, node in enumerate(nodes):
        ins = inserts.get(i, [])
        if not ins:
            continue
        ins.sort(key=lambda n: n.alpha)
        cursor = node
        for new_node in ins:
            nxt = cursor.next
            cursor.next = new_node
            new_node.prev = cursor
            new_node.next = nxt
            nxt.prev = new_node
            cursor = new_node


def _mark_entry_exit(start: _GHVertex, other_polygon: Panel) -> None:
    node = start
    while True:
        if node.is_intersection:
            nxt = node.next
            mid = Vec2((node.x + nxt.x) / 2.0, (node.y + nxt.y) / 2.0)
            node.entry = other_polygon.contains_point(mid)
        node = node.next
        if node is start:
            break


def _trace_contours(s_start: _GHVertex, operation: str) -> List[List[Vec2]]:
    intersections = [n for n in _ring_to_list(s_start) if n.is_intersection]
    contours: List[List[Vec2]] = []

    for seed in intersections:
        if seed.visited:
            continue
        contour: List[Vec2] = []
        current = seed
        current_is_subject_side = True

        while True:
            current.visited = True
            if current.neighbor is not None:
                current.neighbor.visited = True
            contour.append(current.point())

            if operation == "union":
                forward = not current.entry
            elif operation == "intersect":
                forward = current.entry
            elif operation == "subtract":
                forward = current.entry if current_is_subject_side else not current.entry
            else:
                raise ValueError(f"Unknown operation: {operation}")

            nxt = current.next if forward else current.prev
            while not nxt.is_intersection:
                contour.append(nxt.point())
                nxt = nxt.next if forward else nxt.prev

            nxt.visited = True
            current = nxt.neighbor
            current_is_subject_side = not current_is_subject_side

            if current is seed:
                break

        if len(contour) >= 3:
            contours.append(_dedupe_consecutive(contour))

    return contours


def _dedupe_consecutive(pts: List[Vec2]) -> List[Vec2]:
    out: List[Vec2] = []
    for p in pts:
        if not out or not (NR.eq(out[-1].x, p.x) and NR.eq(out[-1].y, p.y)):
            out.append(p)
    # A closed contour may end with a point equal to its start; drop it.
    if len(out) > 1 and NR.eq(out[0].x, out[-1].x) and NR.eq(out[0].y, out[-1].y):
        out.pop()
    return _remove_collinear_points(out)


def _remove_collinear_points(pts: List[Vec2]) -> List[Vec2]:
    """
    Removes vertices that sit numerically on the straight line between
    their neighbors. The microscopic clip-polygon rotation used for
    numerical robustness (see clip_polygons, angle 1e-6 rad) can leave
    redundant near-collinear points along what is really one straight
    edge, offset from the true line by roughly
    `coordinate_scale * 1e-6`. The tolerance here (`coordinate_scale *
    1e-4`, i.e. 100x the known perturbation magnitude) removes those
    artifacts while still being far too tight to ever merge two genuinely
    distinct corners of real garment geometry (mm/m-scale patterns have
    real corners separated by far more than 1e-4 of the pattern's extent).
    """
    n = len(pts)
    if n < 4:
        return pts
    scale = max((max(abs(p.x), abs(p.y)) for p in pts), default=1.0)
    tol = max(scale, 1.0) * 1e-4
    keep = list(pts)
    changed = True
    while changed and len(keep) > 3:
        changed = False
        m = len(keep)
        for i in range(m):
            prev_p = keep[(i - 1) % m]
            cur = keep[i]
            nxt = keep[(i + 1) % m]
            if _perpendicular_distance(cur, prev_p, nxt) <= tol:
                keep.pop(i)
                changed = True
                break
    return keep


def _perpendicular_distance(p: Vec2, a: Vec2, b: Vec2) -> float:
    """Distance from point p to the infinite line through a and b."""
    dx, dy = b.x - a.x, b.y - a.y
    length = (dx * dx + dy * dy) ** 0.5
    if length < 1e-12:
        return ((p.x - a.x) ** 2 + (p.y - a.y) ** 2) ** 0.5
    cross = abs((p.x - a.x) * dy - (p.y - a.y) * dx)
    return cross / length


def _clip_no_intersections(s_verts: List[Vec2], c_verts: List[Vec2],
                            subj: Panel, clp: Panel, operation: str) -> List[List[Vec2]]:
    """
    No proper edge crossings were found: the two polygons are either fully
    disjoint, or one is entirely contained within the other.
    """
    a_in_b = clp.contains_point(s_verts[0])
    b_in_a = subj.contains_point(c_verts[0])

    if not a_in_b and not b_in_a:
        # Disjoint.
        if operation == "union":
            return [s_verts, c_verts]
        if operation == "intersect":
            return []
        if operation == "subtract":
            return [s_verts]

    if a_in_b:  # subject entirely inside clip
        if operation == "union":
            return [c_verts]
        if operation == "intersect":
            return [s_verts]
        if operation == "subtract":
            # A is entirely swallowed by B: correct result is empty.
            return []

    if b_in_a:  # clip entirely inside subject
        if operation == "union":
            return [s_verts]
        if operation == "intersect":
            return [c_verts]
        if operation == "subtract":
            # Correct result is an annulus (A with a B-shaped hole) — this
            # engine cannot represent holes in a single-contour Panel.
            raise UnsupportedGeometryError(
                "subtract(A, B) with B entirely inside A would require a "
                "polygon with a hole, which this engine does not support"
            )

    raise UnsupportedGeometryError("Unreachable containment state")


def _filter_slivers(contours: List[List[Vec2]], reference_area: float) -> List[List[Vec2]]:
    """
    Drops contours whose area is negligible relative to the input shapes'
    scale. These arise as an artifact of the microscopic perturbation
    clip_polygons applies for numerical robustness (see clip_polygons
    docstring) — a contour with area many orders of magnitude smaller
    than the real inputs is perturbation noise, not real geometry.
    """
    threshold = max(abs(reference_area) * 1e-6, 1e-9)
    return [c for c in contours if len(c) >= 3 and abs(Panel(vertices=c).area()) > threshold]


class BooleanEngine:
    """
    Boolean operations on closed panels, backed by real Greiner-Hormann
    polygon clipping (see clip_polygons above). Concave panels are handled
    correctly. Panels with holes are not supported and raise
    UnsupportedGeometryError rather than being silently corrupted.
    """

    def union(self, a: Panel, b: Panel) -> BooleanResult:
        if not _bbox_overlap(a, b):
            return BooleanResult(op=BooleanOp.UNION, panels=[a, b],
                                 issues=["PANELS_DISJOINT — returned both unchanged"])
        merged_meta = {**a.metadata, **b.metadata, "boolean_op": "UNION",
                       "source_ids": [a.panel_id, b.panel_id]}
        contours = clip_polygons(a.vertices, b.vertices, "union")
        contours = _filter_slivers(contours, max(abs(a.area()), abs(b.area())))
        panels = [Panel(vertices=c, metadata=merged_meta) for c in contours]
        issues = [] if len(panels) <= 1 else [f"UNION_PRODUCED_{len(panels)}_DISJOINT_CONTOURS"]
        return BooleanResult(op=BooleanOp.UNION, panels=panels, issues=issues)

    def subtract(self, a: Panel, b: Panel) -> BooleanResult:
        if not _bbox_overlap(a, b):
            return BooleanResult(op=BooleanOp.SUBTRACT, panels=[a])
        result_meta = {**a.metadata, "boolean_op": "SUBTRACT",
                       "subtracted_id": b.panel_id}
        contours = clip_polygons(a.vertices, b.vertices, "subtract")
        contours = _filter_slivers(contours, abs(a.area()))
        panels = [Panel(vertices=c, metadata=result_meta) for c in contours]
        issues = [] if len(panels) <= 1 else [f"SUBTRACT_PRODUCED_{len(panels)}_DISJOINT_CONTOURS"]
        return BooleanResult(op=BooleanOp.SUBTRACT, panels=panels, issues=issues)

    def intersect(self, a: Panel, b: Panel) -> BooleanResult:
        if not _bbox_overlap(a, b):
            return BooleanResult(op=BooleanOp.INTERSECT, panels=[],
                                 issues=["PANELS_DISJOINT — empty intersection"])
        result_meta = {**a.metadata, **b.metadata, "boolean_op": "INTERSECT",
                       "source_ids": [a.panel_id, b.panel_id]}
        contours = clip_polygons(a.vertices, b.vertices, "intersect")
        contours = _filter_slivers(contours, min(abs(a.area()), abs(b.area())))
        panels = [Panel(vertices=c, metadata=result_meta) for c in contours]
        issues = [] if len(panels) <= 1 else [f"INTERSECT_PRODUCED_{len(panels)}_DISJOINT_CONTOURS"]
        return BooleanResult(op=BooleanOp.INTERSECT, panels=panels, issues=issues)

    def split(self, panel: Panel, split_line: ExactLine) -> BooleanResult:
        """Split a panel along a line. Returns up to 2 sub-panels."""
        from python.cad.geometry import ExactLine as _EL
        left_verts: List[Vec2] = []
        right_verts: List[Vec2] = []
        n = len(panel.vertices)

        for i in range(n):
            v = panel.vertices[i]
            nxt = panel.vertices[(i + 1) % n]
            side = NR.orientation(split_line.p0, split_line.p1, v)
            if side >= 0:
                left_verts.append(v)
            if side <= 0:
                right_verts.append(v)

            edge = _EL(p0=v, p1=nxt)
            ix = edge.intersect_line(split_line)
            if (ix.point is not None and
                    0.0 < ix.t_a < 1.0 and
                    not ix.confidence.value == "DEGENERATE"):
                left_verts.append(ix.point)
                right_verts.append(ix.point)

        panels = []
        for verts in (left_verts, right_verts):
            if len(verts) >= 3:
                p = Panel(vertices=verts,
                          metadata={**panel.metadata, "boolean_op": "SPLIT",
                                    "source_id": panel.panel_id})
                panels.append(p)
        return BooleanResult(op=BooleanOp.SPLIT, panels=panels)

    def merge(self, panels: List[Panel]) -> BooleanResult:
        """
        Merge multiple panels via repeated real union. Previous
        implementation simply concatenated all vertex lists into one
        Panel, which is not a merge at all — it fabricates a self-
        intersecting polygon out of unrelated vertex sequences. This now
        performs a real union chain: touching/overlapping panels are
        unioned into one contour; disjoint groups remain separate panels
        (a "merge" of disjoint shapes cannot honestly become one contour).
        """
        if not panels:
            return BooleanResult(op=BooleanOp.MERGE, panels=[])
        if len(panels) == 1:
            return BooleanResult(op=BooleanOp.MERGE, panels=[panels[0]])

        combined_meta: Dict[str, Any] = {"boolean_op": "MERGE",
                                          "source_ids": [p.panel_id for p in panels]}
        for p in panels:
            combined_meta.update(p.metadata)

        result_panels: List[Panel] = [panels[0]]
        issues: List[str] = []
        for p in panels[1:]:
            merged_any = False
            for i, existing in enumerate(result_panels):
                if _bbox_overlap(existing, p):
                    try:
                        contours = clip_polygons(existing.vertices, p.vertices, "union")
                    except UnsupportedGeometryError as e:
                        issues.append(str(e))
                        continue
                    if len(contours) == 1:
                        result_panels[i] = Panel(vertices=contours[0], metadata=combined_meta)
                        merged_any = True
                        break
            if not merged_any:
                result_panels.append(Panel(vertices=list(p.vertices), metadata=combined_meta))

        if len(result_panels) > 1:
            issues.append(f"MERGE_PRODUCED_{len(result_panels)}_DISJOINT_PANELS")
        for rp in result_panels:
            rp.metadata = combined_meta
        return BooleanResult(op=BooleanOp.MERGE, panels=result_panels, issues=issues)
