"""Shared paths for benchmark inputs and generated reports."""

from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parents[2]
BENCHMARK_ROOT = PROJECT_ROOT / "docs" / "benchmarks"
TASK_ROOT = BENCHMARK_ROOT / "tasks"
REPORT_ROOT = BENCHMARK_ROOT / "reports"


def task_file(name: str) -> Path:
    return TASK_ROOT / name


def report_file(name: str) -> Path:
    REPORT_ROOT.mkdir(parents=True, exist_ok=True)
    return REPORT_ROOT / name
