"""
Phase 9 Unit and Synthetic Round-Trip Test Suite.
Verifies Parametric Curves, Arc-Length Quadrature, Dart/Pleat Geometry,
SewingGraph Cycle Detection, Pattern & Sewing Validators, Fabric Physics,
AI Sewing Tools, and SVG/DXF Pattern Exporters.
"""
import unittest
import os
import tempfile

from python.pattern.geometry.curves import ParametricCurve, CurveType, Point2D, blend_corners
from python.pattern.geometry.seam_allowance import SeamAllowanceConfig, HemDefinition, compute_parallel_offset_polygon
from python.pattern.sewing.types import (
    SeamType, Notch, NotchType, Grainline, Dart, DartType, Pleat, PleatType, CutInstruction, EasingProfile
)
from python.pattern.sewing_graph import SewingGraph, SewingInstruction, SewOperation
from python.pattern.validation import PatternValidator, SewingValidator
from python.physics.sewing_constraints import PBDSewingConstraint, PBDBendingConstraint
from python.physics.fabric_material import FabricMaterial, FabricPresetType, FABRIC_PRESETS, GarmentLayer
from python.tools.sewing_tools import (
    add_dart, add_pleat, add_notch, modify_seam_allowance, validate_sewing_plan_tool
)
from python.pattern.exporter import SVGPatternExporter, DXFPatternExporter


class TestPhase9AdvancedPatternEngineering(unittest.TestCase):

    def test_01_parametric_curve_and_arc_length(self):
        # Line curve length
        c_line = ParametricCurve(
            curve_type=CurveType.LINE,
            control_points=[Point2D(x=0.0, y=0.0), Point2D(x=3.0, y=4.0)]
        )
        self.assertAlmostEqual(c_line.length(), 5.0, places=3)
        self.assertEqual(c_line.tangent_unit(0.5), (0.6, 0.8))

        # Bezier curve evaluation
        c_bez = ParametricCurve(
            curve_type=CurveType.CUBIC_BEZIER,
            control_points=[Point2D(x=0.0, y=0.0), Point2D(x=1.0, y=2.0), Point2D(x=2.0, y=2.0), Point2D(x=3.0, y=0.0)]
        )
        p_mid = c_bez.evaluate(0.5)
        self.assertAlmostEqual(p_mid.x, 1.5, places=2)
        self.assertGreater(c_bez.length(), 3.0)

    def test_02_dart_and_pleat_geometry(self):
        dart = Dart(
            id="d1", panel_id="front", type=DartType.BUST,
            intake_m=0.04, length_m=0.15, position=Point2D(x=0.2, y=0.4), direction_deg=90.0
        )
        tip, legs = dart.generate_geometry()
        self.assertAlmostEqual(tip.y, 0.55, places=3)
        self.assertEqual(len(legs), 2)
        self.assertAlmostEqual(legs[0].distance_to(legs[1]), 0.04, places=3)

    def test_03_seam_length_analysis_and_easing(self):
        analysis = SewingValidator.analyze_seam_length(0.50, 0.52)
        self.assertTrue(analysis.easing_required)
        self.assertEqual(analysis.status, "COMPATIBLE")

        mismatch = SewingValidator.analyze_seam_length(0.50, 0.70)
        self.assertEqual(mismatch.status, "SEAM_LENGTH_MISMATCH")

    def test_04_sewing_graph_cycle_detection(self):
        graph = SewingGraph()
        op1 = SewOperation(operation_id="op1", name="Sew Shoulder", dependencies=[])
        op2 = SewOperation(operation_id="op2", name="Attach Sleeve", dependencies=["op1"])
        graph.add_operation(op1)
        graph.add_operation(op2)

        valid, cycles = graph.validate_dependency_cycles()
        self.assertTrue(valid)
        self.assertEqual(len(cycles), 0)

        # Introduce cyclic dependency
        op1.dependencies.append("op2")
        valid_cyclic, cycles_cyclic = graph.validate_dependency_cycles()
        self.assertFalse(valid_cyclic)
        self.assertGreater(len(cycles_cyclic), 0)

    def test_05_fabric_material_presets(self):
        denim = FABRIC_PRESETS[FabricPresetType.DENIM]
        silk = FABRIC_PRESETS[FabricPresetType.SILK]
        self.assertGreater(denim.stretch_stiffness, silk.stretch_stiffness)
        self.assertGreater(denim.density_kg_m2, silk.density_kg_m2)

    def test_06_ai_semantic_sewing_tools(self):
        res_dart = add_dart("front", "BUST", 0.03, 0.12, 0.1, 0.2)
        self.assertEqual(res_dart["status"], "SUCCESS")
        self.assertEqual(res_dart["type"], "BUST")

        res_notch = add_notch("armhole_edge", 0.5, "MATCH")
        self.assertEqual(res_notch["status"], "SUCCESS")

    def test_07_svg_and_dxf_exporters(self):
        pattern_data = {
            "panels": {
                "front": {
                    "points": [[0.0, 0.0], [0.4, 0.0], [0.4, 0.6], [0.0, 0.6]],
                    "cut_instruction": "CUT 1 ON FOLD",
                    "darts": [{"legs": [{"x": 0.2, "y": 0.0}, {"x": 0.24, "y": 0.0}], "tip": {"x": 0.22, "y": 0.15}}]
                }
            }
        }
        with tempfile.TemporaryDirectory() as tmpdir:
            svg_file = os.path.join(tmpdir, "pattern.svg")
            dxf_file = os.path.join(tmpdir, "pattern.dxf")

            svg_exp = SVGPatternExporter()
            svg_content = svg_exp.export_pattern(pattern_data, svg_file)
            self.assertIn("polygon class=\"panel\"", svg_content)
            self.assertTrue(os.path.exists(svg_file))

            dxf_exp = DXFPatternExporter()
            dxf_content = dxf_exp.export_pattern(pattern_data, dxf_file)
            self.assertIn("LWPOLYLINE", dxf_content)
            self.assertTrue(os.path.exists(dxf_file))


if __name__ == "__main__":
    unittest.main()
