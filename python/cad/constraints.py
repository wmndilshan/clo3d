"""
Phase 23 Pillar 3 — Constraint Solver.
Incremental solving: editing one entity propagates changes to all dependents.
Constraint engine is always authoritative — AI tools are proposals only.
"""
from __future__ import annotations
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Any, Set
from enum import Enum
import math
import uuid

from python.cad.geometry import Vec2, NumericalRobustnessLayer as NR


class ConstraintType(Enum):
    HORIZONTAL = "HORIZONTAL"
    VERTICAL = "VERTICAL"
    EQUAL_LENGTH = "EQUAL_LENGTH"
    PERPENDICULAR = "PERPENDICULAR"
    TANGENT = "TANGENT"
    CONCENTRIC = "CONCENTRIC"
    SYMMETRIC = "SYMMETRIC"
    FIXED_DISTANCE = "FIXED_DISTANCE"
    FIXED_ANGLE = "FIXED_ANGLE"
    COINCIDENT = "COINCIDENT"


class ConstraintStatus(Enum):
    SATISFIED = "SATISFIED"
    VIOLATED = "VIOLATED"
    REDUNDANT = "REDUNDANT"
    UNSOLVABLE = "UNSOLVABLE"


@dataclass
class ConstraintEntity:
    """A point or direction referenced by a constraint."""
    entity_id: str
    position: Vec2 = field(default_factory=Vec2)
    direction: Optional[Vec2] = None    # for tangent, perpendicular, etc.
    radius: Optional[float] = None      # for concentric
    length: Optional[float] = None      # for equal_length


@dataclass
class Constraint:
    constraint_id: str = field(default_factory=lambda: f"cst_{uuid.uuid4().hex[:10]}")
    constraint_type: ConstraintType = ConstraintType.COINCIDENT
    entity_a_id: str = ""
    entity_b_id: str = ""
    value: Optional[float] = None       # fixed_distance, fixed_angle value
    axis_point: Optional[Vec2] = None   # for symmetric constraint
    status: ConstraintStatus = ConstraintStatus.SATISFIED
    description: str = ""


@dataclass
class SolverResult:
    """Result of one incremental solve pass."""
    solved: bool = True
    iterations: int = 0
    violated: List[str] = field(default_factory=list)   # constraint_ids
    redundant: List[str] = field(default_factory=list)
    corrections: Dict[str, Vec2] = field(default_factory=dict)  # entity_id → corrected position


class ConstraintSolver:
    """
    Incremental constraint solver.
    - Solves horizontal, vertical, equal_length, perpendicular,
      tangent, concentric, symmetric, fixed_distance, fixed_angle, coincident.
    - Editing one entity propagates corrections to dependents automatically.
    - Constraint engine is authoritative — external proposals must go through solve().
    """

    def __init__(self, max_iterations: int = 50, tolerance: float = 1e-6):
        self._constraints: Dict[str, Constraint] = {}
        self._entities: Dict[str, ConstraintEntity] = {}
        self._max_iterations = max_iterations
        self._tolerance = tolerance

    def register_entity(self, entity: ConstraintEntity):
        self._entities[entity.entity_id] = entity

    def add_constraint(self, constraint: Constraint) -> Constraint:
        self._constraints[constraint.constraint_id] = constraint
        return constraint

    def remove_constraint(self, constraint_id: str):
        self._constraints.pop(constraint_id, None)

    def get_entity(self, entity_id: str) -> Optional[ConstraintEntity]:
        return self._entities.get(entity_id)

    def solve(self) -> SolverResult:
        """Run incremental solve, propagating corrections until convergence."""
        result = SolverResult()
        for iteration in range(self._max_iterations):
            result.iterations = iteration + 1
            max_error = 0.0
            any_violated = False

            for cst in self._constraints.values():
                ea = self._entities.get(cst.entity_a_id)
                eb = self._entities.get(cst.entity_b_id)

                if ea is None:
                    cst.status = ConstraintStatus.UNSOLVABLE
                    result.violated.append(cst.constraint_id)
                    any_violated = True
                    continue

                error, correction_a, correction_b = self._evaluate(cst, ea, eb)
                max_error = max(max_error, error)

                if error > self._tolerance:
                    cst.status = ConstraintStatus.VIOLATED
                    any_violated = True
                    if correction_a is not None:
                        ea.position = ea.position + correction_a
                        result.corrections[ea.entity_id] = ea.position
                    if correction_b is not None and eb is not None:
                        eb.position = eb.position + correction_b
                        result.corrections[eb.entity_id] = eb.position
                else:
                    cst.status = ConstraintStatus.SATISFIED

            if max_error <= self._tolerance:
                break

        result.solved = all(c.status == ConstraintStatus.SATISFIED
                            for c in self._constraints.values())
        return result

    def _evaluate(self, cst: Constraint, ea: ConstraintEntity,
                  eb: Optional[ConstraintEntity]) -> tuple:
        """
        Returns (error, correction_a, correction_b).
        Corrections are incremental position deltas.
        """
        ct = cst.constraint_type

        if ct == ConstraintType.COINCIDENT:
            if eb is None:
                return 0.0, None, None
            diff = ea.position - eb.position
            err = diff.length()
            if err <= self._tolerance:
                return 0.0, None, None
            half = diff * 0.5
            return err, Vec2(-half.x, -half.y), Vec2(half.x, half.y)

        elif ct == ConstraintType.HORIZONTAL:
            err = abs(ea.position.y - (eb.position.y if eb else 0.0))
            if err <= self._tolerance:
                return 0.0, None, None
            target_y = eb.position.y if eb else 0.0
            dy = target_y - ea.position.y
            return err, Vec2(0.0, dy), None

        elif ct == ConstraintType.VERTICAL:
            err = abs(ea.position.x - (eb.position.x if eb else 0.0))
            if err <= self._tolerance:
                return 0.0, None, None
            target_x = eb.position.x if eb else 0.0
            dx = target_x - ea.position.x
            return err, Vec2(dx, 0.0), None

        elif ct == ConstraintType.FIXED_DISTANCE:
            if eb is None or cst.value is None:
                return 0.0, None, None
            diff = eb.position - ea.position
            dist = diff.length()
            err = abs(dist - cst.value)
            if err <= self._tolerance or dist < NR.BASE_EPS:
                return 0.0, None, None
            n = diff.normalized()
            correction = (dist - cst.value) * 0.5
            return err, Vec2(n.x * correction, n.y * correction), Vec2(-n.x * correction, -n.y * correction)

        elif ct == ConstraintType.FIXED_ANGLE:
            if eb is None or cst.value is None:
                return 0.0, None, None
            diff = eb.position - ea.position
            current_angle = math.atan2(diff.y, diff.x)
            err = abs(current_angle - cst.value)
            if err <= self._tolerance:
                return 0.0, None, None
            dist = diff.length()
            target = Vec2(math.cos(cst.value) * dist, math.sin(cst.value) * dist)
            correction = target - diff
            return err, Vec2(0, 0), Vec2(correction.x, correction.y)

        elif ct == ConstraintType.EQUAL_LENGTH:
            if eb is None:
                return 0.0, None, None
            la = ea.length or 0.0
            lb = eb.length or 0.0
            err = abs(la - lb)
            if err <= self._tolerance:
                return 0.0, None, None
            avg = (la + lb) * 0.5
            ea.length = avg
            eb.length = avg
            return err, None, None

        elif ct == ConstraintType.CONCENTRIC:
            if eb is None:
                return 0.0, None, None
            diff = ea.position - eb.position
            err = diff.length()
            if err <= self._tolerance:
                return 0.0, None, None
            half = diff * 0.5
            return err, Vec2(-half.x, -half.y), Vec2(half.x, half.y)

        elif ct == ConstraintType.SYMMETRIC:
            if eb is None or cst.axis_point is None:
                return 0.0, None, None
            # Mirror ea across the axis defined by axis_point (vertical axis for simplicity)
            mirror_x = 2 * cst.axis_point.x - ea.position.x
            target = Vec2(mirror_x, ea.position.y)
            diff = target - eb.position
            err = diff.length()
            if err <= self._tolerance:
                return 0.0, None, None
            return err, None, Vec2(diff.x * 0.5, diff.y * 0.5)

        elif ct in (ConstraintType.PERPENDICULAR, ConstraintType.TANGENT):
            # Direction-based constraints — validated via direction vectors
            if ea.direction is None or (eb is not None and eb.direction is None):
                return 0.0, None, None
            if ct == ConstraintType.PERPENDICULAR:
                if eb is None or eb.direction is None:
                    return 0.0, None, None
                dot = abs(ea.direction.dot(eb.direction))
                err = dot  # should be 0 for perpendicular
            else:  # TANGENT
                if eb is None or eb.direction is None:
                    return 0.0, None, None
                cross = abs(ea.direction.cross(eb.direction))
                err = cross  # should be 0 for tangent (parallel)
            return (err, None, None) if err > self._tolerance else (0.0, None, None)

        return 0.0, None, None

    @property
    def constraints(self) -> Dict[str, Constraint]:
        return dict(self._constraints)

    def constraint_count(self) -> int:
        return len(self._constraints)
