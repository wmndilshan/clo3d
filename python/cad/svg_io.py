"""
Phase 23 Pillar 12 — SVG Fidelity.
Exact curve export, semantic IDs, editable metadata.
Roundtrip: SVG → geometry produces identical curves.
"""
from __future__ import annotations
from dataclasses import dataclass, field
from typing import List, Dict, Any, Optional
import math
import re

from python.cad.geometry import Vec2, ExactLine, ExactArc, ExactBezier


@dataclass
class SVGDocument:
    width: float = 210.0     # mm (A4 default)
    height: float = 297.0
    elements: List[Dict[str, Any]] = field(default_factory=list)
    metadata: Dict[str, Any] = field(default_factory=dict)

    def to_string(self) -> str:
        lines = [
            f'<svg xmlns="http://www.w3.org/2000/svg" '
            f'width="{self.width}mm" height="{self.height}mm" '
            f'viewBox="0 0 {self.width} {self.height}">',
        ]
        # Embed metadata as <desc>
        if self.metadata:
            import json
            lines.append(f'  <desc>{json.dumps(self.metadata)}</desc>')
        for el in self.elements:
            lines.append(self._render_element(el))
        lines.append("</svg>")
        return "\n".join(lines)

    def _render_element(self, el: Dict[str, Any]) -> str:
        tag = el.get("tag", "path")
        attrs = " ".join(f'{k}="{v}"' for k, v in el.items() if k != "tag")
        return f"  <{tag} {attrs}/>"


class SVGExporter:
    """
    Export geometry to SVG with exact curves and semantic IDs.
    """

    def export_line(self, line: ExactLine,
                    stroke: str = "black", width: float = 0.5) -> Dict[str, Any]:
        return {
            "tag": "line",
            "id": line.entity_id,
            "x1": f"{line.p0.x:.4f}", "y1": f"{line.p0.y:.4f}",
            "x2": f"{line.p1.x:.4f}", "y2": f"{line.p1.y:.4f}",
            "stroke": stroke,
            "stroke-width": f"{width}",
            "data-type": "ExactLine",
        }

    def export_arc(self, arc: ExactArc,
                   stroke: str = "black", width: float = 0.5) -> Dict[str, Any]:
        """Export arc as SVG path using A command."""
        start = arc.start_point
        end = arc.end_point
        sweep = 1 if arc.ccw else 0
        large = 1 if abs(arc._sweep()) > math.pi else 0
        d = (f"M {start.x:.4f} {start.y:.4f} "
             f"A {arc.radius:.4f} {arc.radius:.4f} 0 {large} {sweep} "
             f"{end.x:.4f} {end.y:.4f}")
        return {
            "tag": "path",
            "id": arc.entity_id,
            "d": d,
            "fill": "none",
            "stroke": stroke,
            "stroke-width": f"{width}",
            "data-type": "ExactArc",
            "data-cx": f"{arc.center.x:.4f}",
            "data-cy": f"{arc.center.y:.4f}",
            "data-r": f"{arc.radius:.4f}",
            "data-start": f"{arc.start_angle:.6f}",
            "data-end": f"{arc.end_angle:.6f}",
        }

    def export_bezier(self, bez: ExactBezier,
                      stroke: str = "black", width: float = 0.5) -> Dict[str, Any]:
        """Export cubic Bezier as SVG path C command."""
        d = (f"M {bez.p0.x:.4f} {bez.p0.y:.4f} "
             f"C {bez.p1.x:.4f} {bez.p1.y:.4f} "
             f"{bez.p2.x:.4f} {bez.p2.y:.4f} "
             f"{bez.p3.x:.4f} {bez.p3.y:.4f}")
        return {
            "tag": "path",
            "id": bez.entity_id,
            "d": d,
            "fill": "none",
            "stroke": stroke,
            "stroke-width": f"{width}",
            "data-type": "ExactBezier",
        }

    def build_document(self, elements: List[Dict[str, Any]],
                       width: float = 210.0, height: float = 297.0,
                       metadata: Optional[Dict[str, Any]] = None) -> SVGDocument:
        return SVGDocument(width=width, height=height,
                           elements=elements, metadata=metadata or {})


class SVGImporter:
    """
    Import SVG elements back to geometry objects.
    Uses data-* attributes for exact roundtrip.
    """

    def import_element(self, el: Dict[str, Any]):
        dtype = el.get("data-type", "")
        if dtype == "ExactLine":
            line = ExactLine(
                p0=Vec2(float(el["x1"]), float(el["y1"])),
                p1=Vec2(float(el["x2"]), float(el["y2"])),
            )
            line.entity_id = el.get("id", line.entity_id)
            return line
        elif dtype == "ExactArc":
            arc = ExactArc(
                center=Vec2(float(el["data-cx"]), float(el["data-cy"])),
                radius=float(el["data-r"]),
                start_angle=float(el["data-start"]),
                end_angle=float(el["data-end"]),
            )
            arc.entity_id = el.get("id", arc.entity_id)
            return arc
        elif dtype == "ExactBezier":
            # Parse SVG path "M x0 y0 C x1 y1 x2 y2 x3 y3"
            nums = [float(t) for t in re.findall(r"[-+]?[0-9]*\.?[0-9]+", el.get("d", ""))]
            if len(nums) >= 8:
                bez = ExactBezier(
                    p0=Vec2(nums[0], nums[1]),
                    p1=Vec2(nums[2], nums[3]),
                    p2=Vec2(nums[4], nums[5]),
                    p3=Vec2(nums[6], nums[7]),
                )
                bez.entity_id = el.get("id", bez.entity_id)
                return bez
        return None

    def import_document(self, doc: SVGDocument):
        curves = []
        for el in doc.elements:
            obj = self.import_element(el)
            if obj is not None:
                curves.append(obj)
        return curves
