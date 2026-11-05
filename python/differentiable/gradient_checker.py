"""
Gradient Verification Engine.
Compares analytic, autodiff, or surrogate gradients against central finite differences.
Computes absolute error, relative error, cosine similarity, and reports pass/fail validation.
"""

from dataclasses import dataclass
from typing import Callable, Tuple, Dict, Any
import numpy as np
from python.differentiable.gradient_backends import GradientBackendEngine, GradientMode


@dataclass
class GradientCheckResult:
    passed: bool
    max_absolute_error: float
    max_relative_error: float
    cosine_similarity: float
    analytic_grad: np.ndarray
    numeric_grad: np.ndarray
    error_summary: str


class GradientChecker:
    """Gradient verification utility."""

    def __init__(self, abs_tol: float = 1e-3, rel_tol: float = 1e-2):
        self.abs_tol = abs_tol
        self.rel_tol = rel_tol
        self.engine = GradientBackendEngine(eps=1e-4)

    def check_gradient(
        self,
        fn: Callable[[np.ndarray], float],
        analytic_grad_fn: Callable[[np.ndarray], np.ndarray],
        x: np.ndarray
    ) -> GradientCheckResult:
        g_analytic = analytic_grad_fn(x)
        g_numeric = self.engine.compute_gradient(fn, x, mode=GradientMode.FINITE_DIFFERENCE)

        abs_err = np.abs(g_analytic - g_numeric)
        max_abs_err = float(np.max(abs_err))

        denom = np.maximum(np.abs(g_analytic) + np.abs(g_numeric), 1e-8)
        rel_err = abs_err / denom
        max_rel_err = float(np.max(rel_err))

        # Cosine similarity
        norm_a = np.linalg.norm(g_analytic)
        norm_n = np.linalg.norm(g_numeric)
        if norm_a > 1e-8 and norm_n > 1e-8:
            cos_sim = float(np.dot(g_analytic, g_numeric) / (norm_a * norm_n))
        else:
            cos_sim = 1.0 if (norm_a <= 1e-8 and norm_n <= 1e-8) else 0.0

        passed = bool(max_abs_err <= self.abs_tol or max_rel_err <= self.rel_tol)

        summary = (
            f"Gradient Check {'PASSED' if passed else 'FAILED'}: "
            f"Max Abs Error = {max_abs_err:.6e}, Max Rel Error = {max_rel_err:.6e}, Cosine Sim = {cos_sim:.6f}"
        )

        return GradientCheckResult(
            passed=passed,
            max_absolute_error=max_abs_err,
            max_relative_error=max_rel_err,
            cosine_similarity=cos_sim,
            analytic_grad=g_analytic,
            numeric_grad=g_numeric,
            error_summary=summary
        )
