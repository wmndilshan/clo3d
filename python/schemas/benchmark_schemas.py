"""
Phase 7 Benchmark & Quality Schemas

Defines Pydantic V2 models for ReconstructionBenchmark, synthetic datasets,
normalized evaluation metrics, quality tiers, and uncertainty breakdowns.
"""
from enum import Enum
from typing import Dict, List, Any, Optional
from pydantic import BaseModel, Field


class DatasetSplit(str, Enum):
    TRAIN = "train"
    VALIDATION = "validation"
    TEST = "test"


class QualityTier(str, Enum):
    PREVIEW = "preview"
    STANDARD = "standard"
    HIGH = "high"


class ReconstructionQualityLevel(str, Enum):
    LEVEL_0 = "LEVEL_0: Garment classification only"
    LEVEL_1 = "LEVEL_1: Correct family & approx parameters"
    LEVEL_2 = "LEVEL_2: Correct pattern topology"
    LEVEL_3 = "LEVEL_3: Good visual reconstruction"
    LEVEL_4 = "LEVEL_4: Good visual + physical reconstruction"
    LEVEL_5 = "LEVEL_5: Sewable reconstruction"


class UncertaintyStatus(str, Enum):
    OBSERVED = "observed"
    INFERRED = "inferred"
    UNKNOWN = "unknown"


class MetricSummary(BaseModel):
    mean: float
    median: float
    p90: float
    worst: float


class BenchmarkMetrics(BaseModel):
    parameter_mae: float
    normalized_param_error: float
    silhouette_iou: float
    boundary_chamfer_distance: float
    landmark_error: float
    component_accuracy: float
    construction_validity: float
    sewability_score: float
    penetration_depth: float
    cloth_stretch: float
    simulation_stability: float
    reconstruction_runtime_sec: float
    quality_level: ReconstructionQualityLevel = ReconstructionQualityLevel.LEVEL_4


class BenchmarkSampleResult(BaseModel):
    sample_id: str
    garment_type: str
    split: DatasetSplit
    seed: int
    ground_truth_parameters: Dict[str, float]
    predicted_parameters: Dict[str, float]
    metrics: BenchmarkMetrics
    passed_thresholds: bool = True
    error_message: Optional[str] = None


class ReconstructionBenchmarkResult(BaseModel):
    benchmark_id: str
    dataset_version: str = "v1.0"
    generator_version: str = "v1.0"
    vision_version: str = "v1.0"
    optimizer_version: str = "v1.0"
    seed: int = 42
    total_samples: int
    successful_samples: int
    failed_samples: int
    summary_metrics: Dict[str, MetricSummary]
    sample_results: List[BenchmarkSampleResult] = Field(default_factory=list)
