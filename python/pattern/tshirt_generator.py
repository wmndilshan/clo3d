"""
Parametric T-Shirt Pattern Generator implementing IPatternGenerator.
"""
from typing import Dict, List, Any, Tuple
from python.ontology.garment_ontology import (
    GarmentType, ComponentType, SemanticEdgeType,
    ComponentSpecification, ConstructionSeamRelationship, ConstructionGraph
)
from python.pattern.interface import IPatternGenerator
from python.ontology.parameter_registry import TSHIRT_PARAMETERS


class BasicTShirtPatternGenerator(IPatternGenerator):
    @property
    def garment_type(self) -> GarmentType:
        return GarmentType.T_SHIRT

    def supported_garment_types(self) -> List[GarmentType]:
        return [GarmentType.T_SHIRT, GarmentType.TOP]

    def validate(self, specification: Any) -> Tuple[bool, List[str]]:
        errors = []
        params = specification.parameters if hasattr(specification, "parameters") else specification.get("parameters", {})
        for name, pdef in TSHIRT_PARAMETERS.items():
            val = params.get(name)
            if val is not None:
                v = val.value if hasattr(val, "value") else float(val)
                if v < pdef.min_value or v > pdef.max_value:
                    errors.append(f"Parameter '{name}' value {v} out of bounds [{pdef.min_value}, {pdef.max_value}]")
        return len(errors) == 0, errors

    def generate(self, specification: Any) -> Tuple[Dict[str, Any], ConstructionGraph]:
        # Extract parameter dict
        p_dict = {}
        for k, pdef in TSHIRT_PARAMETERS.items():
            p_dict[k] = pdef.default_value

        if hasattr(specification, "get_parameter"):
            for k in TSHIRT_PARAMETERS.keys():
                p_dict[k] = specification.get_parameter(k, p_dict[k])
        elif isinstance(specification, dict) and "parameters" in specification:
            for k, v in specification["parameters"].items():
                p_dict[k] = v.get("value", p_dict[k]) if isinstance(v, dict) else float(v)

        bw = p_dict["body_width"]
        bl = p_dict["body_length"]
        sw = p_dict["shoulder_width"]
        nw = p_dict["neck_width"]
        nd = p_dict["neck_depth"]
        sl = p_dict["sleeve_length"]
        slw = p_dict["sleeve_width"]

        # Build Panels geometry dictionary
        panels = {
            "front": {
                "id": "panel_front",
                "name": "Front Panel",
                "offset3d": [0.0, 1.0, 0.15],
                "vertices": [
                    [-bw*0.5, 0.0], [bw*0.5, 0.0], [bw*0.5, bl*0.7],
                    [sw*0.5, bl], [nw*0.5, bl], [-nw*0.5, bl],
                    [-sw*0.5, bl], [-bw*0.5, bl*0.7]
                ],
                "edges": [
                    {"id": "f_hem", "type": SemanticEdgeType.HEM, "start": [-bw*0.5, 0.0], "end": [bw*0.5, 0.0]},
                    {"id": "f_rside", "type": SemanticEdgeType.SIDE, "start": [bw*0.5, 0.0], "end": [bw*0.5, bl*0.7]},
                    {"id": "f_rarm", "type": SemanticEdgeType.ARMHOLE, "start": [bw*0.5, bl*0.7], "end": [sw*0.5, bl]},
                    {"id": "f_rsh", "type": SemanticEdgeType.SHOULDER, "start": [sw*0.5, bl], "end": [nw*0.5, bl]},
                    {"id": "f_neck", "type": SemanticEdgeType.NECKLINE, "start": [nw*0.5, bl], "end": [-nw*0.5, bl]},
                    {"id": "f_lsh", "type": SemanticEdgeType.SHOULDER, "start": [-nw*0.5, bl], "end": [-sw*0.5, bl]},
                    {"id": "f_larm", "type": SemanticEdgeType.ARMHOLE, "start": [-sw*0.5, bl], "end": [-bw*0.5, bl*0.7]},
                    {"id": "f_lside", "type": SemanticEdgeType.SIDE, "start": [-bw*0.5, bl*0.7], "end": [-bw*0.5, 0.0]},
                ]
            },
            "back": {
                "id": "panel_back",
                "name": "Back Panel",
                "offset3d": [0.0, 1.0, -0.15],
                "vertices": [
                    [-bw*0.5, 0.0], [bw*0.5, 0.0], [bw*0.5, bl*0.7],
                    [sw*0.5, bl], [nw*0.5, bl], [-nw*0.5, bl],
                    [-sw*0.5, bl], [-bw*0.5, bl*0.7]
                ],
                "edges": [
                    {"id": "b_hem", "type": SemanticEdgeType.HEM, "start": [-bw*0.5, 0.0], "end": [bw*0.5, 0.0]},
                    {"id": "b_rside", "type": SemanticEdgeType.SIDE, "start": [bw*0.5, 0.0], "end": [bw*0.5, bl*0.7]},
                    {"id": "b_rarm", "type": SemanticEdgeType.ARMHOLE, "start": [bw*0.5, bl*0.7], "end": [sw*0.5, bl]},
                    {"id": "b_rsh", "type": SemanticEdgeType.SHOULDER, "start": [sw*0.5, bl], "end": [nw*0.5, bl]},
                    {"id": "b_neck", "type": SemanticEdgeType.NECKLINE, "start": [nw*0.5, bl], "end": [-nw*0.5, bl]},
                    {"id": "b_lsh", "type": SemanticEdgeType.SHOULDER, "start": [-nw*0.5, bl], "end": [-sw*0.5, bl]},
                    {"id": "b_larm", "type": SemanticEdgeType.ARMHOLE, "start": [-sw*0.5, bl], "end": [-bw*0.5, bl*0.7]},
                    {"id": "b_lside", "type": SemanticEdgeType.SIDE, "start": [-bw*0.5, bl*0.7], "end": [-bw*0.5, 0.0]},
                ]
            },
            "left_sleeve": {
                "id": "panel_sleeve_left",
                "name": "Left Sleeve",
                "offset3d": [-bw*0.5 - sl*0.5, 1.3, 0.0],
                "vertices": [[-slw*0.5, 0.0], [slw*0.5, 0.0], [slw*0.5, -sl], [-slw*0.5, -sl]],
                "edges": [
                    {"id": "sl_l_cap", "type": SemanticEdgeType.SLEEVE_CAP, "start": [-slw*0.5, 0.0], "end": [slw*0.5, 0.0]},
                    {"id": "sl_l_hem", "type": SemanticEdgeType.HEM, "start": [slw*0.5, -sl], "end": [-slw*0.5, -sl]},
                ]
            },
            "right_sleeve": {
                "id": "panel_sleeve_right",
                "name": "Right Sleeve",
                "offset3d": [bw*0.5 + sl*0.5, 1.3, 0.0],
                "vertices": [[-slw*0.5, 0.0], [slw*0.5, 0.0], [slw*0.5, -sl], [-slw*0.5, -sl]],
                "edges": [
                    {"id": "sl_r_cap", "type": SemanticEdgeType.SLEEVE_CAP, "start": [-slw*0.5, 0.0], "end": [slw*0.5, 0.0]},
                    {"id": "sl_r_hem", "type": SemanticEdgeType.HEM, "start": [slw*0.5, -sl], "end": [-slw*0.5, -sl]},
                ]
            }
        }

        # Build Construction Graph
        graph = ConstructionGraph()
        graph.panels = list(panels.keys())

        # Add Sleeve components
        comp_sleeve_l = ComponentSpecification(
            id="comp_sleeve_l", type=ComponentType.SLEEVE, name="Left Sleeve Component",
            panel_references=["panel_sleeve_left"]
        )
        comp_sleeve_r = ComponentSpecification(
            id="comp_sleeve_r", type=ComponentType.SLEEVE, name="Right Sleeve Component",
            panel_references=["panel_sleeve_right"]
        )
        graph.add_component(comp_sleeve_l)
        graph.add_component(comp_sleeve_r)

        # Seams
        graph.seams.extend([
            ConstructionSeamRelationship(
                id="seam_rsh", panel_a="front", edge_a="f_rsh", edge_type_a=SemanticEdgeType.SHOULDER,
                panel_b="back", edge_b="b_rsh", edge_type_b=SemanticEdgeType.SHOULDER
            ),
            ConstructionSeamRelationship(
                id="seam_lsh", panel_a="front", edge_a="f_lsh", edge_type_a=SemanticEdgeType.SHOULDER,
                panel_b="back", edge_b="b_lsh", edge_type_b=SemanticEdgeType.SHOULDER
            ),
            ConstructionSeamRelationship(
                id="seam_rside", panel_a="front", edge_a="f_rside", edge_type_a=SemanticEdgeType.SIDE,
                panel_b="back", edge_b="b_rside", edge_type_b=SemanticEdgeType.SIDE
            ),
            ConstructionSeamRelationship(
                id="seam_lside", panel_a="front", edge_a="f_lside", edge_type_a=SemanticEdgeType.SIDE,
                panel_b="back", edge_b="b_lside", edge_type_b=SemanticEdgeType.SIDE
            ),
            ConstructionSeamRelationship(
                id="seam_arm_l", panel_a="left_sleeve", edge_a="sl_l_cap", edge_type_a=SemanticEdgeType.SLEEVE_CAP,
                panel_b="front", edge_b="f_larm", edge_type_b=SemanticEdgeType.ARMHOLE
            ),
            ConstructionSeamRelationship(
                id="seam_arm_r", panel_a="right_sleeve", edge_a="sl_r_cap", edge_type_a=SemanticEdgeType.SLEEVE_CAP,
                panel_b="front", edge_b="f_rarm", edge_type_b=SemanticEdgeType.ARMHOLE
            ),
        ])

        pattern_dict = {
            "name": "Parametric T-Shirt",
            "garment_type": GarmentType.T_SHIRT,
            "parameters": p_dict,
            "panels": panels,
            "seams": [s.dict() for s in graph.seams],
        }

        return pattern_dict, graph
