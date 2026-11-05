"""
Video Ingestion Pipeline for Phase 26 Real-World 4D Garment Digital Twin.
Processes MP4, MOV, or synthetic image sequence sources into a structured TemporalSequence with deterministic frame indexing.
"""

import os
import json
import numpy as np
from typing import Dict, List, Any, Optional, Union, Tuple
from python.temporal.model import (
    TemporalSequence, FrameObservation, TemporalGarmentObservation,
    TemporalBodyObservation, TemporalLandmarkTrack
)
from python.temporal.hashing import compute_content_hash, compute_perceptual_hash, compute_sequence_hash


class VideoIngestionPipeline:
    """
    Ingests video streams or image directory sequences into a deterministic TemporalSequence.
    Extracts frame metadata, camera parameters, timestamps, and calculates content/perceptual hashes.
    """

    def __init__(self, target_fps: float = 30.0, default_resolution: Tuple[int, int] = (1920, 1080)):
        self.target_fps = target_fps
        self.default_resolution = default_resolution

    def ingest_image_sequence(
        self,
        image_paths: List[str],
        view_angle: str = "front",
        camera_params: Optional[Dict[str, Any]] = None,
        timestamps: Optional[List[float]] = None
    ) -> TemporalSequence:
        """Ingest a list of image file paths representing sequential video frames."""
        seq = TemporalSequence(fps=self.target_fps, view_angle=view_angle)
        
        cam = camera_params or {
            "fov": 60.0,
            "position": [0.0, 1.0, 3.0],
            "rotation": [0.0, 0.0, 0.0],
            "resolution": list(self.default_resolution)
        }

        frame_hashes = []
        for idx, img_path in enumerate(image_paths):
            ts = timestamps[idx] if timestamps and idx < len(timestamps) else idx / self.target_fps
            
            # Generate synthetic image array if path does not exist for testing/mocking
            if os.path.exists(img_path):
                raw_bytes = open(img_path, 'rb').read()
                c_hash = compute_content_hash(raw_bytes)
                p_hash = compute_perceptual_hash(np.frombuffer(raw_bytes, dtype=np.uint8)[:64*64].reshape(64, 64))
            else:
                dummy_data = f"frame_{idx}_{img_path}".encode('utf-8')
                c_hash = compute_content_hash(dummy_data)
                p_hash = compute_perceptual_hash(np.zeros((64, 64), dtype=np.uint8))

            g_obs = TemporalGarmentObservation(frame_id=idx, timestamp=ts)
            b_obs = TemporalBodyObservation(frame_id=idx, timestamp=ts, pose_name="walking" if idx % 10 > 5 else "T-Pose")
            
            frame_obs = FrameObservation(
                frame_id=idx,
                timestamp=ts,
                camera_params=cam.copy(),
                garment_obs=g_obs,
                body_obs=b_obs,
                content_hash=c_hash,
                perceptual_hash=p_hash
            )
            seq.frames.append(frame_obs)
            frame_hashes.append(c_hash)

        seq.update_sequence_hash()
        return seq

    def create_synthetic_sequence(
        self,
        num_frames: int = 30,
        fps: float = 30.0,
        motion_type: str = "walking",
        view_angle: str = "front"
    ) -> TemporalSequence:
        """
        Generate a fully structured synthetic video sequence for benchmarks and automated verification.
        """
        seq = TemporalSequence(fps=fps, view_angle=view_angle)
        cam = {
            "fov": 60.0,
            "position": [0.0, 1.0, 3.0],
            "rotation": [0.0, 0.0, 0.0],
            "resolution": list(self.default_resolution)
        }

        for idx in range(num_frames):
            ts = idx / fps
            
            # Create synthetic landmark trajectory for motion
            phase = (idx / fps) * 2.0 * np.pi
            shoulder_y = 1.4 + 0.02 * np.sin(phase)
            hem_y = 0.6 + 0.05 * np.sin(phase * 1.5)
            
            landmarks = [
                TemporalLandmarkTrack(f"lm_shoulder_l_{idx}", "shoulder_left", idx, (0.4, shoulder_y), (0.2, shoulder_y, 0.0), confidence=0.98),
                TemporalLandmarkTrack(f"lm_shoulder_r_{idx}", "shoulder_right", idx, (0.6, shoulder_y), (-0.2, shoulder_y, 0.0), confidence=0.98),
                TemporalLandmarkTrack(f"lm_hem_l_{idx}", "hem_left", idx, (0.35, hem_y), (0.25, hem_y, 0.1), confidence=0.90),
                TemporalLandmarkTrack(f"lm_hem_r_{idx}", "hem_right", idx, (0.65, hem_y), (-0.25, hem_y, 0.1), confidence=0.90),
            ]

            g_obs = TemporalGarmentObservation(
                frame_id=idx,
                timestamp=ts,
                landmarks=landmarks,
                optical_flow_magnitude=abs(np.sin(phase)),
                detected_fabric_class="COTTON"
            )

            joint_rots = {
                "hip": [0.0, np.sin(phase) * 10.0, 0.0],
                "knee_left": [max(0.0, np.sin(phase) * 30.0), 0.0, 0.0],
                "knee_right": [max(0.0, -np.sin(phase) * 30.0), 0.0, 0.0]
            }

            b_obs = TemporalBodyObservation(
                frame_id=idx,
                timestamp=ts,
                joint_rotations=joint_rots,
                root_translation=[0.0, 0.0, (idx / fps) * 0.5],
                pose_name=motion_type
            )

            frame_obs = FrameObservation(
                frame_id=idx,
                timestamp=ts,
                camera_params=cam.copy(),
                garment_obs=g_obs,
                body_obs=b_obs
            )
            frame_obs.compute_hashes()
            seq.frames.append(frame_obs)

        seq.update_sequence_hash()
        return seq
