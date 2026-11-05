"""
Asset Registry, Content Hashing, and Dependency Graph.
Tracks platform assets with SHA256 content hashing, deduplication,
and dependency graph invalidation (CURRENT, STALE, INVALID).
"""
from dataclasses import dataclass, field
from typing import List, Dict, Set, Optional, Any
import hashlib
import time


@dataclass
class AssetRecord:
    asset_id: str
    asset_type: str # GARMENT, PATTERN, AVATAR, MATERIAL, RENDER, IMAGE, TECH_PACK, BOM, MARKER, EXPORT
    revision_id: str
    owner_id: str
    content_hash: str
    status: str = "CURRENT" # CURRENT, STALE, INVALID
    created_at: float = field(default_factory=time.time)
    updated_at: float = field(default_factory=time.time)


class AssetDependencyGraph:
    def __init__(self):
        self.dependencies: Dict[str, Set[str]] = {} # asset_id -> set of dependency asset_ids
        self.dependents: Dict[str, Set[str]] = {} # asset_id -> set of dependent asset_ids
        self.assets: Dict[str, AssetRecord] = {}

    def register_asset(self, asset: AssetRecord) -> None:
        self.assets[asset.asset_id] = asset
        if asset.asset_id not in self.dependencies:
            self.dependencies[asset.asset_id] = set()
        if asset.asset_id not in self.dependents:
            self.dependents[asset.asset_id] = set()

    def add_dependency(self, dependent_id: str, dependency_id: str) -> None:
        if dependent_id in self.assets and dependency_id in self.assets:
            self.dependencies[dependent_id].add(dependency_id)
            self.dependents[dependency_id].add(dependent_id)

    def invalidate_downstream(self, upstream_asset_id: str) -> List[str]:
        invalidated = []
        stack = list(self.dependents.get(upstream_asset_id, set()))
        visited = set()

        while stack:
            curr_id = stack.pop()
            if curr_id not in visited:
                visited.add(curr_id)
                if curr_id in self.assets:
                    self.assets[curr_id].status = "STALE"
                    invalidated.append(curr_id)
                stack.extend(self.dependents.get(curr_id, set()))

        return invalidated

    @staticmethod
    def compute_content_hash(data_bytes: bytes) -> str:
        return hashlib.sha256(data_bytes).hexdigest()
