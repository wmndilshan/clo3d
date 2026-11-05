"""
Animation Player & Garment Fit Service.
Manages animation timeline scrubbing, frame interpolation,
and evaluates garment-to-avatar fitting diagnostics.
"""
import numpy as np
from typing import Dict, Any, List, Tuple, Optional
from python.avatar.avatar_model import AvatarModel
from python.avatar.skeleton import Quaternion


class AnimationClip:
    def __init__(self, name: str, duration_sec: float = 2.0, sample_rate: float = 30.0):
        self.name = name
        self.duration_sec = duration_sec
        self.sample_rate = sample_rate
        self.keyframes: Dict[float, Dict[str, Tuple[float, float, float]]] = {}

    def add_keyframe(self, time_sec: float, joint_rotations: Dict[str, Tuple[float, float, float]]):
        self.keyframes[time_sec] = joint_rotations


class AnimationPlayer:
    def __init__(self, avatar: AvatarModel):
        self.avatar = avatar
        self.current_clip: Optional[AnimationClip] = None
        self.current_time_sec = 0.0
        self.is_playing = False

    def play(self):
        self.is_playing = True

    def pause(self):
        self.is_playing = False

    def seek(self, time_sec: float):
        if not self.current_clip:
            return
        self.current_time_sec = max(0.0, min(self.current_clip.duration_sec, time_sec))
        self._apply_interpolated_frame()

    def _apply_interpolated_frame(self):
        if not self.current_clip or not self.current_clip.keyframes:
            return

        times = sorted(self.current_clip.keyframes.keys())
        if self.current_time_sec <= times[0]:
            self.avatar.update_pose("ANIMATED", self.current_clip.keyframes[times[0]])
            return
        if self.current_time_sec >= times[-1]:
            self.avatar.update_pose("ANIMATED", self.current_clip.keyframes[times[-1]])
            return

        # Find keyframe interval
        for i in range(len(times) - 1):
            if times[i] <= self.current_time_sec <= times[i+1]:
                t0, t1 = times[i], times[i+1]
                factor = (self.current_time_sec - t0) / (t1 - t0)
                pose0 = self.current_clip.keyframes[t0]
                pose1 = self.current_clip.keyframes[t1]

                interp_rotations = {}
                all_joints = set(pose0.keys()).union(set(pose1.keys()))
                for j_id in all_joints:
                    e0 = pose0.get(j_id, (0.0, 0.0, 0.0))
                    e1 = pose1.get(j_id, (0.0, 0.0, 0.0))
                    q0 = Quaternion.from_euler_degrees(*e0)
                    q1 = Quaternion.from_euler_degrees(*e1)
                    q_res = Quaternion.slerp(q0, q1, factor)

                    # Extract coarse euler for update_pose
                    interp_rotations[j_id] = (
                        e0[0]*(1.0-factor) + e1[0]*factor,
                        e0[1]*(1.0-factor) + e1[1]*factor,
                        e0[2]*(1.0-factor) + e1[2]*factor
                    )

                self.avatar.update_pose("ANIMATED", interp_rotations)
                break


class AvatarFitService:
    @staticmethod
    def evaluate_fit(garment_mesh_positions: np.ndarray, avatar: AvatarModel) -> Dict[str, Any]:
        """
        Evaluates penetration depth, clearance, and tight/loose regions
        between garment mesh positions and avatar body geometry.
        """
        if len(garment_mesh_positions) == 0:
            return {"status": "NO_GARMENT_GEOMETRY"}

        body_positions = avatar.deformed_positions
        min_distances = []

        for g_pos in garment_mesh_positions[:100]: # Sample for fast diagnostic evaluation
            dists = np.linalg.norm(body_positions - g_pos, axis=1)
            min_distances.append(np.min(dists))

        min_dist_arr = np.array(min_distances)
        penetrations = np.where(min_dist_arr < 0.005)[0]
        mean_clearance = float(np.mean(min_dist_arr))

        return {
            "status": "SUCCESS",
            "penetration_count": len(penetrations),
            "max_penetration_mm": float(max(0.0, (0.005 - np.min(min_dist_arr)) * 1000.0)),
            "mean_clearance_mm": mean_clearance * 1000.0,
            "tight_region_coverage_pct": float(len(penetrations) / len(min_dist_arr) * 100.0),
            "avatar_revision": avatar.revision
        }
