"""
Temporal Landmark Tracker for Phase 26 Real-World 4D Garment Digital Twin.
Tracks key garment and body features across video frames with confidence decay, occlusion handling, and automatic re-detection.
"""

import numpy as np
from typing import Dict, List, Any, Optional, Tuple
from python.temporal.model import TemporalLandmarkTrack, FrameObservation, TemporalSequence


class TemporalLandmarkTracker:
    """
    Tracks 2D/3D landmarks across consecutive sequence frames.
    Implements motion prediction (constant velocity model), confidence decay on miss/occlusion, and re-detection.
    """

    def __init__(
        self,
        confidence_decay_rate: float = 0.08,
        min_confidence_threshold: float = 0.3,
        max_occlusion_frames: int = 5
    ):
        self.decay_rate = confidence_decay_rate
        self.min_confidence = min_confidence_threshold
        self.max_occlusion = max_occlusion_frames
        self.active_tracks: Dict[str, TemporalLandmarkTrack] = {}
        self.occlusion_counters: Dict[str, int] = {}
        self.velocity_vectors: Dict[str, Tuple[float, float]] = {}

    def initialize_tracks(self, initial_landmarks: List[TemporalLandmarkTrack]):
        """Initialize tracker with detected landmarks from keyframe 0."""
        self.active_tracks.clear()
        self.occlusion_counters.clear()
        self.velocity_vectors.clear()
        for lm in initial_landmarks:
            self.active_tracks[lm.label] = lm
            self.occlusion_counters[lm.label] = 0
            self.velocity_vectors[lm.label] = (0.0, 0.0)

    def update_frame(
        self,
        frame_id: int,
        detected_landmarks: List[TemporalLandmarkTrack]
    ) -> List[TemporalLandmarkTrack]:
        """
        Update tracking state for a new frame.
        Associates incoming detections with existing tracks; predicts positions for missing landmarks.
        """
        det_map = {lm.label: lm for lm in detected_landmarks}
        updated_tracks: List[TemporalLandmarkTrack] = []

        # Process existing active tracks
        for label, prev_track in self.active_tracks.items():
            if label in det_map:
                # Re-detected / visible landmark
                new_det = det_map[label]
                # Compute velocity vector
                dx = new_det.point_2d[0] - prev_track.point_2d[0]
                dy = new_det.point_2d[1] - prev_track.point_2d[1]
                self.velocity_vectors[label] = (dx, dy)
                
                new_track = TemporalLandmarkTrack(
                    landmark_id=f"{label}_f{frame_id}",
                    label=label,
                    frame_index=frame_id,
                    point_2d=new_det.point_2d,
                    point_3d=new_det.point_3d,
                    confidence=min(1.0, new_det.confidence + 0.05),
                    visible=True,
                    occluded=False,
                    tracked_feature_type=new_det.tracked_feature_type
                )
                self.active_tracks[label] = new_track
                self.occlusion_counters[label] = 0
                updated_tracks.append(new_track)
            else:
                # Occluded or unobserved landmark — predict with constant velocity model
                self.occlusion_counters[label] += 1
                occ_count = self.occlusion_counters[label]
                
                if occ_count <= self.max_occlusion:
                    vx, vy = self.velocity_vectors.get(label, (0.0, 0.0))
                    pred_x = prev_track.point_2d[0] + vx
                    pred_y = prev_track.point_2d[1] + vy
                    decayed_conf = max(0.0, prev_track.confidence - self.decay_rate * occ_count)
                    
                    pred_3d = None
                    if prev_track.point_3d:
                        pred_3d = (prev_track.point_3d[0] + vx, prev_track.point_3d[1] + vy, prev_track.point_3d[2])

                    pred_track = TemporalLandmarkTrack(
                        landmark_id=f"{label}_f{frame_id}_pred",
                        label=label,
                        frame_index=frame_id,
                        point_2d=(pred_x, pred_y),
                        point_3d=pred_3d,
                        confidence=decayed_conf,
                        visible=False,
                        occluded=True,
                        tracked_feature_type=prev_track.tracked_feature_type
                    )
                    self.active_tracks[label] = pred_track
                    if decayed_conf >= self.min_confidence:
                        updated_tracks.append(pred_track)

        # Register newly discovered landmark labels
        for label, det in det_map.items():
            if label not in self.active_tracks:
                self.active_tracks[label] = det
                self.occlusion_counters[label] = 0
                self.velocity_vectors[label] = (0.0, 0.0)
                updated_tracks.append(det)

        return updated_tracks

    def track_sequence(self, sequence: TemporalSequence) -> TemporalSequence:
        """Process an entire TemporalSequence, injecting smooth tracked landmarks into each frame."""
        if not sequence.frames:
            return sequence

        # Initialize with first frame landmarks
        first_lms = sequence.frames[0].garment_obs.landmarks
        if not first_lms:
            # Fallback default garment landmarks if none present
            first_lms = [
                TemporalLandmarkTrack("shoulder_left", "shoulder_left", 0, (0.35, 0.8), (0.2, 1.4, 0.0)),
                TemporalLandmarkTrack("shoulder_right", "shoulder_right", 0, (0.65, 0.8), (-0.2, 1.4, 0.0)),
                TemporalLandmarkTrack("neck", "neck", 0, (0.50, 0.85), (0.0, 1.5, 0.0)),
                TemporalLandmarkTrack("waist", "waist", 0, (0.50, 0.50), (0.0, 1.0, 0.0)),
                TemporalLandmarkTrack("hem_left", "hem_left", 0, (0.35, 0.30), (0.25, 0.6, 0.0)),
                TemporalLandmarkTrack("hem_right", "hem_right", 0, (0.65, 0.30), (-0.25, 0.6, 0.0))
            ]
        self.initialize_tracks(first_lms)

        for frame in sequence.frames:
            frame_dets = frame.garment_obs.landmarks
            tracked = self.update_frame(frame.frame_id, frame_dets)
            frame.garment_obs.landmarks = tracked

        return sequence
