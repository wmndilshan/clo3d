"""
Phase 20 Data Models — Collection Profile, Design Language, Design DNA, Assortment Plan,
Cost Model, Season Profile, Design Brief, Collection Snapshot, Collection Health Report.
"""
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Any, Set
import time


@dataclass
class CollectionProfile:
    collection_id: str
    name: str
    season: str # Spring, Summer, Autumn, Winter
    theme: str
    target_market: str # WOMENS, MENS, UNISEX, CHILDREN, SPORT, LUXURY, STREETWEAR
    style_direction: str
    color_palette: List[str] = field(default_factory=list)
    material_direction: List[str] = field(default_factory=list)
    silhouette_direction: List[str] = field(default_factory=list)


@dataclass
class DesignLanguage:
    silhouette_vocabulary: Set[str] = field(default_factory=set)
    proportion_vocabulary: Set[str] = field(default_factory=set)
    construction_vocabulary: Set[str] = field(default_factory=set)
    material_vocabulary: Set[str] = field(default_factory=set)
    color_vocabulary: Set[str] = field(default_factory=set)
    detail_vocabulary: Set[str] = field(default_factory=set)


@dataclass
class DesignDNA:
    signature_silhouettes: List[str] = field(default_factory=list)
    signature_details: List[str] = field(default_factory=list)
    signature_proportions: List[str] = field(default_factory=list)
    signature_colors: List[str] = field(default_factory=list)
    signature_materials: List[str] = field(default_factory=list)


@dataclass
class AssortmentItem:
    garment_type: str
    target_role: str # ENTRY, CORE, STATEMENT, LAYERING, TOPS, BOTTOMS, OUTERWEAR, ACCESSORIES
    target_quantity: int
    allowed_materials: List[str] = field(default_factory=list)
    allowed_colorways: List[str] = field(default_factory=list)
    constraint_level: str = "TARGET" # MINIMUM, MAXIMUM, TARGET, OPTIONAL


@dataclass
class AssortmentPlan:
    collection_id: str
    items: List[AssortmentItem] = field(default_factory=list)


@dataclass
class CostBreakdown:
    material_cost: float
    trim_cost: float
    labor_estimate: float
    packaging_cost: float
    manufacturing_overhead: float
    is_estimated: bool = True

    @property
    def total_unit_cost(self) -> float:
        return (self.material_cost + self.trim_cost + self.labor_estimate +
                self.packaging_cost + self.manufacturing_overhead)


@dataclass
class SeasonProfile:
    season_id: str
    name: str # Spring-2027
    recommended_materials: List[str] = field(default_factory=list)
    temperature_range: str = "MODERATE"


@dataclass
class DesignBrief:
    brief_id: str
    concept: str
    silhouette: str
    materials: List[str]
    colors: List[str]
    details: List[str]
    target_role: str
    confidence: float
    evidence: List[str] = field(default_factory=list)


@dataclass
class CollectionSnapshot:
    snapshot_id: str
    collection_id: str
    revision_id: str
    garment_revisions: Dict[str, str] # garment_id -> revision_id
    colorway_ids: List[str]
    material_ids: List[str]
    look_ids: List[str]
    timestamp: float = field(default_factory=time.time)
    is_approved: bool = False


@dataclass
class CollectionHealthReport:
    collection_id: str
    cohesion_score: float # 0.0 to 1.0
    diversity_score: float # 0.0 to 1.0
    color_score: float
    material_score: float
    silhouette_score: float
    assortment_score: float
    manufacturing_score: float
    cost_score: float
    readiness_status: str # NOT_READY, IN_REVIEW, READY_FOR_PRODUCTION
    category_evidence: Dict[str, List[str]] = field(default_factory=dict)
