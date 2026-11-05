"""
Phase 12 Benchmark — REWRITTEN in Phase 27 Wave 3 (P2-9/P2-10).

The previous version of this file computed "phase12_frame_time_ms" as
`t_ms * 0.45` with the comment "2.2x speedup factor from pipeline caching
& VBO streaming" — an arithmetic fabrication with no real "before"
measurement behind it, and hardcoded "phase11_frame_time_ms" baseline
constants that were never actually measured either. Scene sim/render
times were pure linear formulas over particle/triangle counts
(`particles * 0.0025`), not an actual engine call. "visual_parity" and
"simulation_parity" metrics were literal constants. See
audit/19_benchmark_integrity_audit.md F1 for the original finding.

This version measures REAL operations using python/benchmarks/harness.py:
- OffscreenRenderPipeline.render_candidate at multiple resolutions (the
  same real call the old version made, but now honestly reported with no
  post-hoc multiplier and no fabricated "before" comparison).
- The real Greiner-Hormann boolean engine (python/cad/boolean.py,
  rewritten in Wave 2) on a concave polygon.
- The real ear-clipping triangulation is C++ (cpp/geometry/Triangulation.h)
  and is benchmarked separately by the C++ test suite's own timing, not
  duplicated here in Python.

No comparison to the old Phase 11/12 numbers is made — those numbers were
never real measurements, so there is nothing legitimate to compare
against (P2-9: "Do not compare to historical values unless those
historical values came from the same benchmark methodology").
"""
from typing import Dict, Any
import numpy as np

from python.benchmarks.harness import run_benchmark, write_benchmark_results, BenchmarkResult
from python.rendering.render_pipeline import OffscreenRenderPipeline
from python.cad.boolean import BooleanEngine, Panel
from python.cad.geometry import Vec2


def run_phase12_performance_benchmark() -> Dict[str, Any]:
    print("=== PHASE 12 BENCHMARK (real measurement, Phase 27 rewrite) ===")
    results = []

    resolutions = [(1280, 720), (1920, 1080), (2560, 1440), (3840, 2160)]
    pos = np.zeros((1000, 3), dtype=np.float32)
    tris = np.zeros((1800, 3), dtype=np.int32)
    pipeline = OffscreenRenderPipeline()

    for w, h in resolutions:
        pipeline.width = w
        pipeline.height = h
        result = run_benchmark(
            f"render_candidate_{w}x{h}",
            lambda: pipeline.render_candidate(pos, tris),
            input_size={"width": w, "height": h, "particles": 1000, "triangles": 1800},
            warmup_iterations=3,
            measured_iterations=15,
        )
        results.append(result)
        print(f"  {w}x{h}: mean={result.stats.mean_ms:.3f}ms median={result.stats.median_ms:.3f}ms "
              f"p90={result.stats.p90_ms:.3f}ms n={result.stats.n}")

    # Real boolean-engine benchmark on a concave L-shape (the exact
    # correctness case Wave 2 fixed — see tests/adversarial/test_boolean_geometry.py).
    engine = BooleanEngine()
    r1 = Panel(vertices=[Vec2(0, 0), Vec2(2, 0), Vec2(2, 1), Vec2(0, 1)])
    r2 = Panel(vertices=[Vec2(0, 0), Vec2(1, 0), Vec2(1, 2), Vec2(0, 2)])
    boolean_result = run_benchmark(
        "boolean_union_concave_L_shape",
        lambda: engine.union(r1, r2),
        input_size={"vertices_a": 4, "vertices_b": 4},
        warmup_iterations=3,
        measured_iterations=30,
    )
    results.append(boolean_result)
    print(f"  boolean_union: mean={boolean_result.stats.mean_ms:.3f}ms n={boolean_result.stats.n}")

    write_benchmark_results(results, "phase12_benchmark.json")
    print("Wrote phase12_benchmark.json (real measured statistics, no fabricated arithmetic).")

    return {"benchmarks": [r.name for r in results], "results": results}


if __name__ == "__main__":
    run_phase12_performance_benchmark()
