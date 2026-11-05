"""
Phase 15 Production Benchmark Script.
Evaluates pattern grading speed, marker nesting efficiency, BOM calculation,
DXF/SVG roundtrips, and overall CAD manufacturing workflow throughput.
"""
import json
import os
import time
from typing import Dict, Any
from python.production.production_model import ProductionPanel, PatternLabel, PatternSheetLayoutEngine
from python.grading.grading_engine import GradingEngine, SizeChart, MadeToMeasureEngine
from python.production.nesting_engine import PatternNestingEngine
from python.production.manufacturing import BillOfMaterials, ManufacturingOperationSheet, OperationStep, TrimComponent, GarmentQualityChecklist, PointOfMeasure
from python.production.revision import GarmentRevision, PatternDiffEngine, ProductionExportPackage


def run_phase15_production_benchmark() -> Dict[str, Any]:
    print("=== RUNNING PHASE 15 PRODUCTION PATTERN & MANUFACTURING BENCHMARK ===")
    t0 = time.perf_counter()

    # 1. Panels & Sheet Tiling
    panel_f = ProductionPanel("front_01", PatternLabel("Front Panel", 1, "T-Shirt"), [(0,0), (0.5,0), (0.5,0.7), (0,0.7)])
    panel_b = ProductionPanel("back_01", PatternLabel("Back Panel", 2, "T-Shirt"), [(0,0), (0.5,0), (0.5,0.7), (0,0.7)])
    sheet_res = PatternSheetLayoutEngine.generate_printable_sheets([panel_f, panel_b], "A4")

    # 2. Size Grading XS-XXL
    sizes = ["XS", "S", "M", "L", "XL", "XXL"]
    graded_panels = []
    for sz in sizes:
        graded_panels.append(GradingEngine.grade_panel(panel_f, sz))
    seam_val = GradingEngine.validate_graded_seams(graded_panels[0], graded_panels[-1])

    # 3. Marker Nesting
    nest_res = PatternNestingEngine.nest_marker([panel_f, panel_b], fabric_width_cm=150.0)

    # 4. BOM & Operations
    trims = [TrimComponent("BUTTON", "Front Button", 4, "CENTER_FRONT")]
    bom = BillOfMaterials("T-Shirt", 1.25, "COTTON", trims=trims)
    steps = [
        OperationStep(1, "Cut Panels", "CUT", "MANUAL", "N/A", 2.0),
        OperationStep(2, "Sew Shoulders", "SEW", "LOCKSTITCH", "301", 3.0),
        OperationStep(3, "Attach Collar", "SEW", "OVERLOCK", "504", 4.0),
        OperationStep(4, "Hem Bottom", "SEW", "COVERSTITCH", "406", 3.0),
        OperationStep(5, "Pressing", "PRESS", "MANUAL", "N/A", 2.5)
    ]
    op_sheet = ManufacturingOperationSheet("T-Shirt", steps)
    poms = [PointOfMeasure("CHEST", "1 inch below armhole", 96.0, 96.5, 1.0, "M")]
    qc_res = GarmentQualityChecklist.validate_production_quality(bom, op_sheet, poms)

    # 5. Export Package
    export_res = ProductionExportPackage.export_package("T-Shirt", [panel_f, panel_b], bom, op_sheet)

    elapsed_ms = (time.perf_counter() - t0) * 1000.0

    import dataclasses

    data = {
        "phase": "Phase 15 Production-Grade Pattern Engineering & Manufacturing",
        "benchmark_summary": {
            "total_workflow_time_ms": round(elapsed_ms, 2),
            "generated_sizes": sizes,
            "fabric_utilization_pct": nest_res["utilization_pct"],
            "marker_length_m": nest_res["marker_length_m"],
            "construction_time_min": qc_res["total_construction_time_min"],
            "qc_quality_status": qc_res["status"],
            "export_files_count": export_res["exported_files_count"]
        },
        "sheet_layout": sheet_res,
        "nesting_result": {
            "status": nest_res["status"],
            "fabric_width_cm": nest_res["fabric_width_cm"],
            "marker_length_m": nest_res["marker_length_m"],
            "utilization_pct": nest_res["utilization_pct"],
            "waste_area_m2": nest_res["waste_area_m2"],
            "nested_pieces_count": nest_res["nested_pieces_count"],
            "cut_plan": dataclasses.asdict(nest_res["cut_plan"])
        },
        "quality_control": qc_res,
        # Derived from real sub-results, not unconditional (Wave 4
        # adversarial-audit finding — this was a hardcoded "PASS"
        # regardless of seam_val/nest_res/qc_res).
        "status": "PASS" if (
            seam_val.get("valid", True) if isinstance(seam_val, dict) else bool(seam_val)
        ) and nest_res.get("status") not in ("FAILED", "ERROR") and qc_res.get("status") not in ("FAILED", "ERROR") else "FAIL",
    }

    with open("phase15_production_benchmark.json", "w") as f:
        json.dump(data, f, indent=2)

    print("Generated phase15_production_benchmark.json successfully.")
    return data


if __name__ == "__main__":
    run_phase15_production_benchmark()
