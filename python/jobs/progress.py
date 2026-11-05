"""
Generic job progress model (Phase 27 Wave 4, Phase 3).

Progress must be derived from actually-completed work units. When no real
work-unit count is available (e.g. because the underlying operation has
no engine execution channel wired yet — see LONG_RUNNING tool dispatch in
python/graph/agent_graph.py), progress is explicitly INDETERMINATE rather
than a fabricated percentage. A progress value is better UNKNOWN than
invented.
"""
import time
from dataclasses import dataclass
from typing import Optional


@dataclass
class ProgressModel:
    completed_units: Optional[int] = None
    total_units: Optional[int] = None
    current_stage: str = "QUEUED"
    started_at: Optional[float] = None

    @property
    def progress_fraction(self) -> Optional[float]:
        """None means INDETERMINATE — do not render this as 0% or any
        specific number; it means 'unknown', not 'no progress'."""
        if self.total_units is None or self.total_units <= 0 or self.completed_units is None:
            return None
        return max(0.0, min(1.0, self.completed_units / self.total_units))

    @property
    def is_indeterminate(self) -> bool:
        return self.progress_fraction is None

    @property
    def elapsed_seconds(self) -> Optional[float]:
        if self.started_at is None:
            return None
        return time.time() - self.started_at

    @property
    def estimated_remaining_seconds(self) -> Optional[float]:
        """Only computed when statistically meaningful: requires a real
        fraction > 0 and a real elapsed time. Otherwise None (not a guess)."""
        frac = self.progress_fraction
        elapsed = self.elapsed_seconds
        if frac is None or elapsed is None or frac <= 0.0:
            return None
        return elapsed * (1.0 - frac) / frac

    def to_dict(self) -> dict:
        return {
            "completed_units": self.completed_units,
            "total_units": self.total_units,
            "progress_fraction": self.progress_fraction,
            "is_indeterminate": self.is_indeterminate,
            "current_stage": self.current_stage,
            "elapsed_seconds": round(self.elapsed_seconds, 3) if self.elapsed_seconds is not None else None,
            "estimated_remaining_seconds": (
                round(self.estimated_remaining_seconds, 3)
                if self.estimated_remaining_seconds is not None else None
            ),
        }
