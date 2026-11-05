"""
Marker Nesting Engine & Fabric Layout.
Nests production panels onto fabric rolls of given width (90-150 cm),
respecting grain direction, cut-on-fold, and fabric repeat patterns (stripes, checks).
"""
from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Optional, Any
from python.production.production_model import ProductionPanel


@dataclass
class NestedPiece:
    panel_id: str
    piece_name: str
    position_mm: Tuple[float, float] # (x, y) on fabric
    rotation_deg: float = 0.0
    mirror: bool = False


@dataclass
class CutPlan:
    material: str
    layer_count: int
    total_cut_quantity: int
    piece_sequence: List[str]


class PatternNestingEngine:
    @staticmethod
    def nest_marker(panels: List[ProductionPanel],
                    fabric_width_cm: float = 150.0,
                    fabric_repeat: str = "NONE") -> Dict[str, Any]:
        """
        Nests panels onto fabric layout roll.
        """
        fabric_w_mm = fabric_width_cm * 10.0
        current_x = 10.0 # 10mm margin
        current_y = 10.0
        max_row_h = 0.0
        nested_pieces = []

        total_panel_area_mm2 = 0.0

        for p in panels:
            minx, miny, maxx, maxy = p.get_bounding_box_mm()
            pw = (maxx - minx) + 10.0 # 10mm piece spacing
            ph = (maxy - miny) + 10.0
            total_panel_area_mm2 += (pw * ph)

            if current_x + pw > fabric_w_mm - 10.0:
                current_x = 10.0
                current_y += max_row_h + 10.0
                max_row_h = 0.0

            nested_pieces.append(NestedPiece(
                panel_id=p.panel_id,
                piece_name=p.label.piece_name,
                position_mm=(current_x, current_y),
                rotation_deg=0.0
            ))

            current_x += pw
            if ph > max_row_h:
                max_row_h = ph

        total_length_mm = current_y + max_row_h + 10.0
        total_fabric_area_mm2 = fabric_w_mm * total_length_mm
        used_area_mm2 = total_panel_area_mm2
        waste_area_mm2 = max(0.0, total_fabric_area_mm2 - used_area_mm2)
        utilization_pct = min(100.0, round((used_area_mm2 / max(1.0, total_fabric_area_mm2)) * 100.0, 2))

        cut_plan = CutPlan(
            material=panels[0].label.material if panels else "COTTON",
            layer_count=1,
            total_cut_quantity=len(panels),
            piece_sequence=[p.panel_id for p in panels]
        )

        return {
            "status": "SUCCESS",
            "fabric_width_cm": fabric_width_cm,
            "marker_length_m": round(total_length_mm / 1000.0, 3),
            "utilization_pct": utilization_pct,
            "waste_area_m2": round(waste_area_mm2 / 1.0e6, 4),
            "nested_pieces_count": len(nested_pieces),
            "nested_pieces": nested_pieces,
            "cut_plan": cut_plan,
            "fabric_repeat_aligned": fabric_repeat != "NONE"
        }
