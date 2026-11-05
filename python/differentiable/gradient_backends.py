"""
Gradient Backends Abstraction.
Supports ANALYTIC, FINITE_DIFFERENCE, AUTODIFF, and SURROGATE modes for gradient estimation.
"""

from enum import Enum, auto
from typing import Callable, List, Tuple, Optional, Any
import numpy as np


class GradientMode(Enum):
    ANALYTIC = auto()
    FINITE_DIFFERENCE = auto()
    AUTODIFF = auto()
    SURROGATE = auto()


class GradientBackendEngine:
    """Unified gradient computation backend engine."""

    def __init__(self, default_mode: GradientMode = GradientMode.FINITE_DIFFERENCE, eps: float = 1e-4):
        self.default_mode = default_mode
        self.eps = eps

    def compute_gradient(
        self,
        fn: Callable[[np.ndarray], float],
        x: np.ndarray,
        mode: Optional[GradientMode] = None,
        analytic_fn: Optional[Callable[[np.ndarray], np.ndarray]] = None,
        surrogate_fn: Optional[Callable[[np.ndarray], np.ndarray]] = None
    ) -> np.ndarray:
        target_mode = mode or self.default_mode

        if target_mode == GradientMode.ANALYTIC:
            if analytic_fn is not None:
                return analytic_fn(x)
            # Fall back if analytic function is missing
            return self._finite_difference(fn, x)

        elif target_mode == GradientMode.FINITE_DIFFERENCE:
            return self._finite_difference(fn, x)

        elif target_mode == GradientMode.AUTODIFF:
            # Autodiff approximation fallback using higher-order central stencil
            return self._higher_order_finite_difference(fn, x)

        elif target_mode == GradientMode.SURROGATE:
            if surrogate_fn is not None:
                return surrogate_fn(x)
            return self._finite_difference(fn, x)

        else:
            return self._finite_difference(fn, x)

    def _finite_difference(self, fn: Callable[[np.ndarray], float], x: np.ndarray) -> np.ndarray:
        grad = np.zeros_like(x, dtype=np.float64)
        for i in range(len(x)):
            x_plus = x.copy()
            x_plus[i] += self.eps
            x_minus = x.copy()
            x_minus[i] -= self.eps

            f_plus = fn(x_plus)
            f_minus = fn(x_minus)
            grad[i] = (f_plus - f_minus) / (2.0 * self.eps)
        return grad

    def _higher_order_finite_difference(self, fn: Callable[[np.ndarray], float], x: np.ndarray) -> np.ndarray:
        """5-point stencil for higher order accuracy."""
        grad = np.zeros_like(x, dtype=np.float64)
        h = self.eps
        for i in range(len(x)):
            x_p2 = x.copy(); x_p2[i] += 2.0 * h
            x_p1 = x.copy(); x_p1[i] += h
            x_m1 = x.copy(); x_m1[i] -= h
            x_m2 = x.copy(); x_m2[i] -= 2.0 * h

            f_p2, f_p1, f_m1, f_m2 = fn(x_p2), fn(x_p1), fn(x_m1), fn(x_m2)
            grad[i] = (-f_p2 + 8.0 * f_p1 - 8.0 * f_m1 + f_m2) / (12.0 * h)
        return grad
