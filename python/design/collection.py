"""
Collection Model, Looks, Multi-Garment Outfits, and Collection Palettes.
Defines Collection, Look (multi-garment outfits with collision priority),
CollectionPalette, and palette consistency validators.
"""
from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Optional, Any
from python.design.materials import ColorDefinition


@dataclass
class Look:
    look_id: str
    name: str
    season: str
    garment_colorway_map: Dict[str, str] = field(default_factory=dict) # garment_id -> colorway_id
    layer_collision_priority: List[str] = field(default_factory=list) # garment_ids in order (inner -> outer)
    avatar_pose: str = "T-POSE"
    render_preset: str = "STUDIO"


@dataclass
class CollectionPalette:
    palette_name: str
    primary_colors: List[ColorDefinition] = field(default_factory=list)
    secondary_colors: List[ColorDefinition] = field(default_factory=list)
    accent_colors: List[ColorDefinition] = field(default_factory=list)
    neutral_colors: List[ColorDefinition] = field(default_factory=list)

    def validate_color_in_palette(self, color: ColorDefinition) -> bool:
        all_colors = self.primary_colors + self.secondary_colors + self.accent_colors + self.neutral_colors
        return any(c.hex_code.upper() == color.hex_code.upper() for c in all_colors)


@dataclass
class Collection:
    collection_id: str
    name: str
    season: str = "Summer 2027"
    year: int = 2027
    theme: str = "Modern Utility"
    description: str = "Professional active fashion line"
    design_ids: List[str] = field(default_factory=list)
    looks: List[Look] = field(default_factory=list)
    palette: Optional[CollectionPalette] = None
