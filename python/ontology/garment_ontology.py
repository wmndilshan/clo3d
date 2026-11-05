"""
Garment Ontology & Construction Component Models for Phase 5.
"""
from enum import Enum
from typing import Dict, List, Optional, Any, Set
from pydantic import BaseModel, Field


class GarmentFamily(str, Enum):
    UPPER_BODY = "UPPER_BODY"
    LOWER_BODY = "LOWER_BODY"
    FULL_BODY  = "FULL_BODY"


class GarmentType(str, Enum):
    # Upper body
    T_SHIRT = "T_SHIRT"
    SHIRT   = "SHIRT"
    BLOUSE  = "BLOUSE"
    HOODIE  = "HOODIE"
    SWEATER = "SWEATER"
    JACKET  = "JACKET"
    COAT    = "COAT"
    TOP     = "TOP"

    # Lower body
    PANTS   = "PANTS"
    SHORTS  = "SHORTS"
    SKIRT   = "SKIRT"

    # Full body
    DRESS    = "DRESS"
    JUMPSUIT = "JUMPSUIT"
    OVERALL  = "OVERALL"

    UNKNOWN  = "UNKNOWN"


class SemanticEdgeType(str, Enum):
    SHOULDER     = "SHOULDER"
    ARMHOLE      = "ARMHOLE"
    SIDE         = "SIDE"
    HEM          = "HEM"
    NECKLINE     = "NECKLINE"
    SLEEVE_CAP   = "SLEEVE_CAP"
    SLEEVE_SEAM  = "SLEEVE_SEAM"
    WAIST        = "WAIST"
    INSEAM       = "INSEAM"
    OUTSEAM      = "OUTSEAM"
    RISE         = "RISE"
    CUFF         = "CUFF"
    COLLAR       = "COLLAR"
    PLACKET      = "PLACKET"
    POCKET       = "POCKET"
    HOOD         = "HOOD"
    INTERNAL     = "INTERNAL"
    UNKNOWN      = "UNKNOWN"


class ComponentType(str, Enum):
    SLEEVE    = "SLEEVE"
    COLLAR    = "COLLAR"
    CUFF      = "CUFF"
    POCKET    = "POCKET"
    WAISTBAND = "WAISTBAND"
    HEM       = "HEM"
    PLACKET   = "PLACKET"
    HOOD      = "HOOD"
    CLOSURE   = "CLOSURE"
    DART      = "DART"
    PLEAT     = "PLEAT"
    YOKE      = "YOKE"


class ClosureType(str, Enum):
    BUTTON    = "BUTTON"
    ZIPPER    = "ZIPPER"
    SNAP      = "SNAP"
    PULLOVER  = "PULLOVER"
    OPEN      = "OPEN"
    UNKNOWN   = "UNKNOWN"


class SymmetryType(str, Enum):
    FULL_SYMMETRY        = "FULL_SYMMETRY"
    APPROXIMATE_SYMMETRY = "APPROXIMATE_SYMMETRY"
    ASYMMETRIC           = "ASYMMETRIC"
    UNKNOWN              = "UNKNOWN"


class ComponentSpecification(BaseModel):
    id: str
    type: ComponentType
    name: str
    confidence: float = 1.0
    parameters: Dict[str, Any] = Field(default_factory=dict)
    panel_references: List[str] = Field(default_factory=list)
    edge_references: List[str] = Field(default_factory=list)
    parent_component_id: Optional[str] = None


class ConstructionSeamRelationship(BaseModel):
    id: str
    panel_a: str
    edge_a: str
    edge_type_a: SemanticEdgeType
    panel_b: str
    edge_b: str
    edge_type_b: SemanticEdgeType
    seam_type: str = "BASIC"
    allowance_m: float = 0.01


class ConstructionGraph(BaseModel):
    panels: List[str] = Field(default_factory=list)
    components: Dict[str, ComponentSpecification] = Field(default_factory=dict)
    seams: List[ConstructionSeamRelationship] = Field(default_factory=list)
    dependencies: Dict[str, List[str]] = Field(default_factory=dict)

    def add_component(self, comp: ComponentSpecification, parent_id: Optional[str] = None):
        self.components[comp.id] = comp
        if parent_id:
            comp.parent_component_id = parent_id
            if parent_id not in self.dependencies:
                self.dependencies[parent_id] = []
            self.dependencies[parent_id].append(comp.id)

    def remove_component(self, comp_id: str) -> List[str]:
        """Cascade remove component and its dependents."""
        removed = []
        stack = [comp_id]
        while stack:
            curr = stack.pop()
            if curr in self.components:
                del self.components[curr]
                removed.append(curr)
            # Find dependents
            children = self.dependencies.pop(curr, [])
            stack.extend(children)
        return removed


GARMENT_FAMILY_MAP: Dict[GarmentType, GarmentFamily] = {
    GarmentType.T_SHIRT: GarmentFamily.UPPER_BODY,
    GarmentType.SHIRT:   GarmentFamily.UPPER_BODY,
    GarmentType.BLOUSE:  GarmentFamily.UPPER_BODY,
    GarmentType.HOODIE:  GarmentFamily.UPPER_BODY,
    GarmentType.SWEATER: GarmentFamily.UPPER_BODY,
    GarmentType.JACKET:  GarmentFamily.UPPER_BODY,
    GarmentType.COAT:    GarmentFamily.UPPER_BODY,
    GarmentType.TOP:     GarmentFamily.UPPER_BODY,

    GarmentType.PANTS:   GarmentFamily.LOWER_BODY,
    GarmentType.SHORTS:  GarmentFamily.LOWER_BODY,
    GarmentType.SKIRT:   GarmentFamily.LOWER_BODY,

    GarmentType.DRESS:    GarmentFamily.FULL_BODY,
    GarmentType.JUMPSUIT: GarmentFamily.FULL_BODY,
    GarmentType.OVERALL:  GarmentFamily.FULL_BODY,
    GarmentType.UNKNOWN:  GarmentFamily.UPPER_BODY,
}
