"""
Golden geometric tests for the Greiner-Hormann boolean engine
(python/cad/boolean.py), replacing the convex-hull/fabricated-triangle
approximation flagged CRITICAL in audit/05_cad_audit.md F2.

Expected areas below are computed independently by elementary rectangle
decomposition (pen-and-paper geometry), NOT derived from running the
BooleanEngine itself — only the mathematically standard shoelace formula
(Panel.area(), a well-known textbook formula unrelated to Greiner-Hormann
clipping) is used to measure the *actual* result polygon's area for
comparison against the hand-computed expected value.
"""
import unittest

from python.cad.geometry import Vec2
from python.cad.boolean import BooleanEngine, Panel, UnsupportedGeometryError


def rect(x0, y0, x1, y1) -> Panel:
    return Panel(vertices=[Vec2(x0, y0), Vec2(x1, y0), Vec2(x1, y1), Vec2(x0, y1)])


class TestBooleanOverlappingSquares(unittest.TestCase):
    """
    A = unit square [0,1]x[0,1] (area 1.0)
    B = unit square [0.5,1.5]x[0,1] (area 1.0)
    Overlap region = [0.5,1]x[0,1] -> area 0.5 (hand-computed).
    """

    def setUp(self):
        self.engine = BooleanEngine()
        self.a = rect(0, 0, 1, 1)
        self.b = rect(0.5, 0, 1.5, 1)

    def test_01_intersection_area_matches_hand_computed_overlap(self):
        result = self.engine.intersect(self.a, self.b)
        self.assertEqual(len(result.panels), 1)
        self.assertAlmostEqual(abs(result.panels[0].area()), 0.5, places=6)

    def test_02_union_area_matches_inclusion_exclusion(self):
        # |A ∪ B| = |A| + |B| - |A ∩ B| = 1 + 1 - 0.5 = 1.5
        result = self.engine.union(self.a, self.b)
        self.assertEqual(len(result.panels), 1)
        self.assertAlmostEqual(abs(result.panels[0].area()), 1.5, places=6)

    def test_03_subtract_area_matches_hand_computed_remainder(self):
        # A - B = left half of A, x in [0, 0.5] -> area 0.5
        result = self.engine.subtract(self.a, self.b)
        self.assertEqual(len(result.panels), 1)
        self.assertAlmostEqual(abs(result.panels[0].area()), 0.5, places=6)

    def test_04_intersection_is_not_a_convex_hull_of_all_8_vertices(self):
        # The old implementation's convex hull of A∪B's 8 vertices would
        # have area 1.5 (same as the true union), never the true
        # intersection area of 0.5 — the area assertion in test_01 is the
        # real regression guard against that bug. This test additionally
        # checks the intersection result is a small polygon (not a hull
        # spanning both original squares' full extent).
        result = self.engine.intersect(self.a, self.b)
        x0, y0, x1, y1 = result.panels[0].bbox()
        self.assertAlmostEqual(x0, 0.5, places=3)
        self.assertAlmostEqual(x1, 1.0, places=3)


class TestBooleanConcaveLShape(unittest.TestCase):
    """
    R1 = [0,2]x[0,1] (area 2.0), R2 = [0,1]x[0,2] (area 2.0).
    Overlap = [0,1]x[0,1] -> area 1.0 (hand-computed).
    Union(R1, R2) is an L-shape; expected area = 2+2-1 = 3.0.
    Subtract(R1, R2) removes the [0,1]x[0,1] corner from R1;
    expected area = 2 - 1 = 1.0 (an L-shaped/concave result).
    """

    def setUp(self):
        self.engine = BooleanEngine()
        self.r1 = rect(0, 0, 2, 1)
        self.r2 = rect(0, 0, 1, 2)

    def test_01_union_produces_correct_concave_L_shape_area(self):
        result = self.engine.union(self.r1, self.r2)
        self.assertEqual(len(result.panels), 1)
        self.assertAlmostEqual(abs(result.panels[0].area()), 3.0, places=6)
        # A true L-shape union has 6 vertices, not the 4 a bounding
        # convex hull would produce.
        self.assertEqual(len(result.panels[0].vertices), 6)

    def test_02_subtract_produces_concave_remainder(self):
        result = self.engine.subtract(self.r1, self.r2)
        self.assertEqual(len(result.panels), 1)
        self.assertAlmostEqual(abs(result.panels[0].area()), 1.0, places=6)

    def test_03_intersect_matches_hand_computed_overlap(self):
        result = self.engine.intersect(self.r1, self.r2)
        self.assertEqual(len(result.panels), 1)
        self.assertAlmostEqual(abs(result.panels[0].area()), 1.0, places=6)


class TestBooleanDegenerateCases(unittest.TestCase):
    def setUp(self):
        self.engine = BooleanEngine()

    def test_01_disjoint_squares_union_returns_both_unchanged(self):
        a = rect(0, 0, 1, 1)
        b = rect(10, 10, 11, 11)
        result = self.engine.union(a, b)
        self.assertEqual(len(result.panels), 2)

    def test_02_disjoint_squares_intersect_is_empty(self):
        a = rect(0, 0, 1, 1)
        b = rect(10, 10, 11, 11)
        result = self.engine.intersect(a, b)
        self.assertEqual(len(result.panels), 0)

    def test_03_fully_contained_intersect_equals_the_smaller_polygon_area(self):
        outer = rect(0, 0, 10, 10)
        inner = rect(2, 2, 4, 4)  # area 4
        result = self.engine.intersect(outer, inner)
        self.assertEqual(len(result.panels), 1)
        self.assertAlmostEqual(abs(result.panels[0].area()), 4.0, places=6)

    def test_04_fully_contained_union_equals_the_larger_polygon_area(self):
        outer = rect(0, 0, 10, 10)  # area 100
        inner = rect(2, 2, 4, 4)
        result = self.engine.union(outer, inner)
        self.assertEqual(len(result.panels), 1)
        self.assertAlmostEqual(abs(result.panels[0].area()), 100.0, places=6)

    def test_05_subtract_hole_producing_case_is_explicitly_rejected(self):
        """A - B where B is entirely inside A would require a polygon
        with a hole. This engine must fail closed, not silently return a
        wrong single-contour shape (Rule 2/6)."""
        outer = rect(0, 0, 10, 10)
        inner = rect(2, 2, 4, 4)
        with self.assertRaises(UnsupportedGeometryError):
            self.engine.subtract(outer, inner)

    def test_06_degenerate_input_under_3_vertices_rejected(self):
        a = Panel(vertices=[Vec2(0, 0), Vec2(1, 0)])
        b = rect(0, 0, 1, 1)
        from python.cad.boolean import clip_polygons
        with self.assertRaises(UnsupportedGeometryError):
            clip_polygons(a.vertices, b.vertices, "union")


class TestBooleanMetadataPreservation(unittest.TestCase):
    def test_01_union_preserves_and_merges_metadata(self):
        engine = BooleanEngine()
        a = rect(0, 0, 1, 1)
        a.metadata = {"garment_type": "SHIRT", "fabric": "WOVEN"}
        b = rect(0.5, 0, 1.5, 1)
        b.metadata = {"tier": "PRODUCTION"}
        result = engine.union(a, b)
        meta = result.panels[0].metadata
        self.assertEqual(meta["garment_type"], "SHIRT")
        self.assertEqual(meta["fabric"], "WOVEN")
        self.assertEqual(meta["tier"], "PRODUCTION")
        self.assertEqual(meta["boolean_op"], "UNION")


if __name__ == "__main__":
    unittest.main()
