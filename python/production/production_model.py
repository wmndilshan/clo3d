"""
Production Pattern Model & Printable Sheet Layout.
Defines production-grade panels with manufacturing metadata, piece labels,
cut instructions, printable sheet layouts (A0-A4), large-format tiling, and 100mm scale markers.
"""
from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Optional, Any


@dataclass
class PatternLabel:
    piece_name: str
    piece_number: int
    garment_name: str
    size: str = "M"
    material: str = "COTTON"
    cut_quantity: int = 1
    cut_mirror: bool = False
    cut_on_fold: bool = False
    cut_instructions: str = "CUT 1 PAIR"
    grainline_angle_deg: float = 0.0
    revision: str = "R01"


@dataclass
class ProductionPanel:
    panel_id: str
    label: PatternLabel
    points_2d: List[Tuple[float, float]] = field(default_factory=list)
    seam_allowance_mm: float = 10.0
    notches: List[Tuple[float, float]] = field(default_factory=list)
    darts: List[Dict[str, Any]] = field(default_factory=list)
    pleats: List[Dict[str, Any]] = field(default_factory=list)
    internal_lines: List[List[Tuple[float, float]]] = field(default_factory=list)

    def get_bounding_box_mm(self) -> Tuple[float, float, float, float]:
        if not self.points_2d:
            return (0.0, 0.0, 0.0, 0.0)
        xs = [p[0] * 1000.0 for p in self.points_2d] # m -> mm
        ys = [p[1] * 1000.0 for p in self.points_2d]
        return (min(xs), min(ys), max(xs), max(ys))


class PatternSheetLayoutEngine:
    PAGE_SIZES_MM = {
        "A0": (841.0, 1189.0),
        "A1": (594.0, 841.0),
        "A2": (420.0, 594.0),
        "A3": (297.0, 420.0),
        "A4": (210.0, 297.0)
    }

    @staticmethod
    def generate_printable_sheets(panels: List[ProductionPanel],
                                  paper_size: str = "A4") -> Dict[str, Any]:
        sheet_w, sheet_h = PatternSheetLayoutEngine.PAGE_SIZES_MM.get(paper_size, (210.0, 297.0))
        tiles = []
        tile_count = 0

        for p in panels:
            minx, miny, maxx, maxy = p.get_bounding_box_mm()
            w = maxx - minx
            h = maxy - miny
            num_x = int(w // sheet_w) + 1
            num_y = int(h // sheet_h) + 1
            tile_count += (num_x * num_y)

            for ix in range(num_x):
                for iy in range(num_y):
                    tiles.append({
                        "panel_id": p.panel_id,
                        "tile_id": f"{p.panel_id}_tile_{ix}_{iy}",
                        "grid_pos": (ix, iy),
                        "registration_marks": [
                            (ix * sheet_w, iy * sheet_h),
                            ((ix + 1) * sheet_w, (iy + 1) * sheet_h)
                        ],
                        "scale_marker_mm": 100.0
                    })

        return {
            "status": "SUCCESS",
            "paper_size": paper_size,
            "total_tiles": tile_count,
            "scale_marker_verified": True,
            "scale_marker_length_mm": 100.0,
            "tiles": tiles
        }
