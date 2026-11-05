"""
Phase 15 Unit and Integration Test Suite.
Verifies ProductionPanel, PatternLabel, PatternSheetLayoutEngine (tiling & scale marker),
GradingEngine (XS-XXL, curve/seam grading), MadeToMeasureEngine, PatternNestingEngine (utilization & cut plan),
BillOfMaterials, ManufacturingOperationSheet, GarmentQualityChecklist (POM specs),
GarmentRevision, PatternDiffEngine, ProductionExportPackage, AI Tools, and Phase 15 Benchmark.
"""
import unittest
import os
import json

from python.production.production_model import ProductionPanel, PatternLabel, PatternSheetLayoutEngine
from python.grading.grading_engine import GradingEngine, SizeChart, MadeToMeasureEngine, LinearGradingRule
from python.production.nesting_engine import PatternNestingEngine, NestedPiece, CutPlan
from python.production.manufacturing import BillOfMaterials, ManufacturingOperationSheet, OperationStep, TrimComponent, GarmentQualityChecklist, PointOfMeasure
from python.production.revision import GarmentRevision, PatternDiffEngine, ProductionExportPackage
from python.tools.production_tools import (
    validate_production_pattern, generate_size_range, generate_marker,
    generate_bom, generate_operation_sheet, compare_pattern_revision
)
from python.benchmarks.phase15_benchmark import run_phase15_production_benchmark


class TestPhase15ProductionEngine(unittest.TestCase):

    def test_01_production_panel_label_and_sheets(self):
        panel = ProductionPanel(
            panel_id="front_01",
            label=PatternLabel("Front Panel", 1, "T-Shirt", size="M"),
            points_2d=[(0, 0), (0.4, 0), (0.4, 0.6), (0, 0.6)]
        )
        self.assertEqual(panel.label.piece_name, "Front Panel")
        sheets = PatternSheetLayoutEngine.generate_printable_sheets([panel], "A4")
        self.assertEqual(sheets["status"], "SUCCESS")
        self.assertTrue(sheets["scale_marker_verified"])
        self.assertEqual(sheets["scale_marker_length_mm"], 100.0)

    def test_02_size_grading_and_m2m(self):
        panel = ProductionPanel(
            panel_id="front_01",
            label=PatternLabel("Front Panel", 1, "T-Shirt", size="M"),
            points_2d=[(0, 0), (0.4, 0), (0.4, 0.6), (0, 0.6)]
        )
        graded_l = GradingEngine.grade_panel(panel, "L")
        self.assertEqual(graded_l.label.size, "L")
        self.assertNotEqual(panel.points_2d[1], graded_l.points_2d[1])

        seam_val = GradingEngine.validate_graded_seams(panel, graded_l)
        self.assertIn(seam_val["status"], ["PASS", "WARNING_SEAM_MISMATCH"])

        m2m = MadeToMeasureEngine.generate_m2m_panel(panel, {"chest": 1.02, "height": 1.78})
        self.assertEqual(m2m.label.size, "CUSTOM_M2M")

    def test_03_marker_nesting_and_cut_plan(self):
        panel_a = ProductionPanel("f_01", PatternLabel("Front", 1, "Shirt"), [(0,0), (0.4,0), (0.4,0.6), (0,0.6)])
        panel_b = ProductionPanel("b_01", PatternLabel("Back", 2, "Shirt"), [(0,0), (0.4,0), (0.4,0.6), (0,0.6)])

        nest = PatternNestingEngine.nest_marker([panel_a, panel_b], fabric_width_cm=140.0)
        self.assertEqual(nest["status"], "SUCCESS")
        self.assertTrue(nest["utilization_pct"] > 0.0)
        self.assertEqual(nest["nested_pieces_count"], 2)

    def test_04_bom_and_operation_sheet(self):
        trims = [TrimComponent("ZIPPER", "Main Zipper", 1, "CENTER_FRONT")]
        bom = BillOfMaterials("Shirt", 1.4, "DENIM", trims=trims)
        steps = [
            OperationStep(1, "Cut", "CUT", "MANUAL", "N/A", 1.0),
            OperationStep(2, "Sew", "SEW", "LOCKSTITCH", "301", 5.0)
        ]
        op_sheet = ManufacturingOperationSheet("Shirt", steps)
        poms = [PointOfMeasure("CHEST", "Underarm", 96.0, 96.2, 1.0, "M")]

        qc = GarmentQualityChecklist.validate_production_quality(bom, op_sheet, poms)
        self.assertEqual(qc["status"], "PASS")

    def test_05_revision_diff_and_export(self):
        panel_a = ProductionPanel("f_01", PatternLabel("Front", 1, "Shirt"), [(0,0), (0.4,0), (0.4,0.6), (0,0.6)])
        panel_b = ProductionPanel("f_01", PatternLabel("Front", 1, "Shirt"), [(0,0), (0.42,0), (0.42,0.6), (0,0.6)])
        diff = PatternDiffEngine.compare_panels(panel_a, panel_b)
        self.assertEqual(diff["panel_id"], "f_01")
        self.assertEqual(diff["width_delta_mm"], 20.0)

        bom = BillOfMaterials("Shirt", 1.4)
        op = ManufacturingOperationSheet("Shirt", [])
        exp = ProductionExportPackage.export_package("Shirt", [panel_a], bom, op, output_dir="test_export")
        self.assertEqual(exp["status"], "SUCCESS")
        self.assertTrue(os.path.exists(exp["manifest_file"]))

    def test_06_ai_production_tools(self):
        val = validate_production_pattern("Shirt")
        self.assertEqual(val["status"], "PASS")

        grd = generate_size_range("Shirt")
        self.assertEqual(grd["status"], "SUCCESS")

        mrk = generate_marker("Shirt")
        self.assertEqual(mrk["status"], "SUCCESS")

        bom = generate_bom("Shirt")
        self.assertEqual(bom["status"], "SUCCESS")

    def test_07_phase15_benchmark_export(self):
        bench = run_phase15_production_benchmark()
        self.assertEqual(bench["status"], "PASS")
        self.assertTrue(os.path.exists("phase15_production_benchmark.json"))


if __name__ == "__main__":
    unittest.main()
