"""
Parametric Skirt Pattern Generator implementing IPatternGenerator.
Includes Front & Back skirt panels, Waistband, side seams, and hem flared geometry.
"""
from typing import Dict, List, Any, Tuple
from python.ontology.garment_ontology import (
    GarmentType, ComponentType, SemanticEdgeType,
    ComponentSpecification, ConstructionSeamRelationship, ConstructionGraph
)
from python.pattern.interface import IPatternGenerator
from python.ontology.parameter_registry import SKIRT_PARAMETERS


class BasicSkirtPatternGenerator(IPatternGenerator):
    @property
    def garment_type(self) -> GarmentType:
        return GarmentType.SKIRT

    def supported_garment_types(self) -> List[GarmentType]:
        return [GarmentType.SKIRT]

    def validate(self, specification: Any) -> Tuple[bool, List[str]]:
        errors = []
        params = specification.parameters if hasattr(specification, "parameters") else specification.get("parameters", {})
        for name, pdef in SKIRT_PARAMETERS.items():
            val = params.get(name)
            if val is not None:
                v = val.value if hasattr(val, "value") else float(val)
                if v < pdef.min_value or v > pdef.max_value:
                    errors.append(f"Parameter '{name}' value {v} out of bounds [{pdef.min_value}, {pdef.max_value}]")
        return len(errors) == 0, errors

    def generate(self, specification: Any) -> Tuple[Dict[str, Any], ConstructionGraph]:
        p_dict = {k: pdef.default_value for k, pdef in SKIRT_PARAMETERS.items()}
        if hasattr(specification, "get_parameter"):
            for k in SKIRT_PARAMETERS.keys():
                p_dict[k] = specification.get_parameter(k, p_dict[k])
        elif isinstance(specification, dict) and "parameters" in specification:
            for k, v in specification["parameters"].items():
                p_dict[k] = v.get("value", p_dict[k]) if isinstance(v, dict) else float(v)

        w = p_dict["waist"]
        hip = p_dict["hip"]
        length = p_dict["length"]
        hem_w = p_dict["hem_width"]

        half_w = w * 0.5
        half_hip = hip * 0.5
        half_hem = hem_w * 0.5

        panels = {
            "front": {
                "id": "panel_front", "name": "Skirt Front Panel",
                "offset3d": [0.0, 0.8, 0.10],
                "vertices": [[-half_w, 0.0], [half_w, 0.0], [half_hip, -length*0.3], [half_hem, -length], [-half_hem, -length], [-half_hip, -length*0.3]],
                "edges": [
                    {"id": "sf_waist", "type": SemanticEdgeType.WAIST, "start": [-half_w, 0.0], "end": [half_w, 0.0]},
                    {"id": "sf_rside", "type": SemanticEdgeType.SIDE, "start": [half_w, 0.0], "end": [half_hem, -length]},
                    {"id": "sf_hem", "type": SemanticEdgeType.HEM, "start": [half_hem, -length], "end": [-half_hem, -length]},
                    {"id": "sf_lside", "type": SemanticEdgeType.SIDE, "start": [-half_hem, -length], "end": [-half_w, 0.0]},
                ]
            },
            "back": {
                "id": "panel_back", "name": "Skirt Back Panel",
                "offset3d": [0.0, 0.8, -0.10],
                "vertices": [[-half_w, 0.0], [half_w, 0.0], [half_hip, -length*0.3], [half_hem, -length], [-half_hem, -length], [-half_hip, -length*0.3]],
                "edges": [
                    {"id": "sb_waist", "type": SemanticEdgeType.WAIST, "start": [-half_w, 0.0], "end": [half_w, 0.0]},
                    {"id": "sb_rside", "type": SemanticEdgeType.SIDE, "start": [half_w, 0.0], "end": [half_hem, -length]},
                    {"id": "sb_hem", "type": SemanticEdgeType.HEM, "start": [half_hem, -length], "end": [-half_hem, -length]},
                    {"id": "sb_lside", "type": SemanticEdgeType.SIDE, "start": [-half_hem, -length], "end": [-half_w, 0.0]},
                ]
            },
            "waistband": {
                "id": "panel_waistband", "name": "Skirt Waistband",
                "offset3d": [0.0, 0.85, 0.0],
                "vertices": [[-w, 0.0], [w, 0.0], [w, 0.04], [-w, 0.04]],
                "edges": [
                    {"id": "swb_bottom", "type": SemanticEdgeType.WAIST, "start": [-w, 0.0], "end": [w, 0.0]},
                    {"id": "swb_top", "type": SemanticEdgeType.WAIST, "start": [w, 0.04], "end": [-w, 0.04]},
                ]
            }
        }

        graph = ConstructionGraph()
        graph.panels = list(panels.keys())

        comp_waistband = ComponentSpecification(
            id="comp_waistband", type=ComponentType.WAISTBAND, name="Skirt Waistband Component",
            panel_references=["panel_waistband"]
        )
        graph.add_component(comp_waistband)

        graph.seams.extend([
            ConstructionSeamRelationship(id="seam_s_side_r", panel_a="front", edge_a="sf_rside", edge_type_a=SemanticEdgeType.SIDE, panel_b="back", edge_b="sb_rside", edge_type_b=SemanticEdgeType.SIDE),
            ConstructionSeamRelationship(id="seam_s_side_l", panel_a="front", edge_a="sf_lside", edge_type_a=SemanticEdgeType.SIDE, panel_b="back", edge_b="sb_lside", edge_type_b=SemanticEdgeType.SIDE),
        ])

        pattern_dict = {
            "name": "Parametric Skirt",
            "garment_type": GarmentType.SKIRT,
            "parameters": p_dict,
            "panels": panels,
            "seams": [s.dict() for s in graph.seams],
        }

        return pattern_dict, graph
