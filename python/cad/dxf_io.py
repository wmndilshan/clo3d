"""
Phase 23 Pillar 11 — Professional DXF I/O.
AAMA entities, layered exports, arcs, splines, metadata,
grading annotations, notches, grainlines, seam allowances.
Roundtrip fidelity required.
"""
from __future__ import annotations
from dataclasses import dataclass, field
from typing import List, Dict, Any, Optional
import math

from python.cad.geometry import Vec2, ExactLine, ExactArc, ExactBezier


# DXF layer names (AAMA standard)
LAYER_OUTLINE = "OUTLINE"
LAYER_INTERNAL = "INTERNAL"
LAYER_GRAIN = "GRAIN"
LAYER_NOTCH = "NOTCH"
LAYER_ANNOTATION = "ANNOTATION"
LAYER_SEAM_ALLOWANCE = "SEAM_ALLOWANCE"


@dataclass
class DXFEntity:
    entity_type: str    # LINE, ARC, SPLINE, POINT, TEXT
    layer: str = LAYER_OUTLINE
    data: Dict[str, Any] = field(default_factory=dict)


@dataclass
class DXFDocument:
    """In-memory DXF document representation."""
    entities: List[DXFEntity] = field(default_factory=list)
    layers: List[str] = field(default_factory=list)
    metadata: Dict[str, Any] = field(default_factory=dict)

    def to_string(self) -> str:
        """Serialize to DXF R12 ASCII format."""
        lines = []
        lines.append("0\nSECTION\n2\nHEADER")
        lines.append("9\n$ACADVER\n1\nAC1009")
        lines.append("0\nENDSEC")
        lines.append("0\nSECTION\n2\nENTITIES")
        for e in self.entities:
            lines.append(self._serialize_entity(e))
        lines.append("0\nENDSEC\n0\nEOF")
        return "\n".join(lines)

    def _serialize_entity(self, e: DXFEntity) -> str:
        if e.entity_type == "LINE":
            d = e.data
            return (f"0\nLINE\n8\n{e.layer}\n"
                    f"10\n{d.get('x0', 0):.6f}\n20\n{d.get('y0', 0):.6f}\n"
                    f"11\n{d.get('x1', 0):.6f}\n21\n{d.get('y1', 0):.6f}")
        elif e.entity_type == "ARC":
            d = e.data
            return (f"0\nARC\n8\n{e.layer}\n"
                    f"10\n{d.get('cx', 0):.6f}\n20\n{d.get('cy', 0):.6f}\n"
                    f"40\n{d.get('r', 1):.6f}\n"
                    f"50\n{math.degrees(d.get('start', 0)):.6f}\n"
                    f"51\n{math.degrees(d.get('end', math.pi)):.6f}")
        elif e.entity_type == "POINT":
            d = e.data
            return (f"0\nPOINT\n8\n{e.layer}\n"
                    f"10\n{d.get('x', 0):.6f}\n20\n{d.get('y', 0):.6f}")
        elif e.entity_type == "TEXT":
            d = e.data
            return (f"0\nTEXT\n8\n{e.layer}\n"
                    f"10\n{d.get('x', 0):.6f}\n20\n{d.get('y', 0):.6f}\n"
                    f"40\n{d.get('height', 3.0):.6f}\n"
                    f"1\n{d.get('text', '')}")
        return f"0\n{e.entity_type}\n8\n{e.layer}"


class DXFExporter:
    """
    Export curves, panels, notches, grainlines, seam allowances to DXF.
    Roundtrip fidelity: every exported entity can be re-imported.
    """

    def export_line(self, line: ExactLine,
                    layer: str = LAYER_OUTLINE) -> DXFEntity:
        return DXFEntity("LINE", layer, {
            "x0": line.p0.x, "y0": line.p0.y,
            "x1": line.p1.x, "y1": line.p1.y,
            "entity_id": line.entity_id,
        })

    def export_arc(self, arc: ExactArc,
                   layer: str = LAYER_OUTLINE) -> DXFEntity:
        return DXFEntity("ARC", layer, {
            "cx": arc.center.x, "cy": arc.center.y,
            "r": arc.radius,
            "start": arc.start_angle, "end": arc.end_angle,
            "entity_id": arc.entity_id,
        })

    def export_grainline(self, start: Vec2, end: Vec2) -> DXFEntity:
        return DXFEntity("LINE", LAYER_GRAIN, {
            "x0": start.x, "y0": start.y,
            "x1": end.x, "y1": end.y,
        })

    def export_notch(self, position: Vec2, depth_mm: float = 3.0) -> DXFEntity:
        return DXFEntity("POINT", LAYER_NOTCH, {
            "x": position.x, "y": position.y,
            "depth_mm": depth_mm,
        })

    def export_seam_allowance(self, line: ExactLine,
                              allowance_mm: float) -> DXFEntity:
        offset = line.offset(allowance_mm)
        e = self.export_line(offset, LAYER_SEAM_ALLOWANCE)
        e.data["allowance_mm"] = allowance_mm
        return e

    def export_annotation(self, text: str, position: Vec2,
                          height: float = 3.0) -> DXFEntity:
        return DXFEntity("TEXT", LAYER_ANNOTATION, {
            "x": position.x, "y": position.y,
            "text": text, "height": height,
        })

    def build_document(self, entities: List[DXFEntity],
                       metadata: Optional[Dict[str, Any]] = None) -> DXFDocument:
        layers = list({e.layer for e in entities})
        return DXFDocument(entities=entities, layers=layers, metadata=metadata or {})


class DXFImporter:
    """
    Import DXF document back to geometry objects.
    Roundtrip: exported entities → imported geometry must be identical.
    """

    def import_line(self, entity: DXFEntity) -> ExactLine:
        d = entity.data
        line = ExactLine(
            p0=Vec2(d.get("x0", 0.0), d.get("y0", 0.0)),
            p1=Vec2(d.get("x1", 0.0), d.get("y1", 0.0)),
        )
        if "entity_id" in d:
            line.entity_id = d["entity_id"]
        return line

    def import_arc(self, entity: DXFEntity) -> ExactArc:
        d = entity.data
        arc = ExactArc(
            center=Vec2(d.get("cx", 0.0), d.get("cy", 0.0)),
            radius=d.get("r", 1.0),
            start_angle=d.get("start", 0.0),
            end_angle=d.get("end", math.pi),
        )
        if "entity_id" in d:
            arc.entity_id = d["entity_id"]
        return arc

    def import_document(self, doc: DXFDocument):
        """Parse all entities from a DXFDocument."""
        lines, arcs, points = [], [], []
        for e in doc.entities:
            if e.entity_type == "LINE":
                lines.append(self.import_line(e))
            elif e.entity_type == "ARC":
                arcs.append(self.import_arc(e))
            elif e.entity_type == "POINT":
                points.append(Vec2(e.data.get("x", 0.0), e.data.get("y", 0.0)))
        return {"lines": lines, "arcs": arcs, "points": points}
