"""
Parametric Dress Pattern Generator implementing IPatternGenerator.
Combines upper torso bodice and lower skirt panel extensions.
"""
from typing import Dict, List, Any, Tuple
from python.ontology.garment_ontology import (
    GarmentType, ComponentType, SemanticEdgeType,
    ComponentSpecification, ConstructionSeamRelationship, ConstructionGraph
)
from python.pattern.interface import IPatternGenerator
from python.ontology.parameter_registry import DRESS_PARAMETERS


class BasicDressPatternGenerator(IPatternGenerator):
    @property
    def garment_type(self) -> GarmentType:
        return GarmentType.DRESS

    def supported_garment_types(self) -> List[GarmentType]:
        return [GarmentType.DRESS]

    def validate(self, specification: Any) -> Tuple[bool, List[str]]:
        errors = []
        params = specification.parameters if hasattr(specification, "parameters") else specification.get("parameters", {})
        for name, pdef in DRESS_PARAMETERS.items():
            val = params.get(name)
            if val is not None:
                v = val.value if hasattr(val, "value") else float(val)
                if v < pdef.min_value or v > pdef.max_value:
                    errors.append(f"Parameter '{name}' value {v} out of bounds [{pdef.min_value}, {pdef.max_value}]")
        return len(errors) == 0, errors

    def generate(self, specification: Any) -> Tuple[Dict[str, Any], ConstructionGraph]:
        p_dict = {k: pdef.default_value for k, pdef in DRESS_PARAMETERS.items()}
        if hasattr(specification, "get_parameter"):
            for k in DRESS_PARAMETERS.keys():
                p_dict[k] = specification.get_parameter(k, p_dict[k])
        elif isinstance(specification, dict) and "parameters" in specification:
            for k, v in specification["parameters"].items():
                p_dict[k] = v.get("value", p_dict[k]) if isinstance(v, dict) else float(v)

        bust = p_dict["bust"]
        waist = p_dict["waist"]
        hip = p_dict["hip"]
        length = p_dict["length"]
        sw = p_dict["shoulder_width"]

        half_bust = bust * 0.5
        half_waist = waist * 0.5
        half_hip = hip * 0.5
        half_sw = sw * 0.5
        nw = 0.18

        panels = {
            "front": {
                "id": "panel_front", "name": "Dress Front Panel",
                "offset3d": [0.0, 1.0, 0.12],
                "vertices": [[-half_hip, -length + 0.7], [-half_waist, 0.0], [-half_bust, 0.4], [-half_sw, 0.7], [-nw*0.5, 0.7], [nw*0.5, 0.7], [half_sw, 0.7], [half_bust, 0.4], [half_waist, 0.0], [half_hip, -length + 0.7]],
                "edges": [
                    {"id": "df_hem", "type": SemanticEdgeType.HEM, "start": [-half_hip, -length + 0.7], "end": [half_hip, -length + 0.7]},
                    {"id": "df_rside", "type": SemanticEdgeType.SIDE, "start": [half_hip, -length + 0.7], "end": [half_sw, 0.7]},
                    {"id": "df_rsh", "type": SemanticEdgeType.SHOULDER, "start": [half_sw, 0.7], "end": [nw*0.5, 0.7]},
                    {"id": "df_neck", "type": SemanticEdgeType.NECKLINE, "start": [nw*0.5, 0.7], "end": [-nw*0.5, 0.7]},
                    {"id": "df_lsh", "type": SemanticEdgeType.SHOULDER, "start": [-nw*0.5, 0.7], "end": [-half_sw, 0.7]},
                    {"id": "df_lside", "type": SemanticEdgeType.SIDE, "start": [-half_sw, 0.7], "end": [-half_hip, -length + 0.7]},
                ]
            },
            "back": {
                "id": "panel_back", "name": "Dress Back Panel",
                "offset3d": [0.0, 1.0, -0.12],
                "vertices": [[-half_hip, -length + 0.7], [-half_waist, 0.0], [-half_bust, 0.4], [-half_sw, 0.7], [-nw*0.5, 0.7], [nw*0.5, 0.7], [half_sw, 0.7], [half_bust, 0.4], [half_waist, 0.0], [half_hip, -length + 0.7]],
                "edges": [
                    {"id": "db_hem", "type": SemanticEdgeType.HEM, "start": [-half_hip, -length + 0.7], "end": [half_hip, -length + 0.7]},
                    {"id": "db_rside", "type": SemanticEdgeType.SIDE, "start": [half_hip, -length + 0.7], "end": [half_sw, 0.7]},
                    {"id": "db_rsh", "type": SemanticEdgeType.SHOULDER, "start": [half_sw, 0.7], "end": [nw*0.5, 0.7]},
                    {"id": "db_neck", "type": SemanticEdgeType.NECKLINE, "start": [nw*0.5, 0.7], "end": [-nw*0.5, 0.7]},
                    {"id": "db_lsh", "type": SemanticEdgeType.SHOULDER, "start": [-nw*0.5, 0.7], "end": [-half_sw, 0.7]},
                    {"id": "db_lside", "type": SemanticEdgeType.SIDE, "start": [-half_sw, 0.7], "end": [-half_hip, -length + 0.7]},
                ]
            }
        }

        graph = ConstructionGraph()
        graph.panels = list(panels.keys())

        graph.seams.extend([
            ConstructionSeamRelationship(id="seam_d_sh_r", panel_a="front", edge_a="df_rsh", edge_type_a=SemanticEdgeType.SHOULDER, panel_b="back", edge_b="db_rsh", edge_type_b=SemanticEdgeType.SHOULDER),
            ConstructionSeamRelationship(id="seam_d_sh_l", panel_a="front", edge_a="df_lsh", edge_type_a=SemanticEdgeType.SHOULDER, panel_b="back", edge_b="db_lsh", edge_type_b=SemanticEdgeType.SHOULDER),
            ConstructionSeamRelationship(id="seam_d_side_r", panel_a="front", edge_a="df_rside", edge_type_a=SemanticEdgeType.SIDE, panel_b="back", edge_b="db_rside", edge_type_b=SemanticEdgeType.SIDE),
            ConstructionSeamRelationship(id="seam_d_side_l", panel_a="front", edge_a="df_lside", edge_type_a=SemanticEdgeType.SIDE, panel_b="back", edge_b="db_lside", edge_type_b=SemanticEdgeType.SIDE),
        ])

        pattern_dict = {
            "name": "Parametric Dress",
            "garment_type": GarmentType.DRESS,
            "parameters": p_dict,
            "panels": panels,
            "seams": [s.dict() for s in graph.seams],
        }

        return pattern_dict, graph
