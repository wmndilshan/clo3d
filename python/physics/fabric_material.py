"""
Fabric Material Physics and Multi-Layer Garment Architecture for Phase 9.
Defines FabricMaterial presets (Cotton, Denim, Silk, Wool, Polyester, Jersey),
material uncertainty estimates, and multi-layer collision priority management.
"""
from dataclasses import dataclass
from enum import Enum
from typing import Dict, List, Optional, Tuple
from pydantic import BaseModel, Field


class FabricPresetType(str, Enum):
    COTTON    = "COTTON"
    DENIM     = "DENIM"
    SILK      = "SILK"
    WOOL      = "WOOL"
    POLYESTER = "POLYESTER"
    JERSEY    = "JERSEY"
    CUSTOM    = "CUSTOM"


@dataclass
class FabricMaterial:
    name: str = "Cotton Standard"
    preset_type: FabricPresetType = FabricPresetType.COTTON
    density_kg_m2: float = 0.15          # Mass per unit area (kg/m^2)
    thickness_mm: float = 0.5           # Fabric thickness (mm)
    stretch_stiffness: float = 500.0     # Edge stretch resistance (N/m)
    shear_stiffness: float = 100.0       # Shear angle resistance (N/m)
    bend_stiffness: float = 0.05         # Bending stiffness (N*m)
    damping: float = 0.02                # Velocity damping coefficient
    friction: float = 0.3                # Surface friction coefficient
    air_drag: float = 0.01               # Aerodynamic drag coefficient
    poisson_ratio: float = 0.35          # Poisson-like lateral strain ratio

    def validate(self) -> Tuple[bool, List[str]]:
        errors = []
        if self.density_kg_m2 <= 0.0:
            errors.append(f"Invalid density: {self.density_kg_m2} <= 0")
        if self.thickness_mm <= 0.0:
            errors.append(f"Invalid thickness: {self.thickness_mm} <= 0")
        if self.stretch_stiffness < 0.0:
            errors.append(f"Invalid stretch_stiffness: {self.stretch_stiffness} < 0")
        if self.shear_stiffness < 0.0:
            errors.append(f"Invalid shear_stiffness: {self.shear_stiffness} < 0")
        if self.bend_stiffness < 0.0:
            errors.append(f"Invalid bend_stiffness: {self.bend_stiffness} < 0")
        if self.damping < 0.0 or self.damping > 1.0:
            errors.append(f"Damping out of bounds [0, 1]: {self.damping}")
        if self.friction < 0.0:
            errors.append(f"Friction cannot be negative: {self.friction}")
        if self.air_drag < 0.0:
            errors.append(f"Air drag cannot be negative: {self.air_drag}")
        return len(errors) == 0, errors


FABRIC_PRESETS: Dict[FabricPresetType, FabricMaterial] = {
    FabricPresetType.COTTON: FabricMaterial(
        name="Cotton", preset_type=FabricPresetType.COTTON,
        density_kg_m2=0.15, stretch_stiffness=60.0, shear_stiffness=15.0, bend_stiffness=0.002, friction=0.35, thickness_mm=1.2
    ),
    FabricPresetType.DENIM: FabricMaterial(
        name="Denim", preset_type=FabricPresetType.DENIM,
        density_kg_m2=0.40, stretch_stiffness=180.0, shear_stiffness=50.0, bend_stiffness=0.015, friction=0.45, thickness_mm=2.5
    ),
    FabricPresetType.SILK: FabricMaterial(
        name="Silk", preset_type=FabricPresetType.SILK,
        density_kg_m2=0.07, stretch_stiffness=30.0, shear_stiffness=5.0, bend_stiffness=0.0003, friction=0.20, thickness_mm=0.6
    ),
    FabricPresetType.WOOL: FabricMaterial(
        name="Wool", preset_type=FabricPresetType.WOOL,
        density_kg_m2=0.28, stretch_stiffness=80.0, shear_stiffness=20.0, bend_stiffness=0.005, friction=0.40, thickness_mm=2.0
    ),
    FabricPresetType.POLYESTER: FabricMaterial(
        name="Polyester", preset_type=FabricPresetType.POLYESTER,
        density_kg_m2=0.12, stretch_stiffness=90.0, shear_stiffness=25.0, bend_stiffness=0.003, friction=0.25, thickness_mm=1.0
    ),
    FabricPresetType.JERSEY: FabricMaterial(
        name="Jersey Knit", preset_type=FabricPresetType.JERSEY,
        density_kg_m2=0.18, stretch_stiffness=25.0, shear_stiffness=8.0, bend_stiffness=0.001, friction=0.30, thickness_mm=1.4
    ),
}


class GarmentLayer(BaseModel):
    layer_id: str
    name: str
    layer_priority: int = 0 # 0=Undershirt, 1=Shirt, 2=Jacket/Coat
    material: FabricMaterial = Field(default_factory=FabricMaterial)
    panels: List[str] = Field(default_factory=list)
    collision_enabled: bool = True
