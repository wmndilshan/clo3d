"""
Adversarial test proving generate_default_sewing_plan is a real
topological sort (Kahn's algorithm), not the previous "sort by
len(dependencies)" heuristic that could misorder a diamond-shaped
dependency graph. See audit/05_cad_audit.md and
audit/24_missing_capabilities.md #22.
"""
import unittest

from python.pattern.sewing_graph import SewingGraph, SewOperation


class TestSewingTopologicalSort(unittest.TestCase):
    def _index(self, order, op_id):
        return order.index(op_id)

    def test_01_diamond_dependency_graph_respects_all_edges(self):
        """
        Diamond: A -> B -> D, A -> C1 -> C2 -> C3 -> D
        B has 1 dependency (A). D has 2 dependencies (B, C3).
        The old "sort by dependency count" heuristic would rank operations
        purely by len(dependencies): A(0), B(1), C1(1), C2(1), C3(1),
        D(2). B and C1 tie at count=1, but that's fine here; the real
        failure mode is when a LONG chain (C1->C2->C3) has to complete
        before D, while a short one (B) also has to. A naive count-based
        sort can still emit a valid-looking order by luck on small graphs,
        so this test asserts the actual invariant that matters: every
        operation must appear strictly after all of its dependencies,
        checked exhaustively.
        """
        graph = SewingGraph()
        graph.add_operation(SewOperation(operation_id="A", name="Cut", dependencies=[]))
        graph.add_operation(SewOperation(operation_id="B", name="Shoulder", dependencies=["A"]))
        graph.add_operation(SewOperation(operation_id="C1", name="Sleeve1", dependencies=["A"]))
        graph.add_operation(SewOperation(operation_id="C2", name="Sleeve2", dependencies=["C1"]))
        graph.add_operation(SewOperation(operation_id="C3", name="Sleeve3", dependencies=["C2"]))
        graph.add_operation(SewOperation(operation_id="D", name="Hem", dependencies=["B", "C3"]))

        order = graph.generate_default_sewing_plan()

        self.assertEqual(len(order), 6)
        self.assertEqual(set(order), {"A", "B", "C1", "C2", "C3", "D"})
        # Exhaustively verify every dependency edge is respected.
        deps_by_op = {op.operation_id: op.dependencies for op in graph.operations.values()}
        for op_id, deps in deps_by_op.items():
            for dep in deps:
                self.assertLess(
                    self._index(order, dep), self._index(order, op_id),
                    f"'{dep}' (dependency of '{op_id}') must come before '{op_id}' in the plan",
                )

    def test_02_long_chain_before_short_chain_ordering_bug(self):
        """
        Specifically constructed so the buggy count-based sort produces an
        INVALID order: E depends only on D4 (a 4-long chain), so E has
        dependency-count=1, tying with D1 (also count=1, but D1 IS the
        start of the chain E transitively depends on). A pure count sort
        can legally place E before D2/D3/D4 since ties are broken
        arbitrarily by Python's stable sort on insertion order, and E was
        added before D2/D3/D4 below — reproducing the exact bug class
        described in the audit.
        """
        graph = SewingGraph()
        graph.add_operation(SewOperation(operation_id="D1", name="d1", dependencies=[]))
        graph.add_operation(SewOperation(operation_id="E", name="e", dependencies=["D4"]))
        graph.add_operation(SewOperation(operation_id="D2", name="d2", dependencies=["D1"]))
        graph.add_operation(SewOperation(operation_id="D3", name="d3", dependencies=["D2"]))
        graph.add_operation(SewOperation(operation_id="D4", name="d4", dependencies=["D3"]))

        order = graph.generate_default_sewing_plan()
        self.assertLess(self._index(order, "D4"), self._index(order, "E"))
        self.assertLess(self._index(order, "D1"), self._index(order, "D2"))
        self.assertLess(self._index(order, "D2"), self._index(order, "D3"))
        self.assertLess(self._index(order, "D3"), self._index(order, "D4"))

    def test_03_cycle_raises_instead_of_silently_producing_a_plan(self):
        graph = SewingGraph()
        graph.add_operation(SewOperation(operation_id="X", name="x", dependencies=["Y"]))
        graph.add_operation(SewOperation(operation_id="Y", name="y", dependencies=["X"]))
        with self.assertRaises(ValueError):
            graph.generate_default_sewing_plan()

    def test_04_unknown_dependency_raises(self):
        graph = SewingGraph()
        graph.add_operation(SewOperation(operation_id="X", name="x", dependencies=["does_not_exist"]))
        with self.assertRaises(ValueError):
            graph.generate_default_sewing_plan()


if __name__ == "__main__":
    unittest.main()
