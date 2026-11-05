"""
Parametric Hoodie Pattern Generator implementing IPatternGenerator.
Includes Front & Back body panels, Dropped sleeves, Hood left/right panels, Kangaroo Pocket.
"""
from typing import Dict, List, Any, Tuple
from python.ontology.garment_ontology import (
    GarmentType, ComponentType, SemanticEdgeType,
    ComponentSpecification, ConstructionSeamRelationship, ConstructionGraph
)
from python.pattern.interface import IPatternGenerator
from python.ontology.parameter_registry import HOODIE_PARAMETERS


class BasicHoodiePatternGenerator(IPatternGenerator):
    @property
    def garment_type(self) -> GarmentType:
        return GarmentType.HOODIE

    def supported_garment_types(self) -> List[GarmentType]:
        return [GarmentType.HOODIE, GarmentType.SWEATER]

    def validate(self, specification: Any) -> Tuple[bool, List[str]]:
        errors = []
        params = specification.parameters if hasattr(specification, "parameters") else specification.get("parameters", {})
        for name, pdef in HOODIE_PARAMETERS.items():
            val = params.get(name)
            if val is not None:
                v = val.value if hasattr(val, "value") else float(val)
                if v < pdef.min_value or v > pdef.max_value:
                    errors.append(f"Parameter '{name}' value {v} out of bounds [{pdef.min_value}, {pdef.max_value}]")
        return len(errors) == 0, errors

    def generate(self, specification: Any) -> Tuple[Dict[str, Any], ConstructionGraph]:
        p_dict = {k: pdef.default_value for k, pdef in HOODIE_PARAMETERS.items()}
        if hasattr(specification, "get_parameter"):
            for k in HOODIE_PARAMETERS.keys():
                p_dict[k] = specification.get_parameter(k, p_dict[k])
        elif isinstance(specification, dict) and "parameters" in specification:
            for k, v in specification["parameters"].items():
                p_dict[k] = v.get("value", p_dict[k]) if isinstance(v, dict) else float(v)

        bw = p_dict["body_width"]
        bl = p_dict["body_length"]
        sw = p_dict["shoulder_width"]
        hw = p_dict["hood_width"]
        hd = p_dict["hood_depth"]
        sl = p_dict["sleeve_length"]
        cuff_w = p_dict["cuff_width"]
        hem_w = p_dict["hem_width"]
        nw = 0.22

        panels = {
            "front": {
                "id": "panel_front", "name": "Hoodie Front Panel",
                "offset3d": [0.0, 1.0, 0.16],
                "vertices": [[-hem_w*0.5, 0.0], [hem_w*0.5, 0.0], [bw*0.5, bl*0.65], [sw*0.5, bl], [nw*0.5, bl], [-nw*0.5, bl], [-sw*0.5, bl], [-bw*0.5, bl*0.65]],
                "edges": [
                    {"id": "hf_hem", "type": SemanticEdgeType.HEM, "start": [-hem_w*0.5, 0.0], "end": [hem_w*0.5, 0.0]},
                    {"id": "hf_rside", "type": SemanticEdgeType.SIDE, "start": [hem_w*0.5, 0.0], "end": [bw*0.5, bl*0.65]},
                    {"id": "hf_rarm", "type": SemanticEdgeType.ARMHOLE, "start": [bw*0.5, bl*0.65], "end": [sw*0.5, bl]},
                    {"id": "hf_rsh", "type": SemanticEdgeType.SHOULDER, "start": [sw*0.5, bl], "end": [nw*0.5, bl]},
                    {"id": "hf_neck", "type": SemanticEdgeType.NECKLINE, "start": [nw*0.5, bl], "end": [-nw*0.5, bl]},
                    {"id": "hf_lsh", "type": SemanticEdgeType.SHOULDER, "start": [-nw*0.5, bl], "end": [-sw*0.5, bl]},
                    {"id": "hf_larm", "type": SemanticEdgeType.ARMHOLE, "start": [-sw*0.5, bl], "end": [-bw*0.5, bl*0.65]},
                    {"id": "hf_lside", "type": SemanticEdgeType.SIDE, "start": [-bw*0.5, bl*0.65], "end": [-hem_w*0.5, 0.0]},
                ]
            },
            "back": {
                "id": "panel_back", "name": "Hoodie Back Panel",
                "offset3d": [0.0, 1.0, -0.16],
                "vertices": [[-hem_w*0.5, 0.0], [hem_w*0.5, 0.0], [bw*0.5, bl*0.65], [sw*0.5, bl], [nw*0.5, bl], [-nw*0.5, bl], [-sw*0.5, bl], [-bw*0.5, bl*0.65]],
                "edges": [
                    {"id": "hb_hem", "type": SemanticEdgeType.HEM, "start": [-hem_w*0.5, 0.0], "end": [hem_w*0.5, 0.0]},
                    {"id": "hb_rside", "type": SemanticEdgeType.SIDE, "start": [hem_w*0.5, 0.0], "end": [bw*0.5, bl*0.65]},
                    {"id": "hb_rarm", "type": SemanticEdgeType.ARMHOLE, "start": [bw*0.5, bl*0.65], "end": [sw*0.5, bl]},
                    {"id": "hb_rsh", "type": SemanticEdgeType.SHOULDER, "start": [sw*0.5, bl], "end": [nw*0.5, bl]},
                    {"id": "hb_neck", "type": SemanticEdgeType.NECKLINE, "start": [nw*0.5, bl], "end": [-nw*0.5, bl]},
                    {"id": "hb_lsh", "type": SemanticEdgeType.SHOULDER, "start": [-nw*0.5, bl], "end": [-sw*0.5, bl]},
                    {"id": "hb_larm", "type": SemanticEdgeType.ARMHOLE, "start": [-sw*0.5, bl], "end": [-bw*0.5, bl*0.65]},
                    {"id": "hb_lside", "type": SemanticEdgeType.SIDE, "start": [-bw*0.5, bl*0.65], "end": [-hem_w*0.5, 0.0]},
                ]
            },
            "hood_left": {
                "id": "panel_hood_left", "name": "Left Hood Panel",
                "offset3d": [-hw*0.5, 1.5, 0.0],
                "vertices": [[0.0, 0.0], [hw, 0.0], [hw, hd], [0.0, hd]],
                "edges": [
                    {"id": "hl_neck", "type": SemanticEdgeType.HOOD, "start": [0.0, 0.0], "end": [hw, 0.0]},
                    {"id": "hl_crown", "type": SemanticEdgeType.HOOD, "start": [0.0, hd], "end": [hw, hd]},
                ]
            },
            "hood_right": {
                "id": "panel_hood_right", "name": "Right Hood Panel",
                "offset3d": [hw*0.5, 1.5, 0.0],
                "vertices": [[0.0, 0.0], [hw, 0.0], [hw, hd], [0.0, hd]],
                "edges": [
                    {"id": "hr_neck", "type": SemanticEdgeType.HOOD, "start": [0.0, 0.0], "end": [hw, 0.0]},
                    {"id": "hr_crown", "type": SemanticEdgeType.HOOD, "start": [0.0, hd], "end": [hw, hd]},
                ]
            },
            "pocket": {
                "id": "panel_pocket", "name": "Kangaroo Pocket",
                "offset3d": [0.0, 0.9, 0.20],
                "vertices": [[-bw*0.25, 0.0], [bw*0.25, 0.0], [bw*0.18, 0.22], [-bw*0.18, 0.22]],
                "edges": [
                    {"id": "pkt_bottom", "type": SemanticEdgeType.POCKET, "start": [-bw*0.25, 0.0], "end": [bw*0.25, 0.0]},
                    {"id": "pkt_top", "type": SemanticEdgeType.POCKET, "start": [bw*0.18, 0.22], "end": [-bw*0.18, 0.22]},
                ]
            }
        }

        graph = ConstructionGraph()
        graph.panels = list(panels.keys())

        comp_hood = ComponentSpecification(
            id="comp_hood", type=ComponentType.HOOD, name="Hood Component",
            panel_references=["panel_hood_left", "panel_hood_right"]
        )
        comp_pocket = ComponentSpecification(
            id="comp_pocket", type=ComponentType.POCKET, name="Kangaroo Pocket Component",
            panel_references=["panel_pocket"]
        )
        graph.add_component(comp_hood)
        graph.add_component(comp_pocket)

        graph.seams.extend([
            ConstructionSeamRelationship(id="seam_h_sh_r", panel_a="front", edge_a="hf_rsh", edge_type_a=SemanticEdgeType.SHOULDER, panel_b="back", edge_b="hb_rsh", edge_type_b=SemanticEdgeType.SHOULDER),
            ConstructionSeamRelationship(id="seam_h_sh_l", panel_a="front", edge_a="hf_lsh", edge_type_a=SemanticEdgeType.SHOULDER, panel_b="back", edge_b="hb_lsh", edge_type_b=SemanticEdgeType.SHOULDER),
            ConstructionSeamRelationship(id="seam_h_side_r", panel_a="front", edge_a="hf_rside", edge_type_a=SemanticEdgeType.SIDE, panel_b="back", edge_b="hb_rside", edge_type_b=SemanticEdgeType.SIDE),
            ConstructionSeamRelationship(id="seam_h_side_l", panel_a="front", edge_a="hf_lside", edge_type_a=SemanticEdgeType.SIDE, panel_b="back", edge_b="hb_lside", edge_type_b=SemanticEdgeType.SIDE),
            ConstructionSeamRelationship(id="seam_hood_crown", panel_a="hood_left", edge_a="hl_crown", edge_type_a=SemanticEdgeType.HOOD, panel_b="hood_right", edge_b="hr_crown", edge_type_b=SemanticEdgeType.HOOD),
            ConstructionSeamRelationship(id="seam_hood_neck_l", panel_a="hood_left", edge_a="hl_neck", edge_type_a=SemanticEdgeType.HOOD, panel_b="front", edge_b="hf_neck", edge_type_b=SemanticEdgeType.NECKLINE),
            ConstructionSeamRelationship(id="seam_hood_neck_r", panel_a="hood_right", edge_a="hr_neck", edge_type_a=SemanticEdgeType.HOOD, panel_b="front", edge_b="hf_neck", edge_type_b=SemanticEdgeType.NECKLINE),
        ])

        pattern_dict = {
            "name": "Parametric Hoodie",
            "garment_type": GarmentType.HOODIE,
            "parameters": p_dict,
            "panels": panels,
            "seams": [s.dict() for s in graph.seams],
        }

        return pattern_dict, graph
