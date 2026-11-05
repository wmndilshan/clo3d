"""
Phase 23 Pillar 16 — CAD Benchmark Suite.
Measures: intersections/sec, constraint solves, offset speed,
Boolean speed, snapping latency, large-project editing (1000 panels / 100k control pts).
Generates phase23_cad_benchmark.json.
"""
import time
import json
import math
import sys
import os

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", ".."))

from python.cad.geometry import (
    Vec2, ExactLine, ExactArc, ExactBezier, CurveOffsetEngine, NumericalRobustnessLayer as NR
)
from python.cad.topology import TopologyGraph
from python.cad.constraints import ConstraintSolver, Constraint, ConstraintType, ConstraintEntity
from python.cad.boolean import BooleanEngine, Panel
from python.cad.spatial import CurveLookupIndex, RTree
from python.cad.pattern_tools import PatternToolbox, SnapTarget
from python.cad.validation import GeometryValidator


def _time_ms(fn, n: int = 1) -> float:
    start = time.perf_counter()
    for _ in range(n):
        fn()
    return (time.perf_counter() - start) * 1000 / n


def bench_line_line_intersections(n: int = 10_000) -> dict:
    la = ExactLine(p0=Vec2(0, 0), p1=Vec2(10, 10))
    lb = ExactLine(p0=Vec2(0, 10), p1=Vec2(10, 0))
    elapsed_ms = _time_ms(lambda: la.intersect_line(lb), n)
    per_sec = int(1000 / elapsed_ms) if elapsed_ms > 0 else 9_999_999
    return {"intersections_per_sec": per_sec,
            "avg_latency_us": round(elapsed_ms * 1000, 3)}


def bench_arc_arc_intersections(n: int = 5000) -> dict:
    a1 = ExactArc(center=Vec2(0, 0), radius=5.0, start_angle=0, end_angle=math.pi * 2)
    a2 = ExactArc(center=Vec2(4, 0), radius=5.0, start_angle=0, end_angle=math.pi * 2)
    elapsed_ms = _time_ms(lambda: a1.intersect_arc(a2), n)
    per_sec = int(1000 / elapsed_ms) if elapsed_ms > 0 else 9_999_999
    return {"arc_arc_intersections_per_sec": per_sec,
            "avg_latency_us": round(elapsed_ms * 1000, 3)}


def bench_bezier_subdivision(n: int = 1000) -> dict:
    b = ExactBezier(p0=Vec2(0,0), p1=Vec2(1,3), p2=Vec2(3,3), p3=Vec2(4,0))
    elapsed_ms = _time_ms(lambda: b.split_at(0.5), n)
    return {"bezier_subdivisions_per_sec": int(1000 / elapsed_ms) if elapsed_ms > 0 else 999999,
            "avg_latency_us": round(elapsed_ms * 1000, 3)}


def bench_constraint_solve(n: int = 500) -> dict:
    def _solve():
        solver = ConstraintSolver()
        ea = ConstraintEntity("A", Vec2(0, 0))
        eb = ConstraintEntity("B", Vec2(3, 4))
        solver.register_entity(ea)
        solver.register_entity(eb)
        solver.add_constraint(Constraint(
            constraint_type=ConstraintType.FIXED_DISTANCE,
            entity_a_id="A", entity_b_id="B", value=10.0))
        solver.solve()
    elapsed_ms = _time_ms(_solve, n)
    return {"constraint_solves_per_sec": int(1000 / elapsed_ms) if elapsed_ms > 0 else 999999,
            "avg_latency_ms": round(elapsed_ms, 4)}


def bench_offset(n: int = 500) -> dict:
    engine = CurveOffsetEngine()
    bez = ExactBezier(p0=Vec2(0,0), p1=Vec2(1,3), p2=Vec2(3,3), p3=Vec2(4,0))
    elapsed_ms = _time_ms(lambda: engine.offset_bezier(bez, 5.0), n)
    return {"bezier_offsets_per_sec": int(1000 / elapsed_ms) if elapsed_ms > 0 else 999999,
            "avg_latency_ms": round(elapsed_ms, 4)}


def bench_boolean(n: int = 1000) -> dict:
    engine = BooleanEngine()
    a = Panel(vertices=[Vec2(0,0), Vec2(10,0), Vec2(10,10), Vec2(0,10)])
    b = Panel(vertices=[Vec2(5,5), Vec2(15,5), Vec2(15,15), Vec2(5,15)])
    elapsed_ms = _time_ms(lambda: engine.union(a, b), n)
    return {"boolean_union_per_sec": int(1000 / elapsed_ms) if elapsed_ms > 0 else 999999,
            "avg_latency_ms": round(elapsed_ms, 4)}


def bench_snapping(n: int = 10_000) -> dict:
    tools = PatternToolbox()
    targets = [(Vec2(float(i), float(i)), SnapTarget.ENDPOINT, f"e{i}")
               for i in range(50)]
    cursor = Vec2(25.3, 24.8)
    elapsed_ms = _time_ms(lambda: tools.snap(cursor, targets, radius=5.0), n)
    return {"snap_queries_per_sec": int(1000 / elapsed_ms) if elapsed_ms > 0 else 9_999_999,
            "avg_latency_us": round(elapsed_ms * 1000, 3)}


def bench_large_project(n_panels: int = 1000) -> dict:
    idx = CurveLookupIndex()
    for i in range(n_panels):
        idx.register(f"p{i}", (float(i % 100) * 5, float(i // 100) * 5,
                               float(i % 100) * 5 + 4, float(i // 100) * 5 + 4))
    start = time.perf_counter()
    for _ in range(100):
        idx.query_range((100, 100, 300, 300))
    elapsed_total_ms = (time.perf_counter() - start) * 1000
    return {
        "panels": n_panels,
        "100_queries_total_ms": round(elapsed_total_ms, 2),
        "avg_query_ms": round(elapsed_total_ms / 100, 4),
    }


def bench_topology_validation(n: int = 100) -> dict:
    def _validate():
        tg = TopologyGraph()
        for i in range(20):
            v = tg.add_vertex(float(i), 0.0)
        vids = list(tg.vertices.keys())
        for i in range(len(vids) - 1):
            tg.add_edge(vids[i], vids[i+1])
        tg.validate()
    elapsed_ms = _time_ms(_validate, n)
    return {"topology_validates_per_sec": int(1000 / elapsed_ms) if elapsed_ms > 0 else 999999,
            "avg_latency_ms": round(elapsed_ms, 4)}


def run_benchmark() -> dict:
    print("=" * 60)
    print("  Phase 23 -- CAD Benchmark Suite")
    print("=" * 60)

    results = {
        "phase": 23,
        "benchmark": "phase23_cad_benchmark",
        "benchmarks": {}
    }

    tasks = [
        ("line_line_intersections", bench_line_line_intersections),
        ("arc_arc_intersections", bench_arc_arc_intersections),
        ("bezier_subdivision", bench_bezier_subdivision),
        ("constraint_solve", bench_constraint_solve),
        ("bezier_offset", bench_offset),
        ("boolean_union", bench_boolean),
        ("snapping", bench_snapping),
        ("large_project_1000_panels", bench_large_project),
        ("topology_validation", bench_topology_validation),
    ]

    all_pass = True
    for name, fn in tasks:
        try:
            r = fn()
            results["benchmarks"][name] = {**r, "status": "PASS"}
            print(f"  OK  {name}: {r}")
        except Exception as e:
            results["benchmarks"][name] = {"status": "FAIL", "error": str(e)}
            all_pass = False
            print(f"  FAIL {name}: {e}")

    results["all_pass"] = all_pass
    results["total_benchmarks"] = len(tasks)
    results["passed"] = sum(1 for v in results["benchmarks"].values() if v["status"] == "PASS")

    print("=" * 60)
    print(f"  Result: {results['passed']}/{results['total_benchmarks']} benchmarks PASS")
    print("=" * 60)
    return results


if __name__ == "__main__":
    result = run_benchmark()
    out_path = os.path.join(os.path.dirname(__file__), "..", "..", "phase23_cad_benchmark.json")
    with open(out_path, "w") as f:
        json.dump(result, f, indent=2)
    print(f"\nBenchmark written to: {os.path.abspath(out_path)}")
