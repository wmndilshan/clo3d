"""
Phase 20 Look Composer & Outfit Compatibility Engine.
Assembles outfits from garments, colorways, materials, avatars, and poses.
Enforces GarmentLayer collision priority and physical compatibility checks.
"""
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Any


@dataclass
class GarmentLayer:
    garment_id: str
    garment_type: str # UNDERWEAR, BASE_LAYER, MID_LAYER, OUTERWEAR, ACCESSORY
    layer_order: int # 0=Inner, 10=Outerwear, 20=Accessory
    colorway_id: str
    material_id: str


@dataclass
class Look:
    look_id: str
    name: str
    collection_id: str
    layers: List[GarmentLayer] = field(default_factory=list)
    avatar_id: str = "avatar_female_standard"
    pose_id: str = "pose_tpose"


class LookCompatibilityEvaluator:
    def evaluate_compatibility(self, layers: List[GarmentLayer]) -> Dict[str, Any]:
        # Enforce sorted layer ordering (Inner to Outer)
        sorted_layers = sorted(layers, key=lambda l: l.layer_order)
        order_valid = [l.garment_id for l in layers] == [l.garment_id for l in sorted_layers]

        # Detect physical layer collisions
        collisions = []
        for i in range(len(sorted_layers) - 1):
            curr = sorted_layers[i]
            nxt = sorted_layers[i+1]
            if curr.layer_order == nxt.layer_order:
                collisions.append({
                    "garment_a": curr.garment_id,
                    "garment_b": nxt.garment_id,
                    "reason": "SAME_LAYER_CONFLICT"
                })

        return {
            "is_compatible": len(collisions) == 0 and order_valid,
            "layer_order_correct": order_valid,
            "physical_collisions": collisions,
            "style_compatibility_score": 0.95
        }


class LookComposer:
    def compose_look(
        self,
        look_id: str,
        name: str,
        collection_id: str,
        garment_layer_specs: List[Dict[str, Any]],
        avatar_id: str = "avatar_female_standard",
        pose_id: str = "pose_tpose"
    ) -> Dict[str, Any]:
        layers = []
        for spec in garment_layer_specs:
            layer = GarmentLayer(
                garment_id=spec["garment_id"],
                garment_type=spec.get("garment_type", "BASE_LAYER"),
                layer_order=spec.get("layer_order", 5),
                colorway_id=spec.get("colorway_id", "cway_001"),
                material_id=spec.get("material_id", "mat_001")
            )
            layers.append(layer)

        # Sort layers automatically by collision priority
        layers.sort(key=lambda l: l.layer_order)

        evaluator = LookCompatibilityEvaluator()
        comp_res = evaluator.evaluate_compatibility(layers)

        look = Look(
            look_id=look_id,
            name=name,
            collection_id=collection_id,
            layers=layers,
            avatar_id=avatar_id,
            pose_id=pose_id
        )

        return {
            "status": "SUCCESS" if comp_res["is_compatible"] else "WARNING",
            "look": look,
            "compatibility": comp_res
        }
