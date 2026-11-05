"""
Ablation Framework — Phase 7

Evaluates system sensitivity to individual objective terms, multi-view vs single-view,
and optimization speed modes on benchmark datasets.
"""
from typing import Dict, List, Any, Optional

from python.schemas.benchmark_schemas import DatasetSplit, ReconstructionBenchmarkResult
from python.vision.benchmark import ReconstructionBenchmark
from python.vision.reconstruction_engine import GarmentReconstructionEngine
from python.vision.reconstruction_objectives import CompositeReconstructionObjective


class AblationFramework:
    """
    Runs systematically disabled objective term configurations and reports metric impact.
    """

    def __init__(self):
        self.benchmark = ReconstructionBenchmark()

    def run_ablation_study(
        self,
        samples_per_type: int = 3,
        split: DatasetSplit = DatasetSplit.TEST,
    ) -> Dict[str, ReconstructionBenchmarkResult]:
        configs = {
            "full_composite": CompositeReconstructionObjective(),
            "no_physics": CompositeReconstructionObjective(w_penetration=0.0, w_stretch=0.0),
            "no_landmarks": CompositeReconstructionObjective(w_landmark=0.0),
            "no_boundary": CompositeReconstructionObjective(w_boundary=0.0),
        }

        results: Dict[str, ReconstructionBenchmarkResult] = {}

        for config_name, obj in configs.items():
            engine = GarmentReconstructionEngine(objective=obj)
            bm = ReconstructionBenchmark(engine=engine)

            res = bm.run_benchmark(
                garment_types=["T_SHIRT", "SHIRT"],
                samples_per_type=samples_per_type,
                split=split,
                base_seed=200,
            )
            results[config_name] = res

        return results
