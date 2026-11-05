"""
Design Project Model, Statuses, and Asset Graph.
Defines DesignProject, design status lifecycle, GarmentVariant lineages,
and asset references without duplicating underlying garment data.
"""
from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Optional, Any
import time


@dataclass
class GarmentVariant:
    variant_id: str
    variant_name: str
    base_garment_id: str
    lineage_notes: str = "Base design variant"
    revision: str = "R01"


@dataclass
class DesignProject:
    project_id: str
    name: str
    description: str = ""
    designer: str = "Lead Fashion Designer"
    brand: str = "Clo3D Couture"
    season: str = "Summer 2027"
    collection: str = "Main Collection"
    status: str = "CONCEPT" # CONCEPT, DEVELOPMENT, FITTING, REVIEW, APPROVED, PRODUCTION, ARCHIVED
    created_at: float = field(default_factory=time.time)
    updated_at: float = field(default_factory=time.time)
    revision: str = "R01"
    garment_ids: List[str] = field(default_factory=list)
    variants: List[GarmentVariant] = field(default_factory=list)
    material_ids: List[str] = field(default_factory=list)
    colorway_ids: List[str] = field(default_factory=list)
    tech_pack_ids: List[str] = field(default_factory=list)

    def advance_status(self, new_status: str) -> None:
        valid_statuses = ["CONCEPT", "DEVELOPMENT", "FITTING", "REVIEW", "APPROVED", "PRODUCTION", "ARCHIVED"]
        if new_status in valid_statuses:
            self.status = new_status
            self.updated_at = time.time()
