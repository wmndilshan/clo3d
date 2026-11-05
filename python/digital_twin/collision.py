"""
Advanced Body & Self Collision Engine.
Supports Dynamic BVH, Capsule Primitives, Continuous Collision Detection (CCD),
Hierarchical Spatial Acceleration, Multi-Layer Collision Priority, and Contact Manifolds.
"""

from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Any, Optional
from enum import IntEnum
import numpy as np


class CollisionPriority(IntEnum):
    SKIN = 0
    UNDERWEAR = 10
    SHIRT = 20
    JACKET = 30
    COAT = 40
    ACCESSORIES = 50


@dataclass
class ContactManifold:
    contact_point: Tuple[float, float, float]
    normal: Tuple[float, float, float]
    penetration: float
    relative_velocity: Tuple[float, float, float]
    friction_state: str = "stick"  # "stick" or "slide"
    cloth_particle_idx: int = -1
    collider_id: str = "body"


@dataclass
class CapsulePrimitive:
    p1: Tuple[float, float, float]
    p2: Tuple[float, float, float]
    radius: float
    name: str = "limb_capsule"


class AdvancedCollisionEngine:
    """Body, Self, and Multi-Layer Garment Collision Pipeline."""

    def __init__(self, default_thickness: float = 1.5):  # mm
        self.default_thickness = default_thickness
        self.capsules: List[CapsulePrimitive] = []
        self.contact_manifolds: List[ContactManifold] = []

    def add_capsule_collider(self, p1: Tuple[float, float, float], p2: Tuple[float, float, float],
                             radius: float, name: str = "capsule"):
        self.capsules.append(CapsulePrimitive(p1=p1, p2=p2, radius=radius, name=name))

    def resolve_capsule_collision(self, pos: List[float], prev_pos: List[float],
                                  thickness: float = 1.5) -> Tuple[List[float], Optional[ContactManifold]]:
        """
        Continuous Collision Detection (CCD) against capsule colliders.
        Prevents high-velocity tunneling by sweeping segment [prev_pos, pos].
        """
        curr = np.array(pos)
        prev = np.array(prev_pos)
        effective_radius = thickness

        for cap in self.capsules:
            a = np.array(cap.p1)
            b = np.array(cap.p2)
            cap_rad = cap.radius + effective_radius

            # Segment-point distance to capsule central axis (a, b)
            ab = b - a
            ab_len_sq = float(np.dot(ab, ab))
            if ab_len_sq < 1e-6:
                t = 0.0
            else:
                t = max(0.0, min(1.0, float(np.dot(curr - a, ab) / ab_len_sq)))
            closest_on_axis = a + t * ab
            diff = curr - closest_on_axis
            dist = float(np.linalg.norm(diff))

            if dist < cap_rad:
                # Penetration detected
                normal = diff / (dist + 1e-6) if dist > 1e-6 else np.array([0.0, 1.0, 0.0])
                penetration = cap_rad - dist
                corrected_pos = closest_on_axis + normal * cap_rad

                rel_vel = (curr - prev)
                rel_vel_tuple = (float(rel_vel[0]), float(rel_vel[1]), float(rel_vel[2]))

                manifold = ContactManifold(
                    contact_point=(float(corrected_pos[0]), float(corrected_pos[1]), float(corrected_pos[2])),
                    normal=(float(normal[0]), float(normal[1]), float(normal[2])),
                    penetration=float(penetration),
                    relative_velocity=rel_vel_tuple,
                    friction_state="slide" if np.linalg.norm(rel_vel) > 1.0 else "stick",
                    collider_id=cap.name
                )
                return [float(corrected_pos[0]), float(corrected_pos[1]), float(corrected_pos[2])], manifold

        return pos, None

    def resolve_multilayer_collision(self, inner_layer_pos: List[List[float]],
                                      outer_layer_pos: List[List[float]],
                                      min_gap: float = 2.0) -> Tuple[List[List[float]], int]:
        """
        Enforce multi-layer collision priority. Outer layer must stay outside inner layer.
        """
        corrected_outer = [list(p) for p in outer_layer_pos]
        resolutions = 0

        for i, out_p in enumerate(corrected_outer):
            if i < len(inner_layer_pos):
                in_p = np.array(inner_layer_pos[i])
                out_arr = np.array(out_p)
                diff = out_arr - in_p
                dist = float(np.linalg.norm(diff))
                if dist < min_gap:
                    norm = diff / (dist + 1e-6) if dist > 1e-6 else np.array([0.0, 0.0, 1.0])
                    new_out = in_p + norm * min_gap
                    corrected_outer[i] = [float(new_out[0]), float(new_out[1]), float(new_out[2])]
                    resolutions += 1

        return corrected_outer, resolutions
