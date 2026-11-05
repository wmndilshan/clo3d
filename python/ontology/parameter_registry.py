"""
Parameter Definitions and Registry for Phase 5.
"""
from typing import Dict, List, Optional, Any
from pydantic import BaseModel, Field
from python.ontology.garment_ontology import GarmentType


class ParameterDefinition(BaseModel):
    name: str
    type: str = "float"
    unit: str = "m"
    min_value: float
    max_value: float
    default_value: float
    semantic_description: str
    dependencies: List[str] = Field(default_factory=list)
    optimizable: bool = True


# Standard Parametric Definitions per Garment Type
TSHIRT_PARAMETERS: Dict[str, ParameterDefinition] = {
    "body_width": ParameterDefinition(
        name="body_width", unit="m", min_value=0.35, max_value=0.85, default_value=0.52,
        semantic_description="Half-chest width of the shirt across front panel",
        optimizable=True
    ),
    "body_length": ParameterDefinition(
        name="body_length", unit="m", min_value=0.45, max_value=1.10, default_value=0.70,
        semantic_description="Total vertical length from high shoulder point to bottom hem",
        optimizable=True
    ),
    "shoulder_width": ParameterDefinition(
        name="shoulder_width", unit="m", min_value=0.30, max_value=0.70, default_value=0.46,
        semantic_description="Total distance across shoulders from seam to seam",
        optimizable=True
    ),
    "neck_width": ParameterDefinition(
        name="neck_width", unit="m", min_value=0.12, max_value=0.30, default_value=0.18,
        semantic_description="Width of the neck opening",
        optimizable=True
    ),
    "neck_depth": ParameterDefinition(
        name="neck_depth", unit="m", min_value=0.04, max_value=0.22, default_value=0.09,
        semantic_description="Front neckline drop depth",
        optimizable=True
    ),
    "sleeve_length": ParameterDefinition(
        name="sleeve_length", unit="m", min_value=0.10, max_value=0.85, default_value=0.22,
        semantic_description="Length of sleeve from shoulder cap to cuff edge",
        optimizable=True
    ),
    "sleeve_width": ParameterDefinition(
        name="sleeve_width", unit="m", min_value=0.12, max_value=0.35, default_value=0.20,
        semantic_description="Half-width of sleeve opening",
        optimizable=True
    ),
}

SHIRT_PARAMETERS: Dict[str, ParameterDefinition] = {
    "chest_width": ParameterDefinition(
        name="chest_width", unit="m", min_value=0.40, max_value=0.90, default_value=0.55,
        semantic_description="Chest width across front panels", optimizable=True
    ),
    "body_length": ParameterDefinition(
        name="body_length", unit="m", min_value=0.55, max_value=1.15, default_value=0.75,
        semantic_description="Full length from shoulder to shirt tail", optimizable=True
    ),
    "shoulder_width": ParameterDefinition(
        name="shoulder_width", unit="m", min_value=0.35, max_value=0.70, default_value=0.46,
        semantic_description="Shoulder width seam-to-seam", optimizable=True
    ),
    "collar_width": ParameterDefinition(
        name="collar_width", unit="m", min_value=0.14, max_value=0.28, default_value=0.20,
        semantic_description="Collar neck band width", optimizable=True
    ),
    "collar_height": ParameterDefinition(
        name="collar_height", unit="m", min_value=0.03, max_value=0.08, default_value=0.05,
        semantic_description="Standing height of collar", optimizable=True
    ),
    "sleeve_length": ParameterDefinition(
        name="sleeve_length", unit="m", min_value=0.15, max_value=0.85, default_value=0.62,
        semantic_description="Full sleeve length", optimizable=True
    ),
    "cuff_width": ParameterDefinition(
        name="cuff_width", unit="m", min_value=0.08, max_value=0.18, default_value=0.12,
        semantic_description="Wrist cuff width", optimizable=True
    ),
    "placket_width": ParameterDefinition(
        name="placket_width", unit="m", min_value=0.02, max_value=0.06, default_value=0.035,
        semantic_description="Button placket strip width", optimizable=False
    ),
}

PANTS_PARAMETERS: Dict[str, ParameterDefinition] = {
    "waist": ParameterDefinition(
        name="waist", unit="m", min_value=0.30, max_value=0.70, default_value=0.42,
        semantic_description="Half-waist circumference of waistband", optimizable=True
    ),
    "hip": ParameterDefinition(
        name="hip", unit="m", min_value=0.38, max_value=0.80, default_value=0.52,
        semantic_description="Half-hip width across widest seat point", optimizable=True
    ),
    "rise": ParameterDefinition(
        name="rise", unit="m", min_value=0.18, max_value=0.45, default_value=0.28,
        semantic_description="Vertical crotch rise from waistband to inseam join", optimizable=True
    ),
    "inseam": ParameterDefinition(
        name="inseam", unit="m", min_value=0.20, max_value=1.10, default_value=0.78,
        semantic_description="Inner leg length from crotch to cuff", optimizable=True
    ),
    "outseam": ParameterDefinition(
        name="outseam", unit="m", min_value=0.35, max_value=1.35, default_value=1.04,
        semantic_description="Outer leg length from waist to hem", dependencies=["rise", "inseam"], optimizable=True
    ),
    "leg_width": ParameterDefinition(
        name="leg_width", unit="m", min_value=0.15, max_value=0.45, default_value=0.26,
        semantic_description="Thigh width at crotch line", optimizable=True
    ),
    "cuff_width": ParameterDefinition(
        name="cuff_width", unit="m", min_value=0.10, max_value=0.35, default_value=0.19,
        semantic_description="Ankle leg opening half-width", optimizable=True
    ),
}

SKIRT_PARAMETERS: Dict[str, ParameterDefinition] = {
    "waist": ParameterDefinition(
        name="waist", unit="m", min_value=0.28, max_value=0.65, default_value=0.38,
        semantic_description="Half-waist circumference", optimizable=True
    ),
    "hip": ParameterDefinition(
        name="hip", unit="m", min_value=0.35, max_value=0.75, default_value=0.48,
        semantic_description="Half-hip width", optimizable=True
    ),
    "length": ParameterDefinition(
        name="length", unit="m", min_value=0.30, max_value=1.20, default_value=0.65,
        semantic_description="Total length from waistband to hem", optimizable=True
    ),
    "hem_width": ParameterDefinition(
        name="hem_width", unit="m", min_value=0.35, max_value=1.40, default_value=0.60,
        semantic_description="Half-width of bottom hem (flare)", optimizable=True
    ),
}

DRESS_PARAMETERS: Dict[str, ParameterDefinition] = {
    "bust": ParameterDefinition(
        name="bust", unit="m", min_value=0.35, max_value=0.75, default_value=0.46,
        semantic_description="Half-bust circumference", optimizable=True
    ),
    "waist": ParameterDefinition(
        name="waist", unit="m", min_value=0.28, max_value=0.65, default_value=0.38,
        semantic_description="Half-waist circumference at waistline", optimizable=True
    ),
    "hip": ParameterDefinition(
        name="hip", unit="m", min_value=0.35, max_value=0.80, default_value=0.50,
        semantic_description="Half-hip width", optimizable=True
    ),
    "length": ParameterDefinition(
        name="length", unit="m", min_value=0.60, max_value=1.60, default_value=1.10,
        semantic_description="Total dress length from high shoulder to hem", optimizable=True
    ),
    "shoulder_width": ParameterDefinition(
        name="shoulder_width", unit="m", min_value=0.30, max_value=0.65, default_value=0.42,
        semantic_description="Shoulder width seam-to-seam", optimizable=True
    ),
    "sleeve_length": ParameterDefinition(
        name="sleeve_length", unit="m", min_value=0.0, max_value=0.75, default_value=0.20,
        semantic_description="Sleeve length (0 for sleeveless)", optimizable=True
    ),
}

HOODIE_PARAMETERS: Dict[str, ParameterDefinition] = {
    "body_width": ParameterDefinition(
        name="body_width", unit="m", min_value=0.45, max_value=0.90, default_value=0.60,
        semantic_description="Chest width (relaxed oversized fit)", optimizable=True
    ),
    "body_length": ParameterDefinition(
        name="body_length", unit="m", min_value=0.50, max_value=1.10, default_value=0.72,
        semantic_description="Body length from shoulder to ribbing hem", optimizable=True
    ),
    "shoulder_width": ParameterDefinition(
        name="shoulder_width", unit="m", min_value=0.40, max_value=0.75, default_value=0.52,
        semantic_description="Dropped shoulder width", optimizable=True
    ),
    "hood_width": ParameterDefinition(
        name="hood_width", unit="m", min_value=0.20, max_value=0.45, default_value=0.30,
        semantic_description="Half-width profile of hood", optimizable=True
    ),
    "hood_depth": ParameterDefinition(
        name="hood_depth", unit="m", min_value=0.25, max_value=0.50, default_value=0.38,
        semantic_description="Vertical depth of hood from neckline to crown", optimizable=True
    ),
    "sleeve_length": ParameterDefinition(
        name="sleeve_length", unit="m", min_value=0.40, max_value=0.85, default_value=0.65,
        semantic_description="Sleeve length", optimizable=True
    ),
    "cuff_width": ParameterDefinition(
        name="cuff_width", unit="m", min_value=0.08, max_value=0.18, default_value=0.11,
        semantic_description="Ribbed wrist cuff half-width", optimizable=True
    ),
    "hem_width": ParameterDefinition(
        name="hem_width", unit="m", min_value=0.40, max_value=0.80, default_value=0.52,
        semantic_description="Bottom ribbing hem width", optimizable=True
    ),
}

GARMENT_PARAMETER_SCHEMAS: Dict[GarmentType, Dict[str, ParameterDefinition]] = {
    GarmentType.T_SHIRT: TSHIRT_PARAMETERS,
    GarmentType.SHIRT:   SHIRT_PARAMETERS,
    GarmentType.PANTS:   PANTS_PARAMETERS,
    GarmentType.SKIRT:   SKIRT_PARAMETERS,
    GarmentType.DRESS:   DRESS_PARAMETERS,
    GarmentType.HOODIE:  HOODIE_PARAMETERS,
}


def get_parameter_schema(garment_type: GarmentType) -> Dict[str, ParameterDefinition]:
    return GARMENT_PARAMETER_SCHEMAS.get(garment_type, TSHIRT_PARAMETERS)
