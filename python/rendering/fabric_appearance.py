"""
Python Fabric Appearance Engine.
Defines visual fabric presets (COTTON, DENIM, SILK, WOOL, POLYESTER, JERSEY),
grainline weave scale and orientation alignment, and PBR surface responses.
"""
from dataclasses import dataclass, field
from enum import Enum
from typing import Dict, List, Tuple, Optional


class FabricVisualPresetType(str, Enum):
    COTTON    = "COTTON"
    DENIM     = "DENIM"
    SILK      = "SILK"
    WOOL      = "WOOL"
    POLYESTER = "POLYESTER"
    JERSEY    = "JERSEY"
    CUSTOM    = "CUSTOM"


@dataclass
class FabricRenderMaterial:
    name: str = "Cotton Standard Visual"
    preset_type: FabricVisualPresetType = FabricVisualPresetType.COTTON
    base_color_rgb: Tuple[float, float, float] = (0.85, 0.82, 0.78)
    roughness: float = 0.75
    metallic: float = 0.0
    sheen: float = 0.05
    weave_scale_mm: float = 1.2
    weave_strength: float = 0.5
    normal_strength: float = 1.0
    thickness_visual_mm: float = 0.8
    enable_two_sided: bool = True
    warp_direction_deg: float = 0.0 # Grainline alignment

    def validate(self) -> Tuple[bool, List[str]]:
        errors = []
        if self.roughness < 0.0 or self.roughness > 1.0:
            errors.append(f"Invalid roughness [0, 1]: {self.roughness}")
        if self.metallic < 0.0 or self.metallic > 1.0:
            errors.append(f"Invalid metallic [0, 1]: {self.metallic}")
        if self.sheen < 0.0 or self.sheen > 1.0:
            errors.append(f"Invalid sheen [0, 1]: {self.sheen}")
        if self.weave_scale_mm <= 0.0:
            errors.append(f"Weave scale must be > 0: {self.weave_scale_mm}")
        return len(errors) == 0, errors


FABRIC_VISUAL_PRESETS: Dict[FabricVisualPresetType, FabricRenderMaterial] = {
    FabricVisualPresetType.COTTON: FabricRenderMaterial(
        name="Cotton Standard", preset_type=FabricVisualPresetType.COTTON,
        base_color_rgb=(0.85, 0.82, 0.78), roughness=0.75, sheen=0.05, weave_scale_mm=1.2
    ),
    FabricVisualPresetType.DENIM: FabricRenderMaterial(
        name="Indigoid Denim", preset_type=FabricVisualPresetType.DENIM,
        base_color_rgb=(0.15, 0.25, 0.45), roughness=0.85, sheen=0.02, weave_scale_mm=2.5
    ),
    FabricVisualPresetType.SILK: FabricRenderMaterial(
        name="Mulberry Silk", preset_type=FabricVisualPresetType.SILK,
        base_color_rgb=(0.92, 0.90, 0.95), roughness=0.25, sheen=0.85, weave_scale_mm=0.5
    ),
    FabricVisualPresetType.WOOL: FabricRenderMaterial(
        name="Woven Wool", preset_type=FabricVisualPresetType.WOOL,
        base_color_rgb=(0.40, 0.38, 0.35), roughness=0.90, sheen=0.01, weave_scale_mm=3.0
    ),
    FabricVisualPresetType.POLYESTER: FabricRenderMaterial(
        name="Technical Polyester", preset_type=FabricVisualPresetType.POLYESTER,
        base_color_rgb=(0.20, 0.60, 0.80), roughness=0.40, sheen=0.30, weave_scale_mm=0.8
    ),
    FabricVisualPresetType.JERSEY: FabricRenderMaterial(
        name="Cotton Jersey", preset_type=FabricVisualPresetType.JERSEY,
        base_color_rgb=(0.70, 0.70, 0.72), roughness=0.65, sheen=0.10, weave_scale_mm=1.0
    ),
}
