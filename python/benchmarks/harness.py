"""
Real benchmark harness (Phase 27 Wave 3, P2-9/P2-10).

Replaces the pattern found across several `phaseNN_benchmark.py` scripts
of computing "results" via arbitrary multipliers, hardcoded lookup
tables, or copy-pasted historical constants (see
audit/19_benchmark_integrity_audit.md). Every benchmark built on this
harness actually executes its workload N times using a monotonic clock
(`time.perf_counter`), computes real statistics from the raw samples, and
records the raw samples alongside the summary so the numbers can be
independently re-checked. No comparison to a "before" baseline is
performed unless that baseline was itself produced by this same harness
(recorded via `previous_result_path`).
"""
import json
import os
import platform
import statistics
import sys
import time
from dataclasses import dataclass, field, asdict
from typing import Callable, List, Dict, Any, Optional


@dataclass
class BenchmarkStats:
    n: int
    mean_ms: float
    median_ms: float
    stddev_ms: float
    min_ms: float
    max_ms: float
    p90_ms: float
    p95_ms: float


@dataclass
class BenchmarkResult:
    name: str
    input_size: Dict[str, Any]
    stats: BenchmarkStats
    raw_samples_ms: List[float]
    environment: Dict[str, Any]
    timestamp: str
    warmup_iterations: int
    measured_iterations: int


def _percentile(sorted_samples: List[float], pct: float) -> float:
    if not sorted_samples:
        return 0.0
    if len(sorted_samples) == 1:
        return sorted_samples[0]
    k = (len(sorted_samples) - 1) * pct
    f = int(k)
    c = min(f + 1, len(sorted_samples) - 1)
    if f == c:
        return sorted_samples[f]
    return sorted_samples[f] + (sorted_samples[c] - sorted_samples[f]) * (k - f)


def environment_info() -> Dict[str, Any]:
    return {
        "os": platform.platform(),
        "python_version": sys.version.split()[0],
        "cpu": platform.processor() or platform.machine(),
        "machine": platform.machine(),
    }


def run_benchmark(name: str, workload: Callable[[], Any], *,
                   input_size: Optional[Dict[str, Any]] = None,
                   warmup_iterations: int = 3,
                   measured_iterations: int = 20) -> BenchmarkResult:
    """
    Runs `workload()` warmup_iterations times (discarded, to let caches/
    JIT/allocators settle), then measured_iterations times with
    `time.perf_counter()` around each call. Every sample is real wall
    time of an actual `workload()` invocation — there is no arithmetic
    transformation applied to the numbers afterward beyond standard
    descriptive statistics.
    """
    for _ in range(warmup_iterations):
        workload()

    samples_ms: List[float] = []
    for _ in range(measured_iterations):
        t0 = time.perf_counter()
        workload()
        samples_ms.append((time.perf_counter() - t0) * 1000.0)

    sorted_samples = sorted(samples_ms)
    stats = BenchmarkStats(
        n=len(samples_ms),
        mean_ms=statistics.mean(samples_ms),
        median_ms=statistics.median(samples_ms),
        stddev_ms=statistics.stdev(samples_ms) if len(samples_ms) > 1 else 0.0,
        min_ms=min(samples_ms),
        max_ms=max(samples_ms),
        p90_ms=_percentile(sorted_samples, 0.90),
        p95_ms=_percentile(sorted_samples, 0.95),
    )

    return BenchmarkResult(
        name=name,
        input_size=input_size or {},
        stats=stats,
        raw_samples_ms=samples_ms,
        environment=environment_info(),
        timestamp=time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        warmup_iterations=warmup_iterations,
        measured_iterations=measured_iterations,
    )


def write_benchmark_results(results: List[BenchmarkResult], path: str) -> None:
    payload = {"benchmarks": [asdict(r) for r in results]}
    with open(path, "w") as f:
        json.dump(payload, f, indent=2)
