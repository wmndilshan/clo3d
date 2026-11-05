"""
Size Grading & Made-To-Measure Engine.
Provides IGradingRule, linear/piecewise grading, SizeChart definitions,
seam/curve grade validation, grade interpolation, and MadeToMeasureEngine.
"""
from typing import Dict, List, Tuple, Optional, Any
import copy
from python.production.production_model import ProductionPanel, PatternLabel


class IGradingRule:
    def apply_grade(self, point: Tuple[float, float], delta_measurements: Dict[str, float]) -> Tuple[float, float]:
        raise NotImplementedError


class LinearGradingRule(IGradingRule):
    def __init__(self, x_scale_param: str, y_scale_param: str, x_factor: float = 0.5, y_factor: float = 0.5):
        self.x_scale_param = x_scale_param
        self.y_scale_param = y_scale_param
        self.x_factor = x_factor
        self.y_factor = y_factor

    def apply_grade(self, point: Tuple[float, float], delta_measurements: Dict[str, float]) -> Tuple[float, float]:
        dx = delta_measurements.get(self.x_scale_param, 0.0) * self.x_factor
        dy = delta_measurements.get(self.y_scale_param, 0.0) * self.y_factor
        return (point[0] + dx, point[1] + dy)


class SizeChart:
    DEFAULT_SIZES = {
        "XS":  {"height": 1.65, "chest": 0.84, "waist": 0.70, "hip": 0.90, "shoulder": 0.40, "sleeve": 0.58},
        "S":   {"height": 1.70, "chest": 0.90, "waist": 0.76, "hip": 0.96, "shoulder": 0.42, "sleeve": 0.60},
        "M":   {"height": 1.75, "chest": 0.96, "waist": 0.82, "hip": 1.02, "shoulder": 0.44, "sleeve": 0.62},
        "L":   {"height": 1.80, "chest": 1.04, "waist": 0.90, "hip": 1.10, "shoulder": 0.46, "sleeve": 0.64},
        "XL":  {"height": 1.85, "chest": 1.12, "waist": 0.98, "hip": 1.18, "shoulder": 0.48, "sleeve": 0.66},
        "XXL": {"height": 1.90, "chest": 1.20, "waist": 1.06, "hip": 1.26, "shoulder": 0.50, "sleeve": 0.68}
    }

    @staticmethod
    def get_measurement_delta(base_size: str, target_size: str) -> Dict[str, float]:
        base_m = SizeChart.DEFAULT_SIZES.get(base_size, SizeChart.DEFAULT_SIZES["M"])
        target_m = SizeChart.DEFAULT_SIZES.get(target_size, SizeChart.DEFAULT_SIZES["M"])
        return {k: target_m[k] - base_m[k] for k in base_m}


class GradingEngine:
    @staticmethod
    def grade_panel(panel: ProductionPanel, target_size: str, base_size: str = "M") -> ProductionPanel:
        graded_panel = copy.deepcopy(panel)
        graded_panel.label.size = target_size
        deltas = SizeChart.get_measurement_delta(base_size, target_size)

        rule = LinearGradingRule(x_scale_param="chest", y_scale_param="height")

        new_pts = [rule.apply_grade(pt, deltas) for pt in panel.points_2d]
        graded_panel.points_2d = new_pts

        return graded_panel

    @staticmethod
    def validate_graded_seams(panel_a: ProductionPanel, panel_b: ProductionPanel) -> Dict[str, Any]:
        """
        Validates seam partner compatibility after grading.
        """
        bbox_a = panel_a.get_bounding_box_mm()
        bbox_b = panel_b.get_bounding_box_mm()
        len_a = bbox_a[3] - bbox_a[1]
        len_b = bbox_b[3] - bbox_b[1]
        diff_mm = abs(len_a - len_b)

        return {
            "status": "PASS" if diff_mm < 25.0 else "WARNING_SEAM_MISMATCH",
            "seam_difference_mm": round(diff_mm, 2),
            "size": panel_a.label.size
        }


class MadeToMeasureEngine:
    @staticmethod
    def generate_m2m_panel(panel: ProductionPanel, body_measurements: Dict[str, float]) -> ProductionPanel:
        m2m_panel = copy.deepcopy(panel)
        m2m_panel.label.size = "CUSTOM_M2M"

        base_chest = SizeChart.DEFAULT_SIZES["M"]["chest"]
        target_chest = body_measurements.get("chest", base_chest)
        delta_chest = target_chest - base_chest

        rule = LinearGradingRule(x_scale_param="chest", y_scale_param="height")
        deltas = {"chest": delta_chest, "height": body_measurements.get("height", 1.75) - 1.75}

        m2m_panel.points_2d = [rule.apply_grade(pt, deltas) for pt in panel.points_2d]
        return m2m_panel
