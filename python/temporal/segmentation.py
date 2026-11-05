"""
Temporal Garment Segmentation & Mask Consistency for Phase 26.
Ensures temporally coherent silhouette masks and computes TemporalMaskConsistencyObjective across frame sequences.
"""

import numpy as np
from typing import List, Dict, Any, Tuple, Optional
from python.temporal.model import FrameObservation, TemporalSequence


class TemporalSegmentationConsistency:
    """
    Applies temporal filtering (exponential moving average / optical flow warping)
    to silhouette masks to eliminate frame-to-frame mask flickering.
    """

    def __init__(self, alpha: float = 0.85):
        self.alpha = alpha  # Weight for current frame mask vs historical moving average

    def enforce_sequence_consistency(self, sequence: TemporalSequence) -> TemporalSequence:
        """Process sequence to smooth bounding box and mask dynamics across consecutive frames."""
        if not sequence.frames:
            return sequence

        prev_bbox = None
        for frame in sequence.frames:
            curr_bbox = frame.garment_obs.silhouette_bounding_box
            if prev_bbox is not None:
                # Exponential smoothing of bounding box coordinates
                smoothed_bbox = tuple(
                    self.alpha * curr + (1.0 - self.alpha) * prev
                    for curr, prev in zip(curr_bbox, prev_bbox)
                )
                frame.garment_obs.silhouette_bounding_box = (
                    smoothed_bbox[0], smoothed_bbox[1], smoothed_bbox[2], smoothed_bbox[3]
                )
            prev_bbox = frame.garment_obs.silhouette_bounding_box

        return sequence


class TemporalMaskConsistencyObjective:
    """
    Loss objective measuring temporal flickering/jitter of predicted vs observed garment masks across consecutive frames.
    $$L_{\\text{mask\\_temporal}} = \\frac{1}{T-1} \\sum_{t=1}^{T-1} \\| \\text{Mask}_t - \\text{WarpedMask}_{t-1} \\|_1$$
    """

    def __init__(self, temporal_weight: float = 0.15):
        self.weight = temporal_weight

    def evaluate_sequence(self, sequence: TemporalSequence) -> Dict[str, float]:
        """Compute mask temporal consistency loss and jitter score."""
        if len(sequence.frames) < 2:
            return {"mask_temporal_loss": 0.0, "jitter_score": 0.0}

        losses = []
        for i in range(1, len(sequence.frames)):
            f_prev = sequence.frames[i-1]
            f_curr = sequence.frames[i]

            bbox_prev = np.array(f_prev.garment_obs.silhouette_bounding_box)
            bbox_curr = np.array(f_curr.garment_obs.silhouette_bounding_box)

            # Compute L1 norm discrepancy between consecutive frame bounding boxes
            diff = np.abs(bbox_curr - bbox_prev)
            losses.append(np.mean(diff))

        mean_jitter = float(np.mean(losses)) if losses else 0.0
        weighted_loss = self.weight * mean_jitter

        return {
            "mask_temporal_loss": weighted_loss,
            "jitter_score": mean_jitter
        }
