"""
Phase 23 Pillar 18 — AI Geometry Tools.
Typed tool schema for agent proposals.
Constraint engine remains authoritative — AI proposals only.
"""
from __future__ import annotations
from dataclasses import dataclass, field
from typing import Dict, Any, Optional, List
from enum import Enum

from python.cad.geometry import Vec2, ExactLine, ExactBezier
from python.cad.constraints import ConstraintSolver, Constraint, ConstraintType, ConstraintEntity
from python.cad.validation import GeometryValidator
from python.cad.boolean import BooleanEngine, Panel
from python.cad.topology import TopologyGraph


class CADToolName(Enum):
    ADD_CONSTRAINT = "add_constraint"
    REMOVE_CONSTRAINT = "remove_constraint"
    VALIDATE_GEOMETRY = "validate_geometry"
    OFFSET_CURVE = "offset_curve"
    SPLIT_PANEL = "split_panel"
    MERGE_PANELS = "merge_panels"
    ANALYZE_TOPOLOGY = "analyze_topology"
    REPAIR_GEOMETRY = "repair_geometry"


@dataclass
class CADToolCall:
    tool: CADToolName
    params: Dict[str, Any] = field(default_factory=dict)
    proposed_by: str = "AI_AGENT"  # always AI_AGENT — constraint engine validates


@dataclass
class CADToolResult:
    tool: CADToolName
    success: bool
    output: Dict[str, Any] = field(default_factory=dict)
    issues: List[str] = field(default_factory=list)
    applied: bool = False   # False = proposal only; True = committed by constraint engine


class CADToolDispatcher:
    """
    Dispatches AI tool proposals.
    Constraint engine always validates before any geometry mutation.
    AI proposals are NOT automatically applied.
    """

    def __init__(self, solver: Optional[ConstraintSolver] = None,
                 validator: Optional[GeometryValidator] = None,
                 boolean_engine: Optional[BooleanEngine] = None,
                 topology: Optional[TopologyGraph] = None):
        self._solver = solver or ConstraintSolver()
        self._validator = validator or GeometryValidator()
        self._boolean = boolean_engine or BooleanEngine()
        self._topology = topology or TopologyGraph()

    def dispatch(self, call: CADToolCall) -> CADToolResult:
        """Route tool call to the appropriate handler."""
        handlers = {
            CADToolName.ADD_CONSTRAINT: self._add_constraint,
            CADToolName.REMOVE_CONSTRAINT: self._remove_constraint,
            CADToolName.VALIDATE_GEOMETRY: self._validate_geometry,
            CADToolName.OFFSET_CURVE: self._offset_curve,
            CADToolName.SPLIT_PANEL: self._split_panel,
            CADToolName.MERGE_PANELS: self._merge_panels,
            CADToolName.ANALYZE_TOPOLOGY: self._analyze_topology,
            CADToolName.REPAIR_GEOMETRY: self._repair_geometry,
        }
        handler = handlers.get(call.tool)
        if handler is None:
            return CADToolResult(call.tool, False, issues=["Unknown tool"])
        return handler(call)

    def _add_constraint(self, call: CADToolCall) -> CADToolResult:
        params = call.params
        try:
            ctype = ConstraintType(params.get("constraint_type", "COINCIDENT"))
            cst = Constraint(
                constraint_type=ctype,
                entity_a_id=params.get("entity_a_id", ""),
                entity_b_id=params.get("entity_b_id", ""),
                value=params.get("value"),
            )
            self._solver.add_constraint(cst)
            result = self._solver.solve()
            return CADToolResult(
                call.tool, True,
                output={
                    "constraint_id": cst.constraint_id,
                    "solved": result.solved,
                    "iterations": result.iterations,
                    "violated": result.violated,
                },
                applied=False,  # Proposal — human must confirm
            )
        except Exception as e:
            return CADToolResult(call.tool, False, issues=[str(e)])

    def _remove_constraint(self, call: CADToolCall) -> CADToolResult:
        cid = call.params.get("constraint_id", "")
        self._solver.remove_constraint(cid)
        return CADToolResult(call.tool, True,
                             output={"removed": cid}, applied=False)

    def _validate_geometry(self, call: CADToolCall) -> CADToolResult:
        curves = call.params.get("curves", [])
        issues = self._validator.validate_all(curves)
        return CADToolResult(
            call.tool, True,
            output={
                "issue_count": len(issues),
                "issues": [
                    {"type": i.issue_type, "entity": i.entity_id,
                     "severity": i.severity.value, "desc": i.description}
                    for i in issues
                ],
            },
            applied=False,
        )

    def _offset_curve(self, call: CADToolCall) -> CADToolResult:
        from python.cad.geometry import CurveOffsetEngine
        engine = CurveOffsetEngine()
        params = call.params
        curve = params.get("curve")
        distance = params.get("distance", 0.0)
        if curve is None:
            return CADToolResult(call.tool, False, issues=["No curve provided"])
        if isinstance(curve, ExactLine):
            offset = engine.offset_line(curve, distance)
            return CADToolResult(call.tool, True,
                                 output={"offset_id": offset.entity_id}, applied=False)
        if isinstance(curve, ExactBezier):
            result = engine.offset_bezier(curve, distance)
            return CADToolResult(call.tool, result.valid,
                                 output={"segment_count": len(result.segments),
                                         "self_intersections_removed": result.self_intersections_removed},
                                 issues=result.issues, applied=False)
        return CADToolResult(call.tool, False, issues=["Unsupported curve type"])

    def _split_panel(self, call: CADToolCall) -> CADToolResult:
        params = call.params
        panel = params.get("panel")
        line_data = params.get("split_line", {})
        if panel is None:
            return CADToolResult(call.tool, False, issues=["No panel provided"])
        split_line = ExactLine(
            p0=Vec2(**line_data.get("p0", {"x": 0, "y": 0})),
            p1=Vec2(**line_data.get("p1", {"x": 1, "y": 0})),
        )
        result = self._boolean.split(panel, split_line)
        return CADToolResult(
            call.tool, True,
            output={"panel_count": len(result.panels),
                    "metadata_preserved": result.metadata_preserved},
            applied=False,
        )

    def _merge_panels(self, call: CADToolCall) -> CADToolResult:
        panels = call.params.get("panels", [])
        if len(panels) < 2:
            return CADToolResult(call.tool, False, issues=["Need at least 2 panels"])
        result = self._boolean.merge(panels)
        return CADToolResult(
            call.tool, True,
            output={"merged_panel_id": result.panels[0].panel_id
                    if result.panels else None},
            applied=False,
        )

    def _analyze_topology(self, call: CADToolCall) -> CADToolResult:
        issues = self._topology.validate()
        return CADToolResult(
            call.tool, True,
            output={
                "euler_characteristic": self._topology.euler_characteristic(),
                "vertices": self._topology.vertex_count,
                "edges": self._topology.edge_count,
                "faces": self._topology.face_count,
                "issue_count": len(issues),
                "issues": [{"type": i.issue_type, "entity": i.entity_id}
                           for i in issues],
            },
            applied=False,
        )

    def _repair_geometry(self, call: CADToolCall) -> CADToolResult:
        """
        Propose repairs for detected issues.
        Actual mutation requires human approval.
        """
        curves = call.params.get("curves", [])
        issues = self._validator.validate_all(curves)
        repairs = []
        for issue in issues:
            if issue.issue_type == "TINY_EDGE":
                repairs.append({"action": "DELETE", "entity_id": issue.entity_id,
                                 "reason": "TINY_EDGE"})
            elif issue.issue_type == "SELF_INTERSECTION":
                repairs.append({"action": "SPLIT_AT_INTERSECTION",
                                 "entity_id": issue.entity_id})
        return CADToolResult(
            call.tool, True,
            output={"proposed_repairs": repairs,
                    "repair_count": len(repairs)},
            applied=False,  # Proposals only
        )
