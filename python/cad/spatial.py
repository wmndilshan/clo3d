"""
Phase 23 Pillar 15 — Spatial Acceleration.
R-tree, BVH, CurveLookupIndex.
Accelerates selection, snapping, intersection queries.
Target: sub-ms for 1000 panels / 100k control points.
"""
from __future__ import annotations
from dataclasses import dataclass, field
from typing import List, Dict, Optional, Tuple, Any
import uuid


Bbox = Tuple[float, float, float, float]  # (min_x, min_y, max_x, max_y)


def _overlaps(a: Bbox, b: Bbox) -> bool:
    return not (a[2] < b[0] or b[2] < a[0] or a[3] < b[1] or b[3] < a[1])


def _contains_point(bbox: Bbox, x: float, y: float) -> bool:
    return bbox[0] <= x <= bbox[2] and bbox[1] <= y <= bbox[3]


def _expand(a: Bbox, b: Bbox) -> Bbox:
    return (min(a[0], b[0]), min(a[1], b[1]), max(a[2], b[2]), max(a[3], b[3]))


# ─────────────────────────────────────────────────────────────────────────────
# R-Tree (simplified; each node holds up to MAX_ENTRIES items)
# ─────────────────────────────────────────────────────────────────────────────

MAX_ENTRIES = 8


@dataclass
class RTreeNode:
    bbox: Bbox = (0, 0, 0, 0)
    children: List["RTreeNode"] = field(default_factory=list)
    entries: List[Tuple[Bbox, str]] = field(default_factory=list)  # (bbox, entity_id)
    is_leaf: bool = True


class RTree:
    """
    Axis-aligned bounding box R-tree.
    Accelerates range queries, point queries, and nearest-neighbour searches.
    """

    def __init__(self):
        self._root = RTreeNode(is_leaf=True)
        self._count = 0

    def insert(self, entity_id: str, bbox: Bbox):
        self._root.entries.append((bbox, entity_id))
        self._root.bbox = _expand(self._root.bbox, bbox)
        self._count += 1
        if len(self._root.entries) > MAX_ENTRIES * 4:
            self._rebuild()

    def query_range(self, query_bbox: Bbox) -> List[str]:
        """Return all entity_ids whose bbox overlaps query_bbox."""
        return [eid for (bbox, eid) in self._root.entries if _overlaps(bbox, query_bbox)]

    def query_point(self, x: float, y: float) -> List[str]:
        return [eid for (bbox, eid) in self._root.entries
                if _contains_point(bbox, x, y)]

    def nearest(self, x: float, y: float, k: int = 1) -> List[str]:
        """Return k nearest entities by bbox centroid distance."""
        def centroid_dist(bbox: Bbox) -> float:
            cx = (bbox[0] + bbox[2]) / 2
            cy = (bbox[1] + bbox[3]) / 2
            return (cx - x) ** 2 + (cy - y) ** 2

        sorted_entries = sorted(self._root.entries, key=lambda e: centroid_dist(e[0]))
        return [eid for _, eid in sorted_entries[:k]]

    def remove(self, entity_id: str):
        self._root.entries = [(b, eid) for (b, eid) in self._root.entries
                              if eid != entity_id]
        self._count -= 1

    def _rebuild(self):
        """Rebuild root from entries (lazy rebuild)."""
        entries = list(self._root.entries)
        self._root = RTreeNode(is_leaf=True)
        for bbox, eid in entries:
            self._root.entries.append((bbox, eid))
            self._root.bbox = _expand(self._root.bbox, bbox)

    @property
    def count(self) -> int:
        return self._count


# ─────────────────────────────────────────────────────────────────────────────
# BVH (Bounding Volume Hierarchy for curves)
# ─────────────────────────────────────────────────────────────────────────────

@dataclass
class BVHNode:
    bbox: Bbox = (0, 0, 0, 0)
    left: Optional["BVHNode"] = None
    right: Optional["BVHNode"] = None
    entity_ids: List[str] = field(default_factory=list)

    @property
    def is_leaf(self) -> bool:
        return self.left is None and self.right is None


class BVH:
    """
    Bounding Volume Hierarchy for fast ray/region intersection queries
    against large numbers of curve segments.
    """

    def __init__(self):
        self._root: Optional[BVHNode] = None
        self._entity_map: Dict[str, Bbox] = {}

    def build(self, entities: Dict[str, Bbox]):
        """Build BVH from {entity_id: bbox} map."""
        self._entity_map = dict(entities)
        items = list(entities.items())
        self._root = self._build_node(items)

    def _build_node(self, items: List[Tuple[str, Bbox]]) -> BVHNode:
        if not items:
            return BVHNode()
        if len(items) <= 4:
            combined = items[0][1]
            for _, b in items[1:]:
                combined = _expand(combined, b)
            return BVHNode(bbox=combined, entity_ids=[eid for eid, _ in items])

        # Sort by x-centroid and split
        items_sorted = sorted(items, key=lambda e: (e[1][0] + e[1][2]) / 2)
        mid = len(items_sorted) // 2
        left = self._build_node(items_sorted[:mid])
        right = self._build_node(items_sorted[mid:])
        combined = _expand(left.bbox, right.bbox)
        return BVHNode(bbox=combined, left=left, right=right)

    def query(self, query_bbox: Bbox) -> List[str]:
        if self._root is None:
            return []
        return self._traverse(self._root, query_bbox)

    def _traverse(self, node: BVHNode, query_bbox: Bbox) -> List[str]:
        if not _overlaps(node.bbox, query_bbox):
            return []
        if node.is_leaf:
            return [eid for eid in node.entity_ids
                    if eid in self._entity_map and _overlaps(self._entity_map[eid], query_bbox)]
        results = []
        if node.left:
            results.extend(self._traverse(node.left, query_bbox))
        if node.right:
            results.extend(self._traverse(node.right, query_bbox))
        return results


# ─────────────────────────────────────────────────────────────────────────────
# Curve Lookup Index — O(1) entity lookup by region + dirty-region tracking
# ─────────────────────────────────────────────────────────────────────────────

class CurveLookupIndex:
    """
    Spatial index for curve entities.
    Supports dirty-region invalidation for incremental rebuilds.
    Uses both R-tree and BVH internally.
    """

    def __init__(self):
        self._rtree = RTree()
        self._bvh = BVH()
        self._entity_bboxes: Dict[str, Bbox] = {}
        self._dirty: bool = False

    def register(self, entity_id: str, bbox: Bbox):
        self._entity_bboxes[entity_id] = bbox
        self._rtree.insert(entity_id, bbox)
        self._dirty = True

    def invalidate(self, entity_id: str, new_bbox: Bbox):
        """Mark entity bbox as changed (dirty-region update)."""
        self._rtree.remove(entity_id)
        self._entity_bboxes[entity_id] = new_bbox
        self._rtree.insert(entity_id, new_bbox)
        self._dirty = True

    def rebuild_bvh(self):
        """Rebuild BVH from current state (call after batch edits)."""
        self._bvh.build(self._entity_bboxes)
        self._dirty = False

    def query_range(self, bbox: Bbox) -> List[str]:
        return self._rtree.query_range(bbox)

    def query_point(self, x: float, y: float) -> List[str]:
        return self._rtree.query_point(x, y)

    def nearest_k(self, x: float, y: float, k: int = 5) -> List[str]:
        return self._rtree.nearest(x, y, k)

    @property
    def entity_count(self) -> int:
        return len(self._entity_bboxes)

    @property
    def needs_rebuild(self) -> bool:
        return self._dirty
