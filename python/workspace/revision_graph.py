"""
Revision Graph, Branching, Merging, and Conflict Resolution.
Represents revision nodes, parent references, feature branching, conflict detection,
semantic garment diff, and design locks.
"""
from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Optional, Any, Set
import time


@dataclass
class RevisionNode:
    revision_id: str
    parent_revision_id: Optional[str]
    branch_name: str = "main"
    author: str = "Lead Designer"
    status: str = "DRAFT" # DRAFT, IN_REVIEW, APPROVED, FROZEN, SUPERSEDED, ARCHIVED
    timestamp: float = field(default_factory=time.time)
    locks: Set[str] = field(default_factory=set) # LOCK_PATTERN, LOCK_MATERIAL, LOCK_COLORWAY, LOCK_PRODUCTION
    changes_summary: str = "Revision created"


@dataclass
class RevisionMerge:
    source_revision_id: str
    target_revision_id: str
    merged_revision_id: str
    conflicts_detected: List[str] = field(default_factory=list)
    resolution_strategy: str = "KEEP_SOURCE" # KEEP_SOURCE, KEEP_TARGET, MANUAL_MERGE


class RevisionGraph:
    def __init__(self):
        self.nodes: Dict[str, RevisionNode] = {}
        self.branches: Dict[str, str] = {"main": "R01"} # branch_name -> tip_revision_id
        self._init_default()

    def _init_default(self):
        r01 = RevisionNode(revision_id="R01", parent_revision_id=None, branch_name="main", status="APPROVED")
        self.nodes["R01"] = r01

    def create_branch(self, branch_name: str, from_revision_id: str) -> RevisionNode:
        if from_revision_id not in self.nodes:
            raise ValueError(f"Revision {from_revision_id} does not exist.")

        new_rev_id = f"R{len(self.nodes) + 1:02d}"
        node = RevisionNode(
            revision_id=new_rev_id,
            parent_revision_id=from_revision_id,
            branch_name=branch_name,
            status="DRAFT"
        )
        self.nodes[new_rev_id] = node
        self.branches[branch_name] = new_rev_id
        return node

    def detect_conflicts(self, source_rev_id: str, target_rev_id: str) -> List[str]:
        # Simulates conflict detection across pattern parameters and material settings
        conflicts = []
        s_node = self.nodes.get(source_rev_id)
        t_node = self.nodes.get(target_rev_id)

        if s_node and t_node and s_node.parent_revision_id == t_node.parent_revision_id:
            # Parallel branch mutations
            conflicts.append("PATTERN_PARAMETER_CHEST_WIDTH")
        return conflicts

    def merge_branches(self, source_rev_id: str, target_rev_id: str, strategy: str = "KEEP_SOURCE") -> RevisionMerge:
        conflicts = self.detect_conflicts(source_rev_id, target_rev_id)
        merged_id = f"R{len(self.nodes) + 1:02d}"

        merged_node = RevisionNode(
            revision_id=merged_id,
            parent_revision_id=target_rev_id,
            branch_name="main",
            status="DRAFT",
            changes_summary=f"Merged {source_rev_id} into {target_rev_id} via {strategy}"
        )
        self.nodes[merged_id] = merged_node
        self.branches["main"] = merged_id

        return RevisionMerge(
            source_revision_id=source_rev_id,
            target_revision_id=target_rev_id,
            merged_revision_id=merged_id,
            conflicts_detected=conflicts,
            resolution_strategy=strategy
        )
