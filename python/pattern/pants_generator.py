"""
Parametric Pants Pattern Generator implementing IPatternGenerator.
Includes Front Left/Right leg panels, Back Left/Right leg panels, Waistband, Inseam/Outseam/Rise seams.
"""
from typing import Dict, List, Any, Tuple
from python.ontology.garment_ontology import (
    GarmentType, ComponentType, SemanticEdgeType,
    ComponentSpecification, ConstructionSeamRelationship, ConstructionGraph
)
from python.pattern.interface import IPatternGenerator
from python.ontology.parameter_registry import PANTS_PARAMETERS


class BasicPantsPatternGenerator(IPatternGenerator):
    @property
    def garment_type(self) -> GarmentType:
        return GarmentType.PANTS

    def supported_garment_types(self) -> List[GarmentType]:
        return [GarmentType.PANTS, GarmentType.SHORTS]

    def validate(self, specification: Any) -> Tuple[bool, List[str]]:
        errors = []
        params = specification.parameters if hasattr(specification, "parameters") else specification.get("parameters", {})
        for name, pdef in PANTS_PARAMETERS.items():
            val = params.get(name)
            if val is not None:
                v = val.value if hasattr(val, "value") else float(val)
                if v < pdef.min_value or v > pdef.max_value:
                    errors.append(f"Parameter '{name}' value {v} out of bounds [{pdef.min_value}, {pdef.max_value}]")
        return len(errors) == 0, errors

    def generate(self, specification: Any) -> Tuple[Dict[str, Any], ConstructionGraph]:
        p_dict = {k: pdef.default_value for k, pdef in PANTS_PARAMETERS.items()}
        if hasattr(specification, "get_parameter"):
            for k in PANTS_PARAMETERS.keys():
                p_dict[k] = specification.get_parameter(k, p_dict[k])
        elif isinstance(specification, dict) and "parameters" in specification:
            for k, v in specification["parameters"].items():
                p_dict[k] = v.get("value", p_dict[k]) if isinstance(v, dict) else float(v)

        w = p_dict["waist"]
        hip = p_dict["hip"]
        rise = p_dict["rise"]
        inseam = p_dict["inseam"]
        outseam = p_dict["outseam"]
        leg_w = p_dict["leg_width"]
        cuff_w = p_dict["cuff_width"]

        half_w = w * 0.25
        half_hip = hip * 0.25

        panels = {
            "front_left_leg": {
                "id": "panel_front_left_leg", "name": "Front Left Leg",
                "offset3d": [-half_hip, 0.5, 0.05],
                "vertices": [[-half_w, rise], [0.0, rise], [0.0, 0.0], [-cuff_w, -inseam], [-cuff_w - (leg_w - cuff_w), -inseam]],
                "edges": [
                    {"id": "fl_waist", "type": SemanticEdgeType.WAIST, "start": [-half_w, rise], "end": [0.0, rise]},
                    {"id": "fl_rise", "type": SemanticEdgeType.RISE, "start": [0.0, rise], "end": [0.0, 0.0]},
                    {"id": "fl_inseam", "type": SemanticEdgeType.INSEAM, "start": [0.0, 0.0], "end": [-cuff_w, -inseam]},
                    {"id": "fl_hem", "type": SemanticEdgeType.HEM, "start": [-cuff_w, -inseam], "end": [-cuff_w - (leg_w - cuff_w), -inseam]},
                    {"id": "fl_outseam", "type": SemanticEdgeType.OUTSEAM, "start": [-cuff_w - (leg_w - cuff_w), -inseam], "end": [-half_w, rise]},
                ]
            },
            "front_right_leg": {
                "id": "panel_front_right_leg", "name": "Front Right Leg",
                "offset3d": [half_hip, 0.5, 0.05],
                "vertices": [[0.0, rise], [half_w, rise], [cuff_w + (leg_w - cuff_w), -inseam], [cuff_w, -inseam], [0.0, 0.0]],
                "edges": [
                    {"id": "fr_waist", "type": SemanticEdgeType.WAIST, "start": [0.0, rise], "end": [half_w, rise]},
                    {"id": "fr_outseam", "type": SemanticEdgeType.OUTSEAM, "start": [half_w, rise], "end": [cuff_w + (leg_w - cuff_w), -inseam]},
                    {"id": "fr_hem", "type": SemanticEdgeType.HEM, "start": [cuff_w + (leg_w - cuff_w), -inseam], "end": [cuff_w, -inseam]},
                    {"id": "fr_inseam", "type": SemanticEdgeType.INSEAM, "start": [cuff_w, -inseam], "end": [0.0, 0.0]},
                    {"id": "fr_rise", "type": SemanticEdgeType.RISE, "start": [0.0, 0.0], "end": [0.0, rise]},
                ]
            },
            "back_left_leg": {
                "id": "panel_back_left_leg", "name": "Back Left Leg",
                "offset3d": [-half_hip, 0.5, -0.05],
                "vertices": [[-half_w*1.1, rise+0.03], [0.0, rise+0.03], [0.0, 0.0], [-cuff_w*1.1, -inseam], [-cuff_w*1.1 - (leg_w - cuff_w), -inseam]],
                "edges": [
                    {"id": "bl_waist", "type": SemanticEdgeType.WAIST, "start": [-half_w*1.1, rise+0.03], "end": [0.0, rise+0.03]},
                    {"id": "bl_rise", "type": SemanticEdgeType.RISE, "start": [0.0, rise+0.03], "end": [0.0, 0.0]},
                    {"id": "bl_inseam", "type": SemanticEdgeType.INSEAM, "start": [0.0, 0.0], "end": [-cuff_w*1.1, -inseam]},
                    {"id": "bl_hem", "type": SemanticEdgeType.HEM, "start": [-cuff_w*1.1, -inseam], "end": [-cuff_w*1.1 - (leg_w - cuff_w), -inseam]},
                    {"id": "bl_outseam", "type": SemanticEdgeType.OUTSEAM, "start": [-cuff_w*1.1 - (leg_w - cuff_w), -inseam], "end": [-half_w*1.1, rise+0.03]},
                ]
            },
            "back_right_leg": {
                "id": "panel_back_right_leg", "name": "Back Right Leg",
                "offset3d": [half_hip, 0.5, -0.05],
                "vertices": [[0.0, rise+0.03], [half_w*1.1, rise+0.03], [cuff_w*1.1 + (leg_w - cuff_w), -inseam], [cuff_w*1.1, -inseam], [0.0, 0.0]],
                "edges": [
                    {"id": "br_waist", "type": SemanticEdgeType.WAIST, "start": [0.0, rise+0.03], "end": [half_w*1.1, rise+0.03]},
                    {"id": "br_outseam", "type": SemanticEdgeType.OUTSEAM, "start": [half_w*1.1, rise+0.03], "end": [cuff_w*1.1 + (leg_w - cuff_w), -inseam]},
                    {"id": "br_hem", "type": SemanticEdgeType.HEM, "start": [cuff_w*1.1 + (leg_w - cuff_w), -inseam], "end": [cuff_w*1.1, -inseam]},
                    {"id": "br_inseam", "type": SemanticEdgeType.INSEAM, "start": [cuff_w*1.1, -inseam], "end": [0.0, 0.0]},
                    {"id": "br_rise", "type": SemanticEdgeType.RISE, "start": [0.0, 0.0], "end": [0.0, rise+0.03]},
                ]
            },
            "waistband": {
                "id": "panel_waistband", "name": "Waistband",
                "offset3d": [0.0, 0.8, 0.0],
                "vertices": [[-w, 0.0], [w, 0.0], [w, 0.04], [-w, 0.04]],
                "edges": [
                    {"id": "wb_bottom", "type": SemanticEdgeType.WAIST, "start": [-w, 0.0], "end": [w, 0.0]},
                    {"id": "wb_top", "type": SemanticEdgeType.WAIST, "start": [w, 0.04], "end": [-w, 0.04]},
                ]
            }
        }

        graph = ConstructionGraph()
        graph.panels = list(panels.keys())

        comp_waistband = ComponentSpecification(
            id="comp_waistband", type=ComponentType.WAISTBAND, name="Waistband Component",
            panel_references=["panel_waistband"]
        )
        graph.add_component(comp_waistband)

        graph.seams.extend([
            ConstructionSeamRelationship(id="seam_frise", panel_a="front_left_leg", edge_a="fl_rise", edge_type_a=SemanticEdgeType.RISE, panel_b="front_right_leg", edge_b="fr_rise", edge_type_b=SemanticEdgeType.RISE),
            ConstructionSeamRelationship(id="seam_brise", panel_a="back_left_leg", edge_a="bl_rise", edge_type_a=SemanticEdgeType.RISE, panel_b="back_right_leg", edge_b="br_rise", edge_type_b=SemanticEdgeType.RISE),
            ConstructionSeamRelationship(id="seam_out_l", panel_a="front_left_leg", edge_a="fl_outseam", edge_type_a=SemanticEdgeType.OUTSEAM, panel_b="back_left_leg", edge_b="bl_outseam", edge_type_b=SemanticEdgeType.OUTSEAM),
            ConstructionSeamRelationship(id="seam_out_r", panel_a="front_right_leg", edge_a="fr_outseam", edge_type_a=SemanticEdgeType.OUTSEAM, panel_b="back_right_leg", edge_b="br_outseam", edge_type_b=SemanticEdgeType.OUTSEAM),
            ConstructionSeamRelationship(id="seam_in_l", panel_a="front_left_leg", edge_a="fl_inseam", edge_type_a=SemanticEdgeType.INSEAM, panel_b="back_left_leg", edge_b="bl_inseam", edge_type_b=SemanticEdgeType.INSEAM),
            ConstructionSeamRelationship(id="seam_in_r", panel_a="front_right_leg", edge_a="fr_inseam", edge_type_a=SemanticEdgeType.INSEAM, panel_b="back_right_leg", edge_b="br_inseam", edge_type_b=SemanticEdgeType.INSEAM),
        ])

        pattern_dict = {
            "name": "Parametric Pants",
            "garment_type": GarmentType.PANTS,
            "parameters": p_dict,
            "panels": panels,
            "seams": [s.dict() for s in graph.seams],
        }

        return pattern_dict, graph
