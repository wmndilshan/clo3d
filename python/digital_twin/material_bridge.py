"""
Material-Physics Bridge & Fabric Anisotropy Engine.
Strictly separates Physical Material (density, stretch, shear, bend, damping, friction)
from Visual Material (PBR properties: color, roughness, metallic, normal_map).
Transforms physical stiffness according to grainline orientation.
"""

from dataclasses import dataclass, field
from typing import Dict, Any, Optional, Tuple
import math
import numpy as np


@dataclass
class FabricAnisotropy:
    warp_stiffness: float = 100.0  # N/m
    weft_stiffness: float = 80.0   # N/m
    bias_stiffness: float = 40.0   # N/m
    grainline_angle_deg: float = 0.0  # degrees relative to X axis


@dataclass
class PhysicalMaterial:
    material_id: str = "cotton_twill_200gsm"
    density_gsm: float = 200.0  # g/m^2
    stretch_stiffness: float = 100.0  # N/m
    shear_stiffness: float = 50.0    # N/m
    bend_stiffness: float = 0.5      # N*mm
    damping_ratio: float = 0.05
    friction_coefficient: float = 0.3
    anisotropy: FabricAnisotropy = field(default_factory=FabricAnisotropy)

    def get_directional_stiffness(self, direction_vector: Tuple[float, float]) -> float:
        """
        Calculate directional stretch stiffness along a 2D direction vector
        accounting for grainline orientation and anisotropy.
        """
        dir_arr = np.array(direction_vector)
        norm = np.linalg.norm(dir_arr)
        if norm < 1e-6:
            return self.anisotropy.warp_stiffness
        dir_arr = dir_arr / norm

        # Angle relative to X axis
        angle_rad = math.atan2(dir_arr[1], dir_arr[0])
        grain_rad = math.radians(self.anisotropy.grainline_angle_deg)
        rel_angle = (angle_rad - grain_rad) % (math.pi / 2.0)

        # Interpolate between warp (0 deg), bias (45 deg), and weft (90 deg)
        cos2 = math.cos(2.0 * rel_angle)
        if rel_angle <= math.pi / 4.0:
            # Warp to bias
            t = rel_angle / (math.pi / 4.0)
            return (1 - t) * self.anisotropy.warp_stiffness + t * self.anisotropy.bias_stiffness
        else:
            # Bias to weft
            t = (rel_angle - math.pi / 4.0) / (math.pi / 4.0)
            return (1 - t) * self.anisotropy.bias_stiffness + t * self.anisotropy.weft_stiffness


@dataclass
class VisualMaterial:
    material_id: str = "cotton_twill_visual"
    base_color: Tuple[float, float, float, float] = (0.8, 0.2, 0.2, 1.0)
    roughness: float = 0.7
    metallic: float = 0.0
    specular: float = 0.5
    normal_map_scale: float = 1.0


class MaterialBridge:
    """Manages physical vs visual material properties and validation of material changes."""

    def __init__(self, physical: Optional[PhysicalMaterial] = None, visual: Optional[VisualMaterial] = None):
        self.physical = physical or PhysicalMaterial()
        self.visual = visual or VisualMaterial()

    def update_visual_only(self, color: Optional[Tuple[float, float, float, float]] = None,
                            roughness: Optional[float] = None) -> bool:
        """Changing visual properties returns True without invalidating physical simulation state."""
        if color:
            self.visual.base_color = color
        if roughness is not None:
            self.visual.roughness = roughness
        return True  # Physics cache remains valid!

    def update_physical(self, density: Optional[float] = None, stretch: Optional[float] = None) -> bool:
        """Changing physical properties returns False indicating physical simulation MUST invalidate."""
        changed = False
        if density is not None and density != self.physical.density_gsm:
            self.physical.density_gsm = density
            changed = True
        if stretch is not None and stretch != self.physical.stretch_stiffness:
            self.physical.stretch_stiffness = stretch
            changed = True
        return changed  # Returns True if invalidation required
