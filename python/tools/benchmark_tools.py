"""
Phase 7 Benchmark & AI Tools Integration

Exposes typed tools for benchmark execution, ablation analysis, and diagnostic reporting.
"""
from typing import Dict, List, Any, Optional

from python.schemas.benchmark_schemas import DatasetSplit, ReconstructionBenchmarkResult
from python.vision.benchmark import ReconstructionBenchmark
from python.vision.ablation_runner import AblationFramework


def run_phase7_benchmark(
    garment_types: Optional[List[str]] = None,
    samples_per_type: int = 4,
    seed: int = 42,
) -> Dict[str, Any]:
    bm = ReconstructionBenchmark()
    res = bm.run_benchmark(
        garment_types=garment_types,
        samples_per_type=samples_per_type,
        split=DatasetSplit.TEST,
        base_seed=seed,
    )
    return res.model_dump()


def run_ablation_experiment(
    samples_per_type: int = 2,
) -> Dict[str, Any]:
    framework = AblationFramework()
    results = framework.run_ablation_study(samples_per_type=samples_per_type)
    return {k: v.model_dump() for k, v in results.items()}
