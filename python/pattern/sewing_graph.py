"""
Dedicated SewingGraph and SewingInstruction Architecture for Phase 9.
Separates assembly instructions and dependency ordering from structural ConstructionGraph.
"""
from enum import Enum
from typing import Dict, List, Optional, Any, Set, Tuple
from pydantic import BaseModel, Field

from python.pattern.sewing.types import (
    SeamType, Notch, EasingProfile, SeamLengthAnalysis
)


class SewingInstructionStatus(str, Enum):
    VALID      = "VALID"
    WARNING    = "WARNING"
    INVALID    = "INVALID"
    UNCHECKED  = "UNCHECKED"


class SewingInstruction(BaseModel):
    id: str
    source_panel: str
    source_edge: str
    target_panel: str
    target_edge: str
    seam_type: SeamType = SeamType.STANDARD
    direction: str = "FORWARD"
    matching_rule: str = "DIRECT"
    easing: EasingProfile = Field(default_factory=EasingProfile)
    notches: List[Notch] = Field(default_factory=list)
    status: SewingInstructionStatus = SewingInstructionStatus.UNCHECKED


class SewOperationType(str, Enum):
    SEW    = "SEW"
    FOLD   = "FOLD"
    GATHER = "GATHER"
    EASE   = "EASE"
    ATTACH = "ATTACH"
    PRESS  = "PRESS"
    CUT    = "CUT"


class SewOperation(BaseModel):
    operation_id: str
    type: SewOperationType = SewOperationType.SEW
    name: str
    inputs: List[str] = Field(default_factory=list)  # Panel/Seam IDs
    outputs: List[str] = Field(default_factory=list) # Resulting Sub-assemblies
    dependencies: List[str] = Field(default_factory=list) # Operation IDs
    status: str = "PENDING"


class SewingGraph(BaseModel):
    """
    SewingGraph tracks how pattern pieces are assembled in order.
    """
    instructions: List[SewingInstruction] = Field(default_factory=list)
    operations: Dict[str, SewOperation] = Field(default_factory=dict)
    operation_order: List[str] = Field(default_factory=list)

    def add_instruction(self, instruction: SewingInstruction):
        self.instructions.append(instruction)

    def add_operation(self, op: SewOperation):
        self.operations[op.operation_id] = op
        if op.operation_id not in self.operation_order:
            self.operation_order.append(op.operation_id)

    def validate_dependency_cycles(self) -> Tuple[bool, List[str]]:
        """
        Check for topological sorting & cycle detection in sewing operations.
        """
        visited: Set[str] = set()
        rec_stack: Set[str] = set()
        cycles: List[str] = []

        def dfs(node: str):
            visited.add(node)
            rec_stack.add(node)

            op = self.operations.get(node)
            if op:
                for dep in op.dependencies:
                    if dep not in visited:
                        dfs(dep)
                    elif dep in rec_stack:
                        cycles.append(f"Cycle detected: {node} -> {dep}")

            rec_stack.remove(node)

        for op_id in self.operations:
            if op_id not in visited:
                dfs(op_id)

        return (len(cycles) == 0, cycles)

    def generate_default_sewing_plan(self) -> List[str]:
        """
        Generate a real topological ordering of sewing operations (Kahn's
        algorithm), so every operation is scheduled strictly after all of
        its dependencies. The previous implementation sorted by
        `len(op.dependencies)` alone, which is NOT a topological sort: a
        diamond-shaped dependency graph (e.g. A -> B, A -> C -> D -> E,
        with F depending on both B and E) can have a node with fewer
        listed dependencies actually depend, transitively, on a node with
        more — sorting by count alone can then schedule the dependent
        operation before its dependency actually appears earlier in a
        longer chain. Kahn's algorithm respects the real dependency DAG
        regardless of chain length.

        Raises ValueError if the dependency graph contains a cycle or
        references a dependency operation_id that was never added — a
        broken/cyclic graph must not silently produce a plausible-looking
        but wrong plan (fail closed, see Phase 27 Rule 6).
        """
        for op in self.operations.values():
            for dep in op.dependencies:
                if dep not in self.operations:
                    raise ValueError(
                        f"Operation '{op.operation_id}' depends on unknown "
                        f"operation_id '{dep}'"
                    )

        in_degree: Dict[str, int] = {op_id: 0 for op_id in self.operations}
        dependents: Dict[str, List[str]] = {op_id: [] for op_id in self.operations}
        for op in self.operations.values():
            in_degree[op.operation_id] = len(op.dependencies)
            for dep in op.dependencies:
                dependents[dep].append(op.operation_id)

        # Deterministic tie-break: process ready nodes in the order their
        # operations were originally added (self.operations preserves
        # insertion order in Python 3.7+), not an arbitrary set iteration
        # order, so the same graph always produces the same plan.
        insertion_order = list(self.operations.keys())
        ready = [op_id for op_id in insertion_order if in_degree[op_id] == 0]
        order: List[str] = []

        while ready:
            node = ready.pop(0)
            order.append(node)
            for dependent in dependents[node]:
                in_degree[dependent] -= 1
                if in_degree[dependent] == 0:
                    ready.append(dependent)

        if len(order) != len(self.operations):
            remaining = [op_id for op_id in self.operations if op_id not in order]
            raise ValueError(
                f"Sewing operation dependency graph contains a cycle; "
                f"could not order: {remaining}"
            )

        self.operation_order = order
        return order
