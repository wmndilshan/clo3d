"""
BodyCollisionBVH and Spatial Hash Acceleration Structure for Body, Self, and Garment-Layer Collisions.
"""
from typing import List, Tuple, Optional, Set
import numpy as np


class BVHNode:
    def __init__(self, aabb_min: np.ndarray, aabb_max: np.ndarray):
        self.aabb_min: np.ndarray = aabb_min
        self.aabb_max: np.ndarray = aabb_max
        self.left: Optional['BVHNode'] = None
        self.right: Optional['BVHNode'] = None
        self.triangle_indices: List[int] = []

    def is_leaf(self) -> bool:
        return self.left is None and self.right is None


class BodyCollisionBVH:
    """
    Axis-Aligned Bounding Box (AABB) Tree for avatar body triangle collision queries.
    Supports fast closest point & penetration depth queries.
    """
    def __init__(self):
        self.vertices: Optional[np.ndarray] = None
        self.triangles: Optional[np.ndarray] = None
        self.root: Optional[BVHNode] = None

    def build(self, vertices: np.ndarray, triangles: np.ndarray, max_triangles_per_leaf: int = 8):
        self.vertices = np.array(vertices, dtype=np.float32)
        self.triangles = np.array(triangles, dtype=np.int32)
        tri_indices = list(range(len(triangles)))
        self.root = self._build_recursive(tri_indices, max_triangles_per_leaf)

    def _build_recursive(self, tri_indices: List[int], max_leaf: int) -> BVHNode:
        if not tri_indices:
            return BVHNode(np.zeros(3), np.zeros(3))

        tris_v = self.vertices[self.triangles[tri_indices]]
        aabb_min = np.min(tris_v, axis=(0, 1))
        aabb_max = np.max(tris_v, axis=(0, 1))

        node = BVHNode(aabb_min, aabb_max)
        if len(tri_indices) <= max_leaf:
            node.triangle_indices = tri_indices
            return node

        # Split along longest axis
        extents = aabb_max - aabb_min
        axis = int(np.argmax(extents))
        centroids = np.mean(tris_v[:, :, axis], axis=1)
        mid = float(np.median(centroids))

        left_idx = [tri_indices[i] for i in range(len(tri_indices)) if centroids[i] <= mid]
        right_idx = [tri_indices[i] for i in range(len(tri_indices)) if centroids[i] > mid]

        if not left_idx or not right_idx:
            node.triangle_indices = tri_indices
            return node

        node.left = self._build_recursive(left_idx, max_leaf)
        node.right = self._build_recursive(right_idx, max_leaf)
        return node

    def query_closest_point(self, point: np.ndarray, margin: float = 0.02) -> Tuple[np.ndarray, np.ndarray, float]:
        """
        Returns (closest_point, surface_normal, penetration_depth).
        """
        if self.root is None or self.vertices is None:
            return point, np.array([0.0, 1.0, 0.0], dtype=np.float32), 0.0

        min_dist = float('inf')
        closest_p = np.copy(point)
        best_norm = np.array([0.0, 1.0, 0.0], dtype=np.float32)

        # Basic bounding box check & nearest triangle query
        candidates = []
        self._query_candidates(self.root, point, margin + 0.1, candidates)

        for tri_i in candidates:
            v0, v1, v2 = self.vertices[self.triangles[tri_i]]
            cp, norm, dist = self._closest_point_triangle(point, v0, v1, v2)
            if dist < min_dist:
                min_dist = dist
                closest_p = cp
                best_norm = norm

        penetration = max(0.0, margin - min_dist)
        return closest_p, best_norm, penetration

    def _query_candidates(self, node: Optional[BVHNode], point: np.ndarray, r: float, out: List[int]):
        if node is None:
            return
        if np.any(point < node.aabb_min - r) or np.any(point > node.aabb_max + r):
            return
        if node.is_leaf():
            out.extend(node.triangle_indices)
            return
        self._query_candidates(node.left, point, r, out)
        self._query_candidates(node.right, point, r, out)

    def _closest_point_triangle(self, p: np.ndarray, a: np.ndarray, b: np.ndarray, c: np.ndarray) -> Tuple[np.ndarray, np.ndarray, float]:
        ab = b - a
        ac = c - a
        n = np.cross(ab, ac)
        l_n = np.linalg.norm(n)
        if l_n < 1e-6:
            return a, np.array([0.0, 1.0, 0.0], dtype=np.float32), float(np.linalg.norm(p - a))
        n /= l_n

        # Project point onto plane
        dist_plane = float(np.dot(p - a, n))
        proj = p - dist_plane * n
        dist = float(np.linalg.norm(p - proj))
        return proj, n, dist


class SpatialHashSelfCollision:
    """
    Spatial hashing for cloth self-collision detection with topology-aware neighbor filtering.
    """
    def __init__(self, cell_size: float = 0.03):
        self.cell_size: float = cell_size
        self.grid: Dict[Tuple[int, int, int], List[int]] = {}

    def build(self, positions: np.ndarray):
        self.grid.clear()
        for idx, pos in enumerate(positions):
            cell = (
                int(math.floor(pos[0] / self.cell_size)),
                int(math.floor(pos[1] / self.cell_size)),
                int(math.floor(pos[2] / self.cell_size))
            )
            if cell not in self.grid:
                self.grid[cell] = []
            self.grid[cell].append(idx)

    def find_collisions(self, positions: np.ndarray, exclusion_pairs: Set[Tuple[int, int]], min_dist: float = 0.015) -> List[Tuple[int, int, float]]:
        collisions = []
        for cell, indices in self.grid.items():
            # Check 27 neighboring cells
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    for dz in (-1, 0, 1):
                        neighbor_cell = (cell[0] + dx, cell[1] + dy, cell[2] + dz)
                        if neighbor_cell not in self.grid:
                            continue
                        for i in indices:
                            for j in self.grid[neighbor_cell]:
                                if i >= j:
                                    continue
                                if (i, j) in exclusion_pairs or (j, i) in exclusion_pairs:
                                    continue
                                dist = float(np.linalg.norm(positions[i] - positions[j]))
                                if dist < min_dist:
                                    collisions.append((i, j, dist))
        return collisions
import math
