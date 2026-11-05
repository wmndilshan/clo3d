"""
Learned Model Evaluator — Phase 8

Calculates quantitative evaluation metrics for ILearnedGarmentModel predictions,
including classification accuracy, confusion matrices, per-parameter MAE/RMSE/P90 errors,
Expected Calibration Error (ECE), and synthetic vs real domain gap analysis.
"""
from typing import Dict, List, Optional, Tuple, Any
import numpy as np

from python.schemas.inverse_reconstruction_schemas import ReferenceGarmentObservation
from python.schemas.learned_garment_schemas import LearnedPrediction
from python.ml.interface import ILearnedGarmentModel


class ModelEvaluator:
    """
    Evaluator for assessing accuracy, calibration, and parameter errors of learned models.
    """

    @staticmethod
    def compute_ece(confidences: List[float], accuracies: List[float], num_bins: int = 10) -> float:
        """Calculate Expected Calibration Error (ECE)."""
        if not confidences or len(confidences) != len(accuracies):
            return 0.0

        conf_arr = np.array(confidences)
        acc_arr = np.array(accuracies)
        bin_boundaries = np.linspace(0.0, 1.0, num_bins + 1)
        ece = 0.0

        for i in range(num_bins):
            bin_lower = bin_boundaries[i]
            bin_upper = bin_boundaries[i + 1]

            in_bin = (conf_arr > bin_lower) & (conf_arr <= bin_upper)
            prop_in_bin = np.mean(in_bin)

            if prop_in_bin > 0:
                avg_confidence_in_bin = np.mean(conf_arr[in_bin])
                avg_accuracy_in_bin = np.mean(acc_arr[in_bin])
                ece += np.abs(avg_confidence_in_bin - avg_accuracy_in_bin) * prop_in_bin

        return float(ece)

    @staticmethod
    def evaluate_model(
        model: ILearnedGarmentModel,
        eval_samples: List[Tuple[ReferenceGarmentObservation, Dict[str, float], str]]
    ) -> Dict[str, Any]:
        """
        Evaluate model performance over a list of (observation, ground_truth_params, ground_truth_type).
        """
        type_correct = 0
        confidences = []
        accuracies = []
        param_errors: Dict[str, List[float]] = {}
        confusion: Dict[str, Dict[str, int]] = {}

        for obs, gt_params, gt_type in eval_samples:
            pred = model.predict(obs)

            # 1. Classification
            is_correct = 1.0 if pred.garment_type == gt_type else 0.0
            type_correct += int(is_correct)
            conf = pred.type_probabilities.get(pred.garment_type, 0.8)
            confidences.append(conf)
            accuracies.append(is_correct)

            # Confusion matrix
            if gt_type not in confusion:
                confusion[gt_type] = {}
            confusion[gt_type][pred.garment_type] = confusion[gt_type].get(pred.garment_type, 0) + 1

            # 2. Parameter Regression Errors
            for p_name, gt_val in gt_params.items():
                if p_name in pred.parameters:
                    pred_val = pred.parameters[p_name].value
                    err = abs(pred_val - gt_val)
                    if p_name not in param_errors:
                        param_errors[p_name] = []
                    param_errors[p_name].append(err)

        total = max(1, len(eval_samples))
        type_accuracy = type_correct / total
        ece = ModelEvaluator.compute_ece(confidences, accuracies)

        param_metrics = {}
        for p_name, errs in param_errors.items():
            if errs:
                err_arr = np.array(errs)
                param_metrics[p_name] = {
                    "mae": float(np.mean(err_arr)),
                    "rmse": float(np.sqrt(np.mean(err_arr ** 2))),
                    "median": float(np.median(err_arr)),
                    "p90": float(np.percentile(err_arr, 90)),
                }

        return {
            "num_samples": total,
            "type_accuracy": round(type_accuracy, 4),
            "ece": round(ece, 4),
            "confusion_matrix": confusion,
            "parameter_metrics": param_metrics,
        }
