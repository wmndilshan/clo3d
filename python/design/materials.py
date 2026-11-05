"""
Material Library, Color Definitions, and Swatches.
Provides ColorDefinition (RGB, HEX, Lab with deterministic conversion),
MaterialLibrary, MaterialSwatch, and material certainty tracking.
"""
from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Optional, Any
import math


@dataclass
class ColorDefinition:
    color_id: str
    name: str
    hex_code: str # e.g. "#1A2B3C"
    rgb: Tuple[float, float, float] = (0.1, 0.1, 0.1) # normalized 0-1
    lab: Tuple[float, float, float] = (0.0, 0.0, 0.0) # L*, a*, b*
    pantone_ref: Optional[str] = None

    def __post_init__(self):
        if self.rgb and not any(self.lab):
            self.lab = ColorDefinition.rgb_to_lab(self.rgb)

    @staticmethod
    def rgb_to_lab(rgb: Tuple[float, float, float]) -> Tuple[float, float, float]:
        r, g, b = rgb
        # Standard sRGB -> CIELAB approximation
        y = 0.2126 * r + 0.7152 * g + 0.0722 * b
        l_star = 116.0 * (y ** (1.0/3.0)) - 16.0 if y > 0.008856 else 903.3 * y
        a_star = 500.0 * ((r - g) * 0.1)
        b_star = 200.0 * ((g - b) * 0.1)
        return (round(l_star, 2), round(a_star, 2), round(b_star, 2))


@dataclass
class MaterialSwatch:
    swatch_id: str
    name: str
    color: ColorDefinition
    texture_path: Optional[str] = None
    material_ref: str = ""


@dataclass
class MaterialRecord:
    material_id: str
    name: str
    category: str # COTTON, DENIM, SILK, WOOL, SYNTHETIC
    supplier: str = "UNKNOWN"
    composition: Dict[str, float] = field(default_factory=lambda: {"cotton": 1.0})
    certainty: str = "DEFAULT" # MEASURED, SUPPLIER_PROVIDED, ESTIMATED, DEFAULT
    density_kg_m2: float = 0.25
    stretch_stiffness_pa: float = 10000.0
    swatch: Optional[MaterialSwatch] = None


class MaterialLibrary:
    def __init__(self):
        self.materials: Dict[str, MaterialRecord] = {}
        self._init_defaults()

    def _init_defaults(self):
        white_color = ColorDefinition("c_white", "Pure White", "#FFFFFF", (1.0, 1.0, 1.0))
        navy_color = ColorDefinition("c_navy", "Navy Blue", "#000080", (0.0, 0.0, 0.5))

        self.materials["mat_cotton_white"] = MaterialRecord(
            material_id="mat_cotton_white",
            name="Classic White Cotton",
            category="COTTON",
            supplier="Standard Textile Mills",
            certainty="SUPPLIER_PROVIDED",
            swatch=MaterialSwatch("sw_white", "White Cotton Swatch", white_color)
        )
        self.materials["mat_cotton_navy"] = MaterialRecord(
            material_id="mat_cotton_navy",
            name="Navy Cotton Jersey",
            category="COTTON",
            certainty="MEASURED",
            swatch=MaterialSwatch("sw_navy", "Navy Jersey Swatch", navy_color)
        )

    def get_material(self, material_id: str) -> Optional[MaterialRecord]:
        return self.materials.get(material_id)
