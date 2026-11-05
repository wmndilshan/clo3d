"""
Python Cloth & Render Level-of-Detail (LOD) Subsystem.
Manages LOD0 (Ultra), LOD1 (High), LOD2 (Standard), and LOD3 (Preview),
distance-based evaluation, and interactive editing downgrade rules.
"""
from dataclasses import dataclass, field
from enum import Enum
from typing import Dict, Any, Tuple, Optional


class ClothLODTier(str, Enum):
    LOD0_ULTRA    = "LOD0_ULTRA"
    LOD1_HIGH     = "LOD1_HIGH"
    LOD2_STANDARD = "LOD2_STANDARD"
    LOD3_PREVIEW  = "LOD3_PREVIEW"


@dataclass
class ClothLODConfig:
    current_tier: ClothLODTier = ClothLODTier.LOD1_HIGH
    enable_distance_lod: bool = True
    lod0_distance_m: float = 1.5
    lod1_distance_m: float = 3.0
    lod2_distance_m: float = 5.0
    is_user_interacting: bool = False


class ClothLODManager:
    def __init__(self, config: Optional[ClothLODConfig] = None):
        self.config = config or ClothLODConfig()

    def evaluate_lod(self, camera_distance_m: float, is_interacting: bool = False) -> ClothLODTier:
        if is_interacting or self.config.is_user_interacting:
            # Interactive editing downgrade rule (LOD3/PREVIEW)
            return ClothLODTier.LOD3_PREVIEW

        if not self.config.enable_distance_lod:
            return self.config.current_tier

        if camera_distance_m < self.config.lod0_distance_m:
            return ClothLODTier.LOD0_ULTRA
        elif camera_distance_m < self.config.lod1_distance_m:
            return ClothLODTier.LOD1_HIGH
        elif camera_distance_m < self.config.lod2_distance_m:
            return ClothLODTier.LOD2_STANDARD
        else:
            return ClothLODTier.LOD3_PREVIEW

    def get_mesh_subdivision_factor(self, tier: ClothLODTier) -> float:
        factors = {
            ClothLODTier.LOD0_ULTRA: 1.0,
            ClothLODTier.LOD1_HIGH: 0.75,
            ClothLODTier.LOD2_STANDARD: 0.50,
            ClothLODTier.LOD3_PREVIEW: 0.25
        }
        return factors.get(tier, 0.50)
