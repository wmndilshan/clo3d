"""
Parametric Button-Down / Dress Shirt Pattern Generator implementing IPatternGenerator.
Includes Front Left/Right panels, Back panel, Collar, Cuffs, and Plackets.
"""
from typing import Dict, List, Any, Tuple
from python.ontology.garment_ontology import (
    GarmentType, ComponentType, SemanticEdgeType,
    ComponentSpecification, ConstructionSeamRelationship, ConstructionGraph
)
from python.pattern.interface import IPatternGenerator
from python.ontology.parameter_registry import SHIRT_PARAMETERS


class BasicShirtPatternGenerator(IPatternGenerator):
    @property
    def garment_type(self) -> GarmentType:
        return GarmentType.SHIRT

    def supported_garment_types(self) -> List[GarmentType]:
        return [GarmentType.SHIRT, GarmentType.BLOUSE]

    def validate(self, specification: Any) -> Tuple[bool, List[str]]:
        errors = []
        params = specification.parameters if hasattr(specification, "parameters") else specification.get("parameters", {})
        for name, pdef in SHIRT_PARAMETERS.items():
            val = params.get(name)
            if val is not None:
                v = val.value if hasattr(val, "value") else float(val)
                if v < pdef.min_value or v > pdef.max_value:
                    errors.append(f"Parameter '{name}' value {v} out of bounds [{pdef.min_value}, {pdef.max_value}]")
        return len(errors) == 0, errors

    def generate(self, specification: Any) -> Tuple[Dict[str, Any], ConstructionGraph]:
        p_dict = {k: pdef.default_value for k, pdef in SHIRT_PARAMETERS.items()}
        if hasattr(specification, "get_parameter"):
            for k in SHIRT_PARAMETERS.keys():
                p_dict[k] = specification.get_parameter(k, p_dict[k])
        elif isinstance(specification, dict) and "parameters" in specification:
            for k, v in specification["parameters"].items():
                p_dict[k] = v.get("value", p_dict[k]) if isinstance(v, dict) else float(v)

        cw = p_dict["chest_width"]
        bl = p_dict["body_length"]
        sw = p_dict["shoulder_width"]
        col_w = p_dict["collar_width"]
        col_h = p_dict["collar_height"]
        sl = p_dict["sleeve_length"]
        cuff_w = p_dict["cuff_width"]
        plack_w = p_dict["placket_width"]

        half_front_w = cw * 0.25 + plack_w

        panels = {
            "front_left": {
                "id": "panel_front_left", "name": "Front Left Panel",
                "offset3d": [-cw*0.25, 1.0, 0.15],
                "vertices": [[-half_front_w, 0.0], [0.0, 0.0], [0.0, bl*0.7], [sw*0.25, bl], [-col_w*0.25, bl], [-half_front_w, bl*0.7]],
                "edges": [
                    {"id": "fl_hem", "type": SemanticEdgeType.HEM, "start": [-half_front_w, 0.0], "end": [0.0, 0.0]},
                    {"id": "fl_placket", "type": SemanticEdgeType.PLACKET, "start": [0.0, 0.0], "end": [0.0, bl]},
                    {"id": "fl_neck", "type": SemanticEdgeType.NECKLINE, "start": [0.0, bl], "end": [-col_w*0.25, bl]},
                    {"id": "fl_sh", "type": SemanticEdgeType.SHOULDER, "start": [-col_w*0.25, bl], "end": [-sw*0.25, bl]},
                    {"id": "fl_arm", "type": SemanticEdgeType.ARMHOLE, "start": [-sw*0.25, bl], "end": [-half_front_w, bl*0.7]},
                    {"id": "fl_side", "type": SemanticEdgeType.SIDE, "start": [-half_front_w, bl*0.7], "end": [-half_front_w, 0.0]},
                ]
            },
            "front_right": {
                "id": "panel_front_right", "name": "Front Right Panel",
                "offset3d": [cw*0.25, 1.0, 0.15],
                "vertices": [[0.0, 0.0], [half_front_w, 0.0], [half_front_w, bl*0.7], [sw*0.25, bl], [col_w*0.25, bl], [0.0, bl]],
                "edges": [
                    {"id": "fr_hem", "type": SemanticEdgeType.HEM, "start": [0.0, 0.0], "end": [half_front_w, 0.0]},
                    {"id": "fr_side", "type": SemanticEdgeType.SIDE, "start": [half_front_w, 0.0], "end": [half_front_w, bl*0.7]},
                    {"id": "fr_arm", "type": SemanticEdgeType.ARMHOLE, "start": [half_front_w, bl*0.7], "end": [sw*0.25, bl]},
                    {"id": "fr_sh", "type": SemanticEdgeType.SHOULDER, "start": [sw*0.25, bl], "end": [col_w*0.25, bl]},
                    {"id": "fr_neck", "type": SemanticEdgeType.NECKLINE, "start": [col_w*0.25, bl], "end": [0.0, bl]},
                    {"id": "fr_placket", "type": SemanticEdgeType.PLACKET, "start": [0.0, bl], "end": [0.0, 0.0]},
                ]
            },
            "back": {
                "id": "panel_back", "name": "Back Panel",
                "offset3d": [0.0, 1.0, -0.15],
                "vertices": [[-cw*0.5, 0.0], [cw*0.5, 0.0], [cw*0.5, bl*0.7], [sw*0.5, bl], [col_w*0.5, bl], [-col_w*0.5, bl], [-sw*0.5, bl], [-cw*0.5, bl*0.7]],
                "edges": [
                    {"id": "b_hem", "type": SemanticEdgeType.HEM, "start": [-cw*0.5, 0.0], "end": [cw*0.5, 0.0]},
                    {"id": "b_rside", "type": SemanticEdgeType.SIDE, "start": [cw*0.5, 0.0], "end": [cw*0.5, bl*0.7]},
                    {"id": "b_rarm", "type": SemanticEdgeType.ARMHOLE, "start": [cw*0.5, bl*0.7], "end": [sw*0.5, bl]},
                    {"id": "b_rsh", "type": SemanticEdgeType.SHOULDER, "start": [sw*0.5, bl], "end": [col_w*0.5, bl]},
                    {"id": "b_neck", "type": SemanticEdgeType.NECKLINE, "start": [col_w*0.5, bl], "end": [-col_w*0.5, bl]},
                    {"id": "b_lsh", "type": SemanticEdgeType.SHOULDER, "start": [-col_w*0.5, bl], "end": [-sw*0.5, bl]},
                    {"id": "b_larm", "type": SemanticEdgeType.ARMHOLE, "start": [-sw*0.5, bl], "end": [-cw*0.5, bl*0.7]},
                    {"id": "b_lside", "type": SemanticEdgeType.SIDE, "start": [-cw*0.5, bl*0.7], "end": [-cw*0.5, 0.0]},
                ]
            },
            "collar": {
                "id": "panel_collar", "name": "Shirt Collar Band",
                "offset3d": [0.0, 1.45, 0.0],
                "vertices": [[-col_w, 0.0], [col_w, 0.0], [col_w, col_h], [-col_w, col_h]],
                "edges": [
                    {"id": "col_bottom", "type": SemanticEdgeType.COLLAR, "start": [-col_w, 0.0], "end": [col_w, 0.0]},
                    {"id": "col_top", "type": SemanticEdgeType.COLLAR, "start": [col_w, col_h], "end": [-col_w, col_h]},
                ]
            }
        }

        graph = ConstructionGraph()
        graph.panels = list(panels.keys())

        # Add Collar Component with parent-child connection to Front/Back Neckline
        comp_collar = ComponentSpecification(
            id="comp_collar", type=ComponentType.COLLAR, name="Standing Collar",
            panel_references=["panel_collar"]
        )
        comp_placket = ComponentSpecification(
            id="comp_placket", type=ComponentType.PLACKET, name="Center Placket",
            panel_references=["panel_front_left", "panel_front_right"]
        )
        graph.add_component(comp_collar)
        graph.add_component(comp_placket)

        graph.seams.extend([
            ConstructionSeamRelationship(id="seam_sh_l", panel_a="front_left", edge_a="fl_sh", edge_type_a=SemanticEdgeType.SHOULDER, panel_b="back", edge_b="b_lsh", edge_type_b=SemanticEdgeType.SHOULDER),
            ConstructionSeamRelationship(id="seam_sh_r", panel_a="front_right", edge_a="fr_sh", edge_type_a=SemanticEdgeType.SHOULDER, panel_b="back", edge_b="b_rsh", edge_type_b=SemanticEdgeType.SHOULDER),
            ConstructionSeamRelationship(id="seam_side_l", panel_a="front_left", edge_a="fl_side", edge_type_a=SemanticEdgeType.SIDE, panel_b="back", edge_b="b_lside", edge_type_b=SemanticEdgeType.SIDE),
            ConstructionSeamRelationship(id="seam_side_r", panel_a="front_right", edge_a="fr_side", edge_type_a=SemanticEdgeType.SIDE, panel_b="back", edge_b="b_rside", edge_type_b=SemanticEdgeType.SIDE),
            ConstructionSeamRelationship(id="seam_collar_fl", panel_a="collar", edge_a="col_bottom", edge_type_a=SemanticEdgeType.COLLAR, panel_b="front_left", edge_b="fl_neck", edge_type_b=SemanticEdgeType.NECKLINE),
            ConstructionSeamRelationship(id="seam_collar_fr", panel_a="collar", edge_a="col_bottom", edge_type_a=SemanticEdgeType.COLLAR, panel_b="front_right", edge_b="fr_neck", edge_type_b=SemanticEdgeType.NECKLINE),
        ])

        pattern_dict = {
            "name": "Parametric Shirt",
            "garment_type": GarmentType.SHIRT,
            "parameters": p_dict,
            "panels": panels,
            "seams": [s.dict() for s in graph.seams],
        }

        return pattern_dict, graph
