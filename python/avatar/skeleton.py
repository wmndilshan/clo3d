"""
Python Avatar Skeleton and Pose Modules.
Provides joint hierarchy, stable IDs, quaternion rotations, local-to-global transforms,
and SLERP interpolation.
"""
import math
import numpy as np
from typing import Dict, List, Optional, Tuple


class Quaternion:
    def __init__(self, w: float = 1.0, x: float = 0.0, y: float = 0.0, z: float = 0.0):
        self.w = float(w)
        self.x = float(x)
        self.y = float(y)
        self.z = float(z)

    @classmethod
    def identity(cls) -> "Quaternion":
        return cls(1.0, 0.0, 0.0, 0.0)

    @classmethod
    def from_euler_degrees(cls, roll: float, pitch: float, yaw: float) -> "Quaternion":
        r = math.radians(roll) * 0.5
        p = math.radians(pitch) * 0.5
        y = math.radians(yaw) * 0.5

        sr, cr = math.sin(r), math.cos(r)
        sp, cp = math.sin(p), math.cos(p)
        sy, cy = math.sin(y), math.cos(y)

        w = cr * cp * cy + sr * sp * sy
        x = sr * cp * cy - cr * sp * sy
        y = cr * sp * cy + sr * cp * sy
        z = cr * cp * sy - sr * sp * cy
        return cls(w, x, y, z)

    @classmethod
    def slerp(cls, q1: "Quaternion", q2: "Quaternion", t: float) -> "Quaternion":
        cos_half_theta = q1.w * q2.w + q1.x * q2.x + q1.y * q2.y + q1.z * q2.z
        end_q = q2
        if cos_half_theta < 0.0:
            end_q = cls(-q2.w, -q2.x, -q2.y, -q2.z)
            cos_half_theta = -cos_half_theta

        if cos_half_theta >= 1.0:
            return cls(q1.w, q1.x, q1.y, q1.z)

        half_theta = math.acos(cos_half_theta)
        sin_half_theta = math.sqrt(1.0 - cos_half_theta * cos_half_theta)
        if abs(sin_half_theta) < 0.001:
            return cls(
                q1.w * (1.0 - t) + end_q.w * t,
                q1.x * (1.0 - t) + end_q.x * t,
                q1.y * (1.0 - t) + end_q.y * t,
                q1.z * (1.0 - t) + end_q.z * t
            )

        ratio_a = math.sin((1.0 - t) * half_theta) / sin_half_theta
        ratio_b = math.sin(t * half_theta) / sin_half_theta
        return cls(
            q1.w * ratio_a + end_q.w * ratio_b,
            q1.x * ratio_a + end_q.x * ratio_b,
            q1.y * ratio_a + end_q.y * ratio_b,
            q1.z * ratio_a + end_q.z * ratio_b
        )

    def to_matrix(self) -> np.ndarray:
        w, x, y, z = self.w, self.x, self.y, self.z
        return np.array([
            [1 - 2*y*y - 2*z*z, 2*x*y - 2*z*w,     2*x*z + 2*y*w,     0.0],
            [2*x*y + 2*z*w,     1 - 2*x*x - 2*z*z, 2*y*z - 2*x*w,     0.0],
            [2*x*z - 2*y*w,     2*y*z + 2*x*w,     1 - 2*x*x - 2*y*y, 0.0],
            [0.0,               0.0,               0.0,               1.0]
        ], dtype=np.float32)


class JointTransform:
    def __init__(self, translation: Tuple[float, float, float] = (0.0, 0.0, 0.0),
                 rotation: Optional[Quaternion] = None,
                 scale: Tuple[float, float, float] = (1.0, 1.0, 1.0)):
        self.translation = np.array(translation, dtype=np.float32)
        self.rotation = rotation if rotation else Quaternion.identity()
        self.scale = np.array(scale, dtype=np.float32)

    def to_matrix(self) -> np.ndarray:
        mat = self.rotation.to_matrix()
        mat[0:3, 3] = self.translation
        return mat


class JointNode:
    def __init__(self, joint_id: str, parent_id: Optional[str] = None,
                 bind_transform: Optional[JointTransform] = None):
        self.joint_id = joint_id
        self.parent_id = parent_id
        self.children_ids: List[str] = []
        self.bind_local_transform = bind_transform if bind_transform else JointTransform()
        self.current_local_transform = bind_transform if bind_transform else JointTransform()
        self.world_matrix = np.eye(4, dtype=np.float32)
        self.inverse_bind_matrix = np.eye(4, dtype=np.float32)


class AvatarSkeleton:
    def __init__(self):
        self.joints: Dict[str, JointNode] = {}
        self.joint_order: List[str] = []
        self._build_default_skeleton()

    def _build_default_skeleton(self):
        default_joints = [
            ("root", None, (0.0, 0.0, 0.0)),
            ("pelvis", "root", (0.0, 0.9, 0.0)),
            ("spine", "pelvis", (0.0, 0.2, 0.0)),
            ("chest", "spine", (0.0, 0.25, 0.0)),
            ("neck", "chest", (0.0, 0.25, 0.0)),
            ("head", "neck", (0.0, 0.15, 0.0)),
            ("shoulder_l", "chest", (-0.2, 0.2, 0.0)),
            ("upper_arm_l", "shoulder_l", (-0.15, 0.0, 0.0)),
            ("forearm_l", "upper_arm_l", (-0.25, 0.0, 0.0)),
            ("hand_l", "forearm_l", (-0.25, 0.0, 0.0)),
            ("shoulder_r", "chest", (0.2, 0.2, 0.0)),
            ("upper_arm_r", "shoulder_r", (0.15, 0.0, 0.0)),
            ("forearm_r", "upper_arm_r", (0.25, 0.0, 0.0)),
            ("hand_r", "forearm_r", (0.25, 0.0, 0.0)),
            ("thigh_l", "pelvis", (-0.12, -0.1, 0.0)),
            ("calf_l", "thigh_l", (0.0, -0.4, 0.0)),
            ("foot_l", "calf_l", (0.0, -0.4, 0.1)),
            ("thigh_r", "pelvis", (0.12, -0.1, 0.0)),
            ("calf_r", "thigh_r", (0.0, -0.4, 0.0)),
            ("foot_r", "calf_r", (0.0, -0.4, 0.1)),
        ]

        for j_id, p_id, trans in default_joints:
            node = JointNode(j_id, p_id, JointTransform(translation=trans))
            self.joints[j_id] = node
            self.joint_order.append(j_id)
            if p_id and p_id in self.joints:
                self.joints[p_id].children_ids.append(j_id)

        self.update_transforms()
        # Compute inverse bind matrices
        for j_id in self.joint_order:
            self.joints[j_id].inverse_bind_matrix = np.linalg.inv(self.joints[j_id].world_matrix)

    def update_transforms(self):
        for j_id in self.joint_order:
            node = self.joints[j_id]
            local_mat = node.current_local_transform.to_matrix()
            if node.parent_id and node.parent_id in self.joints:
                node.world_matrix = np.dot(self.joints[node.parent_id].world_matrix, local_mat)
            else:
                node.world_matrix = local_mat
