"""
Manufacturing BOM, Trims, Operation Sheets, and Quality Control.
Aggregates materials, trims, operation sequences, machine metadata,
and Point of Measure (POM) quality control specifications.
"""
from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Optional, Any


@dataclass
class TrimComponent:
    trim_type: str # BUTTON, ZIPPER, ELASTIC, DRAWSTRING, SNAP, HOOK_EYE
    name: str
    quantity: int
    placement: str # e.g., "CENTER_FRONT"
    specs: Dict[str, Any] = field(default_factory=dict)


@dataclass
class BillOfMaterials:
    garment_name: str
    fabric_consumption_m: float
    fabric_material: str = "COTTON"
    lining_consumption_m: float = 0.0
    interfacing_consumption_m: float = 0.2
    thread_meters: float = 120.0
    trims: List[TrimComponent] = field(default_factory=list)


@dataclass
class OperationStep:
    operation_id: int
    name: str
    stage: str # CUT, PREPARE, SEW, PRESS, ASSEMBLE, FINISH
    machine_type: str # LOCKSTITCH, OVERLOCK, COVERSTITCH, FLAT_FELLED, MANUAL
    seam_type: str # LOCKSTITCH_301, OVERLOCK_504, etc.
    estimated_time_min: float = 2.5


@dataclass
class ManufacturingOperationSheet:
    garment_name: str
    steps: List[OperationStep] = field(default_factory=list)

    def total_estimated_time_min(self) -> float:
        return sum(s.estimated_time_min for s in self.steps)


@dataclass
class PointOfMeasure:
    name: str # e.g. "CHEST_CIRCUMFERENCE"
    location: str # "1 inch below armhole"
    target_cm: float
    actual_cm: float
    tolerance_cm: float = 1.0
    size: str = "M"

    def is_within_tolerance(self) -> bool:
        return abs(self.actual_cm - self.target_cm) <= self.tolerance_cm


class GarmentQualityChecklist:
    @staticmethod
    def validate_production_quality(bom: BillOfMaterials,
                                     op_sheet: ManufacturingOperationSheet,
                                     poms: List[PointOfMeasure]) -> Dict[str, Any]:
        failed_poms = [p for p in poms if not p.is_within_tolerance()]
        return {
            "status": "PASS" if not failed_poms else "WARNING_POM_OUT_OF_TOLERANCE",
            "total_poms_evaluated": len(poms),
            "failed_poms_count": len(failed_poms),
            "bom_items_count": len(bom.trims) + 2,
            "operation_steps_count": len(op_sheet.steps),
            "total_construction_time_min": op_sheet.total_estimated_time_min()
        }
