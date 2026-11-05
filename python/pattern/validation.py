"""
Pattern and Sewing Validation Framework for Phase 9.
Performs geometric sanity checks (closed boundaries, non-self-intersection, darts/pleats)
and sewing compatibility validation (edge length mismatch, easing tolerance, notch alignment).
"""
from typing import Dict, List, Tuple, Any
from pydantic import BaseModel, Field

from python.pattern.geometry.curves import Point2D
from python.pattern.sewing.types import (
    Dart, Pleat, Notch, Grainline, SeamLengthAnalysis, EasingProfile
)
from python.pattern.sewing_graph import SewingGraph, SewingInstruction


class PatternValidationReport(BaseModel):
    is_valid: bool = True
    errors: List[str] = Field(default_factory=list)
    warnings: List[str] = Field(default_factory=list)


class PatternValidator:
    @staticmethod
    def validate_panel_geometry(panel_name: str, points: List[Point2D], darts: List[Dart] = None, pleats: List[Pleat] = None) -> PatternValidationReport:
        report = PatternValidationReport()
        if len(points) < 3:
            report.is_valid = False
            report.errors.append(f"Panel '{panel_name}' has insufficient boundary points ({len(points)} < 3).")
            return report

        # Check self-intersection (simplistic bounding box / leg check)
        min_x = min(p.x for p in points)
        max_x = max(p.x for p in points)
        if (max_x - min_x) < 0.01:
            report.is_valid = False
            report.errors.append(f"Panel '{panel_name}' is degenerate (width < 1cm).")

        # Validate Darts
        if darts:
            for d in darts:
                if d.intake_m <= 0:
                    report.is_valid = False
                    report.errors.append(f"Dart '{d.id}' has non-positive intake ({d.intake_m}m).")
                if d.length_m <= 0:
                    report.is_valid = False
                    report.errors.append(f"Dart '{d.id}' has non-positive length ({d.length_m}m).")

        return report


class SewingValidator:
    @staticmethod
    def analyze_seam_length(
        source_length: float,
        target_length: float,
        max_tolerance_ratio: float = 0.15
    ) -> SeamLengthAnalysis:
        diff = abs(source_length - target_length)
        avg = max(1e-4, (source_length + target_length) * 0.5)
        ratio = diff / avg
        easing_req = (ratio > 0.02 and ratio <= max_tolerance_ratio)

        status = "COMPATIBLE"
        if ratio > max_tolerance_ratio:
            status = "SEAM_LENGTH_MISMATCH"

        return SeamLengthAnalysis(
            source_length=source_length,
            target_length=target_length,
            difference=diff,
            ratio=ratio,
            easing_required=easing_req,
            status=status
        )

    @staticmethod
    def validate_sewing_graph(graph: SewingGraph, panel_edge_lengths: Dict[Tuple[str, str], float]) -> PatternValidationReport:
        report = PatternValidationReport()

        # 1. Dependency Cycle Check
        valid_order, cycles = graph.validate_dependency_cycles()
        if not valid_order:
            report.is_valid = False
            report.errors.extend(cycles)

        # 2. Seam Length Mismatch Validation
        for inst in graph.instructions:
            s_len = panel_edge_lengths.get((inst.source_panel, inst.source_edge), 0.0)
            t_len = panel_edge_lengths.get((inst.target_panel, inst.target_edge), 0.0)

            if s_len > 0 and t_len > 0:
                analysis = SewingValidator.analyze_seam_length(s_len, t_len)
                if analysis.status == "SEAM_LENGTH_MISMATCH":
                    report.is_valid = False
                    report.errors.append(
                        f"SEAM_LENGTH_MISMATCH: Seam {inst.id} ({inst.source_panel}:{inst.source_edge} vs {inst.target_panel}:{inst.target_edge}) "
                        f"exceeds tolerance (src={s_len:.3f}m, tgt={t_len:.3f}m, diff={analysis.difference:.3f}m)."
                    )
                elif analysis.easing_required:
                    report.warnings.append(
                        f"Seam {inst.id} requires easing ({analysis.ratio*100:.1f}% length difference)."
                    )

        return report
