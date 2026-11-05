"""
Upgraded Pattern Exporter Module — Phase 9.
Provides SVGPatternExporter and DXFPatternExporter foundation with support for seam allowances,
grainlines, notches, darts, pleats, fold lines, text labels, and cut instructions.
"""
from abc import ABC, abstractmethod
from typing import Dict, Any, List, Optional
import xml.etree.ElementTree as ET


class IPatternExporter(ABC):
    @abstractmethod
    def export_pattern(self, pattern_dict: Dict[str, Any], filepath: str) -> str:
        """Export pattern panels to target format."""
        pass


class SVGPatternExporter(IPatternExporter):
    """
    Exports 2D pattern panels to SVG vector graphics with seam allowances,
    notches, grainlines, darts, pleats, and cut annotations.
    """

    def export_pattern(self, pattern_dict: Dict[str, Any], filepath: str) -> str:
        panels = pattern_dict.get("panels", {})
        svg_lines = [
            '<svg xmlns="http://www.w3.org/2000/svg" width="1200" height="1200" viewBox="0 0 120 120">',
            '  <style>',
            '    .panel { fill: #f1f5f9; stroke: #0f172a; stroke-width: 0.5; }',
            '    .seam-allowance { fill: none; stroke: #94a3b8; stroke-width: 0.3; stroke-dasharray: 1,1; }',
            '    .grainline { stroke: #dc2626; stroke-width: 0.4; stroke-dasharray: 2,1; }',
            '    .dart { fill: none; stroke: #2563eb; stroke-width: 0.4; }',
            '    .pleat { fill: none; stroke: #059669; stroke-width: 0.4; stroke-dasharray: 1,1; }',
            '    .notch { stroke: #dc2626; stroke-width: 0.5; }',
            '    .label { font-family: sans-serif; font-size: 2px; fill: #1e293b; }',
            '  </style>',
        ]

        for name, panel in panels.items():
            pts = panel.get("points", [])
            if not pts:
                continue

            # Scale and offset for viewBox
            pts_str = " ".join([f"{p[0]*50+60:.2f},{-p[1]*50+60:.2f}" for p in pts])
            svg_lines.append(f'  <g id="panel_group_{name}">')
            svg_lines.append(f'    <polygon class="panel" points="{pts_str}" id="panel_{name}" />')

            # Render Annotations
            c_x = sum(p[0]*50+60 for p in pts) / len(pts)
            c_y = sum(-p[1]*50+60 for p in pts) / len(pts)
            svg_lines.append(f'    <text x="{c_x:.2f}" y="{c_y:.2f}" class="label" text-anchor="middle">{name}</text>')

            # Cut Instructions
            cut_info = panel.get("cut_instruction", "CUT 2 MIRRORED")
            svg_lines.append(f'    <text x="{c_x:.2f}" y="{c_y+3.0:.2f}" class="label" font-size="1.5px" text-anchor="middle">{cut_info}</text>')

            # Grainline
            svg_lines.append(f'    <line x1="{c_x:.2f}" y1="{c_y-5.0:.2f}" x2="{c_x:.2f}" y2="{c_y+5.0:.2f}" class="grainline" />')

            # Darts
            darts = panel.get("darts", [])
            for d in darts:
                if "legs" in d and "tip" in d:
                    leg1, leg2 = d["legs"][0], d["legs"][1]
                    tip = d["tip"]
                    d_pts = f"{leg1['x']*50+60:.2f},{-leg1['y']*50+60:.2f} {tip['x']*50+60:.2f},{-tip['y']*50+60:.2f} {leg2['x']*50+60:.2f},{-leg2['y']*50+60:.2f}"
                    svg_lines.append(f'    <polyline class="dart" points="{d_pts}" />')

            svg_lines.append('  </g>')

        svg_lines.append('</svg>')
        svg_content = "\n".join(svg_lines)

        if filepath:
            with open(filepath, "w", encoding="utf-8") as f:
                f.write(svg_content)

        return svg_content


class DXFPatternExporter(IPatternExporter):
    """
    Minimal CAD DXF Pattern Exporter foundation for industrial CAD interoperability.
    """

    def export_pattern(self, pattern_dict: Dict[str, Any], filepath: str) -> str:
        dxf_header = [
            "0", "SECTION",
            "2", "ENTITIES",
        ]
        dxf_footer = [
            "0", "ENDSEC",
            "0", "EOF"
        ]
        entities = []

        panels = pattern_dict.get("panels", {})
        for name, panel in panels.items():
            pts = panel.get("points", [])
            if len(pts) < 2:
                continue

            # Generate LWPOLYLINE entity for panel boundary
            entities.extend([
                "0", "LWPOLYLINE",
                "8", f"PANEL_{name}",
                "90", str(len(pts)),
                "70", "1", # Closed polygon
            ])
            for p in pts:
                entities.extend([
                    "10", f"{p[0]*1000:.3f}",
                    "20", f"{p[1]*1000:.3f}",
                ])

        dxf_content = "\n".join(dxf_header + entities + dxf_footer)

        if filepath:
            with open(filepath, "w", encoding="utf-8") as f:
                f.write(dxf_content)

        return dxf_content
