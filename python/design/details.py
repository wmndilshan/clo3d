"""
Design Details, Graphic Layers, Embroidery, and Trim Library.
Provides non-destructive GarmentGraphicLayer (2D/3D projection, repeat modes),
EmbroideryDesign metadata, TrimLibrary, and custom design embellishments.
"""
from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Optional, Any
from python.design.materials import ColorDefinition


@dataclass
class GarmentGraphicLayer:
    layer_id: str
    name: str
    image_path: str
    position_uv: Tuple[float, float] = (0.5, 0.5)
    scale: Tuple[float, float] = (1.0, 1.0)
    rotation_deg: float = 0.0
    opacity: float = 1.0
    projection_type: str = "PANEL_2D" # PANEL_2D, SURFACE_3D
    repeat_mode: str = "SINGLE" # SINGLE, ALL_OVER, STRIPE, CHECK, CUSTOM


@dataclass
class EmbroideryDesign:
    embroidery_id: str
    name: str
    placement: str # e.g., "LEFT_CHEST"
    thread_colors: List[ColorDefinition] = field(default_factory=list)
    stitch_density_per_cm2: int = 1200
    width_mm: float = 50.0
    height_mm: float = 50.0


@dataclass
class DesignDetail:
    detail_id: str
    detail_type: str # EMBROIDERY, PRINT, APPLIQUE, PATCH, PLEAT, DART, PIPING, TAPE, LABEL
    name: str
    graphic_layer: Optional[GarmentGraphicLayer] = None
    embroidery: Optional[EmbroideryDesign] = None


class TrimLibrary:
    def __init__(self):
        self.trims: Dict[str, Dict[str, Any]] = {
            "button_15mm": {"name": "Standard 15mm Button", "type": "BUTTON", "diameter_mm": 15.0},
            "zipper_metal_5": {"name": "#5 Metal Zipper", "type": "ZIPPER", "length_cm": 60.0},
            "brand_label_woven": {"name": "Woven Brand Label", "type": "LABEL", "dimensions_mm": (40.0, 20.0)}
        }

    def get_trim(self, trim_id: str) -> Optional[Dict[str, Any]]:
        return self.trims.get(trim_id)
