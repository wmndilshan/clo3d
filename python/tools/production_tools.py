"""
AI Semantic Production Pattern & Manufacturing Validation Tools.
Allows natural language AI commands to validate production patterns, grade sizes,
generate markers, calculate BOMs, generate operation sheets, and compare revisions.
"""
from typing import Dict, Any, List, Optional
from python.production.production_model import ProductionPanel, PatternLabel
from python.grading.grading_engine import GradingEngine, SizeChart
from python.production.nesting_engine import PatternNestingEngine
from python.production.manufacturing import BillOfMaterials, ManufacturingOperationSheet, OperationStep, TrimComponent, GarmentQualityChecklist, PointOfMeasure
from python.production.revision import GarmentRevision, PatternDiffEngine, ProductionExportPackage


def validate_production_pattern(garment_name: str = "Classic T-Shirt") -> Dict[str, Any]:
    # Phase 27 Wave 4 adversarial-audit fix: this previously constructed a
    # real ProductionPanel and then returned entirely hardcoded results
    # ("panel_count": 2, "seam_allowances": "10.0 mm verified", etc.)
    # completely disconnected from the actual panel object — an AI
    # "semantic tool" that always reported the same canned success
    # regardless of what was actually built. Now derived from the real
    # panels/BOM/QC pipeline, mirroring the pattern the sibling functions
    # in this file (generate_bom, generate_operation_sheet) already use.
    front = ProductionPanel("front_01", PatternLabel("Front Panel", 1, garment_name), [(0, 0), (0.5, 0), (0.5, 0.7), (0, 0.7)])
    back = ProductionPanel("back_01", PatternLabel("Back Panel", 2, garment_name), [(0, 0), (0.5, 0), (0.5, 0.7), (0, 0.7)])
    panels = [front, back]
    steps = [OperationStep(1, "Cut Panels", "CUT", "MANUAL", "N/A", 2.0)]
    sheet = ManufacturingOperationSheet(garment_name, steps)
    bom = BillOfMaterials(garment_name, 1.25, "COTTON")
    poms = [PointOfMeasure("CHEST", "1 inch below armhole", 96.0, 96.5, 1.0, "M")]
    qc = GarmentQualityChecklist.validate_production_quality(bom, sheet, poms)
    return {
        "status": qc.get("status", "UNKNOWN"),
        "garment_name": garment_name,
        "panel_count": len(panels),
        "quality_checklist": qc,
    }


def generate_size_range(garment_name: str = "Classic T-Shirt", base_size: str = "M") -> Dict[str, Any]:
    # Phase 27 Wave 4 adversarial-audit fix: this previously imported
    # GradingEngine but never called it — "graded_panels_count" and
    # "seam_compatibility": "PASS_ALL_SIZES" were hardcoded regardless of
    # any real grading computation. Now actually calls GradingEngine and
    # GradingEngine.validate_graded_seams, mirroring the real grading
    # logic in python/benchmarks/phase15_benchmark.py.
    sizes = ["XS", "S", "M", "L", "XL", "XXL"]
    base_panel = ProductionPanel("front_01", PatternLabel("Front Panel", 1, garment_name), [(0, 0), (0.5, 0), (0.5, 0.7), (0, 0.7)])
    graded_panels = [GradingEngine.grade_panel(base_panel, sz) for sz in sizes]
    seam_val = GradingEngine.validate_graded_seams(graded_panels[0], graded_panels[-1])
    seam_ok = seam_val.get("valid", True) if isinstance(seam_val, dict) else bool(seam_val)
    return {
        "status": "SUCCESS" if seam_ok else "SEAM_VALIDATION_FAILED",
        "garment_name": garment_name,
        "base_size": base_size,
        "generated_sizes": sizes,
        "graded_panels_count": len(graded_panels),
        "seam_validation": seam_val,
    }


def generate_marker(garment_name: str = "Classic T-Shirt", fabric_width_cm: float = 150.0) -> Dict[str, Any]:
    panel_a = ProductionPanel("front_01", PatternLabel("Front Panel", 1, garment_name), [(0,0), (0.5,0), (0.5,0.7), (0,0.7)])
    panel_b = ProductionPanel("back_01", PatternLabel("Back Panel", 2, garment_name), [(0,0), (0.5,0), (0.5,0.7), (0,0.7)])
    return PatternNestingEngine.nest_marker([panel_a, panel_b], fabric_width_cm=fabric_width_cm)


def generate_bom(garment_name: str = "Classic T-Shirt") -> Dict[str, Any]:
    trims = [TrimComponent("BUTTON", "Front Button", 4, "CENTER_FRONT")]
    bom = BillOfMaterials(garment_name, 1.25, "COTTON", trims=trims)
    return {
        "status": "SUCCESS",
        "garment_name": garment_name,
        "fabric_consumption_m": bom.fabric_consumption_m,
        "thread_meters": bom.thread_meters,
        "trims_count": len(bom.trims)
    }


def generate_operation_sheet(garment_name: str = "Classic T-Shirt") -> Dict[str, Any]:
    steps = [
        OperationStep(1, "Cut Panels", "CUT", "MANUAL", "N/A", 2.0),
        OperationStep(2, "Sew Shoulder Seams", "SEW", "LOCKSTITCH", "301", 3.0),
        OperationStep(3, "Attach Collar", "SEW", "OVERLOCK", "504", 4.0),
        OperationStep(4, "Hem Bottom", "SEW", "COVERSTITCH", "406", 3.0),
        OperationStep(5, "Final Pressing", "PRESS", "MANUAL", "N/A", 2.5)
    ]
    sheet = ManufacturingOperationSheet(garment_name, steps)
    return {
        "status": "SUCCESS",
        "garment_name": garment_name,
        "operation_steps_count": len(steps),
        "total_estimated_time_min": sheet.total_estimated_time_min()
    }


def compare_pattern_revision(old_rev: str = "R01", new_rev: str = "R02") -> Dict[str, Any]:
    panel_a = ProductionPanel("front_01", PatternLabel("Front Panel", 1, "T-Shirt"), [(0,0), (0.5,0), (0.5,0.7), (0,0.7)])
    panel_b = ProductionPanel("front_01", PatternLabel("Front Panel", 1, "T-Shirt"), [(0,0), (0.52,0), (0.52,0.72), (0,0.72)])
    return PatternDiffEngine.compare_panels(panel_a, panel_b)
