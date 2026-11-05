"""
Phase 23 Pillar 6 — Advanced Seam Engine.
Curved seam matching, correspondence, easing redistribution,
notch synchronization, mirrored seam editing, seam pair validation.
"""
from __future__ import annotations
from dataclasses import dataclass, field
from typing import List, Dict, Optional, Tuple, Any
from enum import Enum
import math
import uuid

from python.cad.geometry import Vec2, ExactBezier, NumericalRobustnessLayer as NR


class NotchType(Enum):
    SINGLE = "SINGLE"
    DOUBLE = "DOUBLE"
    TRIPLE = "TRIPLE"
    DIAMOND = "DIAMOND"


@dataclass
class SeamNotch:
    notch_id: str = field(default_factory=lambda: f"ntc_{uuid.uuid4().hex[:8]}")
    t: float = 0.0              # parameter on the seam curve [0, 1]
    notch_type: NotchType = NotchType.SINGLE
    depth: float = 3.0          # mm
    width: float = 2.0          # mm


@dataclass
class SeamCorrespondence:
    """Maps parameter t on seam_a to parameter t on seam_b."""
    t_a: float
    t_b: float
    error_mm: float = 0.0       # length mismatch at this correspondence


@dataclass
class SeamPair:
    """A matched seam pair between two panels."""
    seam_id: str = field(default_factory=lambda: f"smp_{uuid.uuid4().hex[:10]}")
    panel_a_id: str = ""
    panel_b_id: str = ""
    curve_a: Optional[ExactBezier] = None
    curve_b: Optional[ExactBezier] = None
    notches_a: List[SeamNotch] = field(default_factory=list)
    notches_b: List[SeamNotch] = field(default_factory=list)
    allowance_a: float = 10.0   # mm
    allowance_b: float = 10.0   # mm
    metadata: Dict[str, Any] = field(default_factory=dict)


@dataclass
class SeamValidationResult:
    seam_id: str
    length_a: float
    length_b: float
    length_mismatch_mm: float
    notch_count_match: bool
    correspondences: List[SeamCorrespondence]
    is_valid: bool
    issues: List[str] = field(default_factory=list)


class SeamEngine:
    """
    Advanced seam engine: curved seam matching, easing, notch sync,
    mirrored editing, and pair validation.
    """

    TOLERANCE_MM = 0.5   # acceptable seam length mismatch

    def match_seams(self, pair: SeamPair,
                    samples: int = 20) -> List[SeamCorrespondence]:
        """
        Build arc-length correspondence between seam_a and seam_b.
        Both curves are parameterized by arc length (not raw t).
        """
        if pair.curve_a is None or pair.curve_b is None:
            return []

        def arc_length_table(curve: ExactBezier, n: int) -> List[Tuple[float, float]]:
            """Returns [(t, accumulated_length)] table."""
            table = [(0.0, 0.0)]
            total = 0.0
            prev = curve.point_at(0.0)
            for i in range(1, n + 1):
                t = i / n
                curr = curve.point_at(t)
                total += (curr - prev).length()
                table.append((t, total))
                prev = curr
            return table

        table_a = arc_length_table(pair.curve_a, samples)
        table_b = arc_length_table(pair.curve_b, samples)
        len_a = table_a[-1][1]
        len_b = table_b[-1][1]

        correspondences = []
        for ta, sa in table_a:
            frac = sa / len_a if len_a > NR.BASE_EPS else ta
            target_sb = frac * len_b
            # Find closest t_b
            best_tb = 0.0
            best_err = float("inf")
            for tb, sb in table_b:
                err = abs(sb - target_sb)
                if err < best_err:
                    best_err = err
                    best_tb = tb
            pt_a = pair.curve_a.point_at(ta)
            pt_b = pair.curve_b.point_at(best_tb)
            correspondences.append(SeamCorrespondence(
                t_a=ta, t_b=best_tb,
                error_mm=pt_a.distance_to(pt_b),
            ))
        return correspondences

    def redistribute_ease(self, pair: SeamPair,
                          target_ease_mm: float) -> SeamPair:
        """
        Redistribute easing so that the total ease is target_ease_mm,
        distributed proportionally along the seam.
        """
        if pair.curve_a is None:
            return pair
        total_len = pair.curve_a.length()
        ease_per_mm = target_ease_mm / total_len if total_len > NR.BASE_EPS else 0.0
        pair.metadata["ease_per_mm"] = round(ease_per_mm, 6)
        pair.metadata["target_ease_mm"] = target_ease_mm
        return pair

    def synchronize_notches(self, pair: SeamPair) -> SeamPair:
        """
        Synchronize notches between seam_a and seam_b via arc-length correspondence.
        Each notch on A gets a matching notch on B at the corresponding parameter.
        """
        correspondences = self.match_seams(pair)
        pair.notches_b = []
        for notch_a in pair.notches_a:
            # Find closest correspondence
            best_t_b = notch_a.t
            best_err = float("inf")
            for c in correspondences:
                err = abs(c.t_a - notch_a.t)
                if err < best_err:
                    best_err = err
                    best_t_b = c.t_b
            pair.notches_b.append(SeamNotch(
                t=best_t_b,
                notch_type=notch_a.notch_type,
                depth=notch_a.depth,
                width=notch_a.width,
            ))
        return pair

    def mirror_seam(self, pair: SeamPair) -> SeamPair:
        """
        Create a mirrored seam pair (flip A→B correspondence).
        Used for symmetric panels.
        """
        mirrored = SeamPair(
            panel_a_id=pair.panel_b_id,
            panel_b_id=pair.panel_a_id,
            curve_a=pair.curve_b,
            curve_b=pair.curve_a,
            notches_a=list(pair.notches_b),
            notches_b=list(pair.notches_a),
            allowance_a=pair.allowance_b,
            allowance_b=pair.allowance_a,
            metadata={**pair.metadata, "mirrored_from": pair.seam_id},
        )
        return mirrored

    def validate(self, pair: SeamPair) -> SeamValidationResult:
        """
        Validate a seam pair:
        - Length mismatch within tolerance
        - Notch count matches
        - Seam allowances are positive
        """
        issues = []
        len_a = pair.curve_a.length() if pair.curve_a else 0.0
        len_b = pair.curve_b.length() if pair.curve_b else 0.0
        mismatch = abs(len_a - len_b)

        if mismatch > self.TOLERANCE_MM:
            issues.append(
                f"SEAM_LENGTH_MISMATCH: {mismatch:.2f} mm "
                f"(tolerance {self.TOLERANCE_MM} mm)"
            )
        if len(pair.notches_a) != len(pair.notches_b):
            issues.append(
                f"NOTCH_COUNT_MISMATCH: {len(pair.notches_a)} vs {len(pair.notches_b)}"
            )
        if pair.allowance_a <= 0 or pair.allowance_b <= 0:
            issues.append("INVALID_SEAM_ALLOWANCE: must be > 0")

        correspondences = self.match_seams(pair) if (pair.curve_a and pair.curve_b) else []

        return SeamValidationResult(
            seam_id=pair.seam_id,
            length_a=round(len_a, 4),
            length_b=round(len_b, 4),
            length_mismatch_mm=round(mismatch, 4),
            notch_count_match=(len(pair.notches_a) == len(pair.notches_b)),
            correspondences=correspondences,
            is_valid=(len(issues) == 0),
            issues=issues,
        )
