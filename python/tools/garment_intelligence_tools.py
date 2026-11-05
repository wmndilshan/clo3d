"""
AI Semantic Garment Intelligence Tools for Phase 5.
Exposes high-level garment classification, ontology inspection, component detection, and parametric pattern tools to LLM orchestration layers.
"""
from typing import Dict, List, Any, Optional
from python.ontology.garment_ontology import (
    GarmentType, GarmentFamily, GARMENT_FAMILY_MAP,
    ComponentSpecification, ComponentType
)
from python.ontology.parameter_registry import (
    get_parameter_schema, GARMENT_PARAMETER_SCHEMAS
)
from python.pattern.registry import global_pattern_registry


def classify_garment_intent(text_prompt: str) -> Dict[str, Any]:
    """Parse text prompt to infer intended GarmentType and GarmentFamily."""
    prompt_lower = text_prompt.lower()
    if "pants" in prompt_lower or "trousers" in prompt_lower or "jeans" in prompt_lower:
        gtype = GarmentType.PANTS
    elif "skirt" in prompt_lower:
        gtype = GarmentType.SKIRT
    elif "dress" in prompt_lower:
        gtype = GarmentType.DRESS
    elif "hoodie" in prompt_lower or "sweatshirt" in prompt_lower:
        gtype = GarmentType.HOODIE
    elif "shirt" in prompt_lower and "t-shirt" not in prompt_lower and "tshirt" not in prompt_lower:
        gtype = GarmentType.SHIRT
    else:
        gtype = GarmentType.T_SHIRT

    family = GARMENT_FAMILY_MAP[gtype]
    return {
        "garment_type": gtype.value,
        "garment_family": family.value,
        "supported_generators": [gen.value for gen in global_pattern_registry.list_supported_types()]
    }


def get_garment_schema_tool(garment_type_str: str) -> Dict[str, Any]:
    """Return parameter definitions and constraints for a given garment type."""
    try:
        gtype = GarmentType(garment_type_str.upper())
    except ValueError:
        gtype = GarmentType.T_SHIRT

    schema = get_parameter_schema(gtype)
    return {
        "garment_type": gtype.value,
        "parameters": {
            k: {
                "name": v.name,
                "unit": v.unit,
                "min": v.min_value,
                "max": v.max_value,
                "default": v.default_value,
                "description": v.semantic_description
            } for k, v in schema.items()
        }
    }


def generate_parametric_pattern_tool(garment_type_str: str, parameters: Dict[str, float]) -> Dict[str, Any]:
    """Generate pattern panels and construction graph using registered generators."""
    try:
        gtype = GarmentType(garment_type_str.upper())
    except ValueError:
        gtype = GarmentType.T_SHIRT

    spec_dict = {"parameters": parameters}
    pattern_dict, graph = global_pattern_registry.generate(gtype, spec_dict)
    return {
        "status": "success",
        "pattern": pattern_dict,
        "construction_graph": graph.dict()
    }
