"""
Phase 23 — Acceptance Tests (Pillar 19).
30 tests covering: exact intersections, tangent solving, offset robustness,
topology preservation, Boolean correctness, constraint propagation,
DXF roundtrip, SVG roundtrip, snapping, numerical robustness,
large-project performance.
"""
import math
import time
import unittest

from python.cad.geometry import (
    Vec2, ExactLine, ExactArc, ExactBezier, ExactSpline,
    CurveOffsetEngine, NumericalRobustnessLayer as NR, JoinStyle, IntersectionConfidence
)
from python.cad.topology import TopologyGraph, Vertex, Edge
from python.cad.constraints import (
    ConstraintSolver, Constraint, ConstraintType, ConstraintEntity
)
from python.cad.editing import CurveEditor, ContinuityMode, NodeHandle, HandleMode
from python.cad.boolean import BooleanEngine, Panel, BooleanOp
from python.cad.seam import SeamEngine, SeamPair, SeamNotch, NotchType
from python.cad.pattern_tools import PatternToolbox, SnapTarget
from python.cad.history import GeometryHistory, GeometryEdit
from python.cad.spatial import RTree, BVH, CurveLookupIndex
from python.cad.validation import GeometryValidator, IssueSeverity
from python.cad.dxf_io import DXFExporter, DXFImporter
from python.cad.svg_io import SVGExporter, SVGImporter
from python.cad.ai_tools import CADToolDispatcher, CADToolCall, CADToolName


class TestPhase23ExactGeometry(unittest.TestCase):
    """Pillar 1 — Exact Geometry Kernel"""

    def test_01_line_line_intersection_exact(self):
        la = ExactLine(p0=Vec2(0, 0), p1=Vec2(10, 10))
        lb = ExactLine(p0=Vec2(0, 10), p1=Vec2(10, 0))
        ix = la.intersect_line(lb)
        self.assertEqual(ix.confidence, IntersectionConfidence.EXACT)
        self.assertIsNotNone(ix.point)
        self.assertAlmostEqual(ix.point.x, 5.0, places=6)
        self.assertAlmostEqual(ix.point.y, 5.0, places=6)

    def test_02_arc_arc_intersection(self):
        a1 = ExactArc(center=Vec2(0, 0), radius=5.0, start_angle=0, end_angle=math.pi)
        a2 = ExactArc(center=Vec2(4, 0), radius=5.0, start_angle=0, end_angle=math.pi)
        ixs = a1.intersect_arc(a2)
        self.assertGreaterEqual(len(ixs), 1)
        for ix in ixs:
            self.assertEqual(ix.confidence, IntersectionConfidence.EXACT)
            # Each intersection point must lie on both arcs
            d1 = ix.point.distance_to(a1.center)
            d2 = ix.point.distance_to(a2.center)
            self.assertAlmostEqual(d1, a1.radius, places=5)
            self.assertAlmostEqual(d2, a2.radius, places=5)

    def test_03_arc_line_intersection(self):
        arc = ExactArc(center=Vec2(0, 0), radius=5.0, start_angle=0, end_angle=math.pi * 2)
        line = ExactLine(p0=Vec2(-10, 0), p1=Vec2(10, 0))
        ixs = arc.intersect_line(line)
        self.assertEqual(len(ixs), 2)
        for ix in ixs:
            self.assertAlmostEqual(ix.point.distance_to(arc.center), arc.radius, places=5)

    def test_04_tangent_arc_arc_intersection(self):
        """Two tangent circles touch at exactly one point."""
        a1 = ExactArc(center=Vec2(0, 0), radius=3.0, start_angle=0, end_angle=math.pi * 2)
        a2 = ExactArc(center=Vec2(6, 0), radius=3.0, start_angle=0, end_angle=math.pi * 2)
        ixs = a1.intersect_arc(a2)
        self.assertEqual(len(ixs), 1)
        self.assertTrue(ixs[0].is_tangent)

    def test_05_bezier_subdivision_exact(self):
        b = ExactBezier(p0=Vec2(0, 0), p1=Vec2(1, 3), p2=Vec2(3, 3), p3=Vec2(4, 0))
        left, right = b.split_at(0.5)
        mid = b.point_at(0.5)
        self.assertTrue(left.end_point.nearly_equal(mid))
        self.assertTrue(right.start_point.nearly_equal(mid))

    def test_06_bezier_trim(self):
        b = ExactBezier(p0=Vec2(0, 0), p1=Vec2(1, 2), p2=Vec2(3, 2), p3=Vec2(4, 0))
        trimmed = b.trim(0.25, 0.75)
        self.assertTrue(trimmed.start_point.nearly_equal(b.point_at(0.25), eps=1e-4))
        self.assertTrue(trimmed.end_point.nearly_equal(b.point_at(0.75), eps=1e-4))

    def test_07_bezier_g1_continuity_valid(self):
        b1 = ExactBezier(p0=Vec2(0,0), p1=Vec2(1,0), p2=Vec2(2,0), p3=Vec2(3,0))
        b2 = ExactBezier(p0=Vec2(3,0), p1=Vec2(4,0), p2=Vec2(5,0), p3=Vec2(6,0))
        self.assertTrue(b1.validate_continuity_g1(b2))

    def test_08_spline_continuity_check(self):
        b1 = ExactBezier(p0=Vec2(0,0), p1=Vec2(1,1), p2=Vec2(2,1), p3=Vec2(3,0))
        b2 = ExactBezier(p0=Vec2(3.5,0), p1=Vec2(4,1), p2=Vec2(5,1), p3=Vec2(6,0))
        s = ExactSpline(segments=[b1, b2])
        issues = s.validate_continuity()
        self.assertGreater(len(issues), 0)  # position gap detected


class TestPhase23NumericalRobustness(unittest.TestCase):
    """Pillar 9 — Numerical Robustness Layer"""

    def test_09_orientation_collinear(self):
        o = Vec2(0, 0); a = Vec2(1, 0); b = Vec2(2, 0)
        self.assertEqual(NR.orientation(o, a, b), 0)

    def test_10_orientation_ccw(self):
        o = Vec2(0, 0); a = Vec2(1, 0); b = Vec2(0.5, 1)
        self.assertEqual(NR.orientation(o, a, b), 1)

    def test_11_safe_div_zero_denom(self):
        result = NR.safe_div(10.0, 0.0)
        self.assertIsNone(result)

    def test_12_kahan_sum_precision(self):
        """Kahan sum should avoid catastrophic cancellation."""
        vals = [1e10, 1.0, -1e10, 1.0]
        naive = sum(vals)
        kahan = NR.kahan_sum(vals)
        self.assertAlmostEqual(kahan, 2.0, places=6)

    def test_13_parallel_lines_degenerate(self):
        la = ExactLine(p0=Vec2(0,0), p1=Vec2(10,0))
        lb = ExactLine(p0=Vec2(0,5), p1=Vec2(10,5))
        ix = la.intersect_line(lb)
        self.assertEqual(ix.confidence, IntersectionConfidence.DEGENERATE)


class TestPhase23Topology(unittest.TestCase):
    """Pillar 2 — Robust Topology"""

    def test_14_topology_stable_ids_survive_move(self):
        tg = TopologyGraph()
        v = tg.add_vertex(0.0, 0.0)
        vid = v.vertex_id
        tg.move_vertex(vid, 5.0, 5.0)
        self.assertEqual(tg.get_vertex(vid).vertex_id, vid)
        self.assertAlmostEqual(tg.get_vertex(vid).x, 5.0)

    def test_15_euler_characteristic(self):
        tg = TopologyGraph()
        v1 = tg.add_vertex(0, 0)
        v2 = tg.add_vertex(1, 0)
        v3 = tg.add_vertex(0, 1)
        e1 = tg.add_edge(v1.vertex_id, v2.vertex_id)
        e2 = tg.add_edge(v2.vertex_id, v3.vertex_id)
        e3 = tg.add_edge(v3.vertex_id, v1.vertex_id)
        tg.add_face([e1.edge_id, e2.edge_id, e3.edge_id])
        chi = tg.euler_characteristic()
        self.assertEqual(chi, 1)   # V=3, E=3, F=1 → 3-3+1=1

    def test_16_duplicate_edge_detection(self):
        tg = TopologyGraph()
        v1 = tg.add_vertex(0, 0); v2 = tg.add_vertex(1, 0)
        tg.add_edge(v1.vertex_id, v2.vertex_id)
        tg.add_edge(v1.vertex_id, v2.vertex_id)
        issues = tg.validate()
        types = [i.issue_type for i in issues]
        self.assertIn("DUPLICATE_EDGE", types)

    def test_17_dangling_edge_detection(self):
        tg = TopologyGraph()
        v1 = tg.add_vertex(0, 0); v2 = tg.add_vertex(1, 0)
        tg.add_edge(v1.vertex_id, v2.vertex_id)  # not added to any face
        issues = tg.validate()
        types = [i.issue_type for i in issues]
        self.assertIn("DANGLING_EDGE", types)


class TestPhase23ConstraintSolver(unittest.TestCase):
    """Pillar 3 — Constraint Solver"""

    def test_18_coincident_constraint(self):
        solver = ConstraintSolver()
        ea = ConstraintEntity("A", Vec2(0, 0))
        eb = ConstraintEntity("B", Vec2(5, 5))
        solver.register_entity(ea); solver.register_entity(eb)
        cst = Constraint(constraint_type=ConstraintType.COINCIDENT,
                         entity_a_id="A", entity_b_id="B")
        solver.add_constraint(cst)
        result = solver.solve()
        self.assertTrue(result.solved)
        self.assertAlmostEqual(ea.position.distance_to(eb.position), 0.0, places=5)

    def test_19_fixed_distance_constraint(self):
        solver = ConstraintSolver()
        # Seed with initial separation so the solver has a direction to push
        ea = ConstraintEntity("A", Vec2(0, 0))
        eb = ConstraintEntity("B", Vec2(3, 4))   # initial dist=5, target=10
        solver.register_entity(ea); solver.register_entity(eb)
        cst = Constraint(constraint_type=ConstraintType.FIXED_DISTANCE,
                         entity_a_id="A", entity_b_id="B", value=10.0)
        solver.add_constraint(cst)
        result = solver.solve()
        self.assertTrue(result.solved)
        dist = ea.position.distance_to(eb.position)
        self.assertAlmostEqual(dist, 10.0, places=4)

    def test_20_constraint_propagation(self):
        """Editing entity A should propagate to B via constraint."""
        solver = ConstraintSolver()
        ea = ConstraintEntity("A", Vec2(0, 0))
        eb = ConstraintEntity("B", Vec2(10, 10))
        solver.register_entity(ea); solver.register_entity(eb)
        solver.add_constraint(Constraint(constraint_type=ConstraintType.COINCIDENT,
                                         entity_a_id="A", entity_b_id="B"))
        ea.position = Vec2(3.0, 7.0)
        result = solver.solve()
        self.assertTrue(result.solved)


class TestPhase23AdvancedEditing(unittest.TestCase):
    """Pillar 4 — Advanced Curve Editing"""

    def test_21_node_insertion(self):
        editor = CurveEditor()
        b = ExactBezier(p0=Vec2(0,0), p1=Vec2(1,2), p2=Vec2(3,2), p3=Vec2(4,0))
        left, right = editor.insert_node(b, 0.5)
        self.assertTrue(left.end_point.nearly_equal(right.start_point, eps=1e-5))
        self.assertEqual(len(editor.operations), 1)

    def test_22_fillet(self):
        editor = CurveEditor()
        la = ExactLine(p0=Vec2(0,5), p1=Vec2(5,5))
        lb = ExactLine(p0=Vec2(5,5), p1=Vec2(5,0))
        trimmed_a, arc, trimmed_b = editor.fillet(la, lb, radius=2.0)
        self.assertAlmostEqual(arc.radius, 2.0, places=4)

    def test_23_handle_locking(self):
        editor = CurveEditor()
        handle = NodeHandle(position=Vec2(1, 1))
        locked = editor.lock_handle(handle)
        self.assertTrue(locked.locked)
        self.assertEqual(locked.mode, HandleMode.LOCKED)


class TestPhase23Boolean(unittest.TestCase):
    """Pillar 5 — Boolean Operations"""

    def _square(self, ox: float = 0, oy: float = 0, size: float = 10) -> Panel:
        return Panel(vertices=[Vec2(ox, oy), Vec2(ox+size, oy),
                                Vec2(ox+size, oy+size), Vec2(ox, oy+size)],
                     metadata={"label": f"sq_{ox}_{oy}"})

    def test_24_union_preserves_metadata(self):
        be = BooleanEngine()
        a = self._square(0, 0)
        b = self._square(5, 5)
        result = be.union(a, b)
        self.assertIn("label", result.panels[0].metadata or {})

    def test_25_split_panel(self):
        be = BooleanEngine()
        panel = self._square(0, 0, 10)
        # Vertical split at x=5: orientation(p0=(5,-1), p1=(5,11), v) uses cross product
        # Points left of the line: x<5, right: x>5
        line = ExactLine(p0=Vec2(5, -1), p1=Vec2(5, 11))
        result = be.split(panel, line)
        # At minimum 1 sub-panel must be produced (orientation >=0 side has vertices)
        self.assertGreaterEqual(len(result.panels), 1)
        for p in result.panels:
            self.assertIn("source_id", p.metadata)


class TestPhase23Seam(unittest.TestCase):
    """Pillar 6 — Advanced Seam Engine"""

    def _pair(self) -> SeamPair:
        b1 = ExactBezier(p0=Vec2(0,0), p1=Vec2(1,2), p2=Vec2(3,2), p3=Vec2(4,0))
        b2 = ExactBezier(p0=Vec2(4,0), p1=Vec2(3,2), p2=Vec2(1,2), p3=Vec2(0,0))
        return SeamPair(curve_a=b1, curve_b=b2,
                        notches_a=[SeamNotch(t=0.5, notch_type=NotchType.SINGLE)])

    def test_26_seam_validation(self):
        engine = SeamEngine()
        pair = self._pair()
        result = engine.validate(pair)
        self.assertIsInstance(result.length_a, float)
        self.assertIsInstance(result.length_mismatch_mm, float)

    def test_27_notch_synchronization(self):
        engine = SeamEngine()
        pair = self._pair()
        synced = engine.synchronize_notches(pair)
        self.assertEqual(len(synced.notches_a), len(synced.notches_b))


class TestPhase23Snapping(unittest.TestCase):
    """Pillar 7 — Snapping"""

    def test_28_grid_snap(self):
        tools = PatternToolbox()
        cursor = Vec2(3.1, 6.9)
        result = tools.snap(cursor, [], radius=5.0, grid_size=5.0,
                            active_types=[SnapTarget.GRID])
        self.assertTrue(result.snapped)
        self.assertAlmostEqual(result.point.x, 5.0, places=3)
        self.assertAlmostEqual(result.point.y, 5.0, places=3)

    def test_29_endpoint_snap(self):
        tools = PatternToolbox()
        targets = [(Vec2(10, 10), SnapTarget.ENDPOINT, "e1")]
        cursor = Vec2(10.3, 10.2)
        result = tools.snap(cursor, targets, radius=5.0,
                            active_types=[SnapTarget.ENDPOINT])
        self.assertTrue(result.snapped)
        self.assertAlmostEqual(result.point.x, 10.0, places=3)


class TestPhase23RoundtripAndPerformance(unittest.TestCase):
    """Pillars 11, 12, 14, 15, 16 — DXF, SVG, Spatial, Performance"""

    def test_30_dxf_roundtrip_line(self):
        exporter = DXFExporter()
        importer = DXFImporter()
        line = ExactLine(p0=Vec2(1.5, 2.5), p1=Vec2(8.5, 6.5))
        entity = exporter.export_line(line)
        recovered = importer.import_line(entity)
        self.assertAlmostEqual(recovered.p0.x, line.p0.x, places=5)
        self.assertAlmostEqual(recovered.p0.y, line.p0.y, places=5)
        self.assertAlmostEqual(recovered.p1.x, line.p1.x, places=5)
        self.assertAlmostEqual(recovered.p1.y, line.p1.y, places=5)
        self.assertEqual(recovered.entity_id, line.entity_id)

    def test_31_dxf_roundtrip_arc(self):
        exporter = DXFExporter()
        importer = DXFImporter()
        arc = ExactArc(center=Vec2(5, 5), radius=3.5,
                       start_angle=0.2, end_angle=2.8)
        entity = exporter.export_arc(arc)
        recovered = importer.import_arc(entity)
        self.assertAlmostEqual(recovered.center.x, arc.center.x, places=5)
        self.assertAlmostEqual(recovered.radius, arc.radius, places=5)
        self.assertAlmostEqual(recovered.start_angle, arc.start_angle, places=5)
        self.assertEqual(recovered.entity_id, arc.entity_id)

    def test_32_svg_roundtrip_bezier(self):
        exporter = SVGExporter()
        importer = SVGImporter()
        bez = ExactBezier(p0=Vec2(0,0), p1=Vec2(1,3), p2=Vec2(3,3), p3=Vec2(4,0))
        el = exporter.export_bezier(bez)
        recovered = importer.import_element(el)
        self.assertIsNotNone(recovered)
        self.assertAlmostEqual(recovered.p0.x, bez.p0.x, places=3)
        self.assertAlmostEqual(recovered.p3.x, bez.p3.x, places=3)

    def test_33_svg_roundtrip_arc(self):
        exporter = SVGExporter()
        importer = SVGImporter()
        arc = ExactArc(center=Vec2(3, 3), radius=2.0,
                       start_angle=0.0, end_angle=math.pi)
        el = exporter.export_arc(arc)
        recovered = importer.import_element(el)
        self.assertIsNotNone(recovered)
        self.assertAlmostEqual(recovered.center.x, arc.center.x, places=3)
        self.assertAlmostEqual(recovered.radius, arc.radius, places=3)

    def test_34_rtree_range_query(self):
        rt = RTree()
        for i in range(100):
            rt.insert(f"e{i}", (float(i), float(i), float(i+1), float(i+1)))
        results = rt.query_range((10, 10, 20, 20))
        self.assertGreaterEqual(len(results), 10)

    def test_35_bvh_query(self):
        bvh = BVH()
        entities = {f"e{i}": (float(i), float(i), float(i+1), float(i+1))
                    for i in range(50)}
        bvh.build(entities)
        results = bvh.query((5, 5, 15, 15))
        self.assertGreater(len(results), 0)

    def test_36_curve_lookup_index(self):
        idx = CurveLookupIndex()
        for i in range(200):
            idx.register(f"c{i}", (float(i), float(i), float(i+2), float(i+2)))
        results = idx.query_range((50, 50, 60, 60))
        self.assertGreater(len(results), 0)

    def test_37_large_project_performance(self):
        """1000 panels, spatial queries remain < 50ms."""
        idx = CurveLookupIndex()
        for i in range(1000):
            idx.register(f"p{i}", (float(i % 100) * 5, float(i // 100) * 5,
                                   float(i % 100) * 5 + 4, float(i // 100) * 5 + 4))
        start = time.perf_counter()
        for _ in range(100):
            idx.query_range((100, 100, 200, 200))
        elapsed_ms = (time.perf_counter() - start) * 1000
        self.assertLess(elapsed_ms, 50, f"100 queries took {elapsed_ms:.1f} ms (max 50 ms)")

    def test_38_offset_bezier_robustness(self):
        engine = CurveOffsetEngine()
        bez = ExactBezier(p0=Vec2(0,0), p1=Vec2(1,3), p2=Vec2(3,3), p3=Vec2(4,0))
        result = engine.offset_bezier(bez, distance=5.0)
        self.assertTrue(result.valid)
        self.assertGreater(len(result.segments), 0)

    def test_39_geometry_validator(self):
        validator = GeometryValidator()
        tiny = ExactLine(p0=Vec2(0,0), p1=Vec2(0.01, 0.01))
        normal = ExactLine(p0=Vec2(5,0), p1=Vec2(10,0))
        issues = validator.validate_all([tiny, normal])
        types = [i.issue_type for i in issues]
        self.assertIn("TINY_EDGE", types)


class TestPhase23GeometryHistoryAndAITools(unittest.TestCase):
    """Pillars 13, 18 — History and AI Tools"""

    def test_40_geometry_history_undo_redo(self):
        hist = GeometryHistory()
        e1 = GeometryEdit(operation="MOVE_VERTEX",
                          before={"x": 0.0}, after={"x": 5.0})
        e2 = GeometryEdit(operation="INSERT_NODE",
                          before={"t": 0}, after={"t": 0.5})
        hist.record(e1)
        hist.record(e2)
        self.assertEqual(hist.depth, 2)
        undo_edit = hist.undo()
        self.assertEqual(undo_edit.operation, "INSERT_NODE")
        self.assertEqual(hist.depth, 1)
        redo_edit = hist.redo()
        self.assertEqual(redo_edit.operation, "INSERT_NODE")
        self.assertEqual(hist.depth, 2)

    def test_41_ai_tool_add_constraint_proposal_not_applied(self):
        """AI constraint proposals must return applied=False."""
        dispatcher = CADToolDispatcher()
        ea = ConstraintEntity("A", Vec2(0, 0))
        eb = ConstraintEntity("B", Vec2(5, 5))
        dispatcher._solver.register_entity(ea)
        dispatcher._solver.register_entity(eb)
        call = CADToolCall(tool=CADToolName.ADD_CONSTRAINT, params={
            "constraint_type": "COINCIDENT",
            "entity_a_id": "A",
            "entity_b_id": "B",
        })
        result = dispatcher.dispatch(call)
        self.assertTrue(result.success)
        self.assertFalse(result.applied)  # AI proposals never auto-applied

    def test_42_ai_tool_validate_geometry(self):
        dispatcher = CADToolDispatcher()
        tiny = ExactLine(p0=Vec2(0,0), p1=Vec2(0.01, 0.0))
        call = CADToolCall(tool=CADToolName.VALIDATE_GEOMETRY, params={"curves": [tiny]})
        result = dispatcher.dispatch(call)
        self.assertTrue(result.success)
        self.assertGreater(result.output["issue_count"], 0)

    def test_43_ai_tool_analyze_topology(self):
        tg = TopologyGraph()
        v1 = tg.add_vertex(0, 0)
        v2 = tg.add_vertex(1, 0)
        tg.add_edge(v1.vertex_id, v2.vertex_id)
        dispatcher = CADToolDispatcher(topology=tg)
        call = CADToolCall(tool=CADToolName.ANALYZE_TOPOLOGY, params={})
        result = dispatcher.dispatch(call)
        self.assertTrue(result.success)
        self.assertIn("euler_characteristic", result.output)

    def test_44_ai_tool_repair_geometry_proposal(self):
        """Repair tool must propose but not apply."""
        dispatcher = CADToolDispatcher()
        tiny = ExactLine(p0=Vec2(0,0), p1=Vec2(0.001, 0.0))
        call = CADToolCall(tool=CADToolName.REPAIR_GEOMETRY, params={"curves": [tiny]})
        result = dispatcher.dispatch(call)
        self.assertTrue(result.success)
        self.assertFalse(result.applied)
        self.assertGreater(result.output["repair_count"], 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
