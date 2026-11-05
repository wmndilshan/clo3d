"""
Parametric Avatar Model and Body Deformer.
Generates body geometry from parameters, executes LBS skinning,
maintains body landmarks, and manages pose presets.
"""
import numpy as np
from typing import Dict, Any, List, Tuple
from python.avatar.skeleton import AvatarSkeleton, Quaternion, JointTransform


POSE_PRESETS = {
    "T-POSE": {},
    "A-POSE": {
        "upper_arm_l": (0.0, 0.0, 45.0),
        "upper_arm_r": (0.0, 0.0, -45.0)
    },
    "RELAXED": {
        "upper_arm_l": (0.0, 0.0, 20.0),
        "upper_arm_r": (0.0, 0.0, -20.0),
        "forearm_l": (15.0, 0.0, 0.0),
        "forearm_r": (15.0, 0.0, 0.0)
    },
    "ARMS_UP": {
        "upper_arm_l": (0.0, 0.0, 160.0),
        "upper_arm_r": (0.0, 0.0, -160.0)
    },
    "WALKING": {
        "thigh_l": (25.0, 0.0, 0.0),
        "thigh_r": (-25.0, 0.0, 0.0),
        "upper_arm_l": (-20.0, 0.0, 0.0),
        "upper_arm_r": (20.0, 0.0, 0.0)
    },
    "SITTING": {
        "thigh_l": (-90.0, 0.0, 0.0),
        "thigh_r": (-90.0, 0.0, 0.0),
        "calf_l": (90.0, 0.0, 0.0),
        "calf_r": (90.0, 0.0, 0.0)
    }
}


class AvatarModel:
    def __init__(self, avatar_id: str = "avatar_default"):
        self.avatar_id = avatar_id
        self.skeleton = AvatarSkeleton()
        self.parameters = {
            "height": 1.75,
            "shoulder_width": 0.45,
            "chest": 0.95,
            "waist": 0.78,
            "hip": 0.98,
            "arm_length": 0.62,
            "leg_length": 0.88
        }
        self.current_pose = "T-POSE"
        self.revision = 1
        self.bind_positions, self.triangles, self.skin_weights = self._generate_base_body_mesh()
        self.deformed_positions = np.copy(self.bind_positions)
        self.update_pose(self.current_pose)

    def _generate_base_body_mesh(self) -> Tuple[np.ndarray, np.ndarray, List[List[Tuple[str, float]]]]:
        # Simplified cylinder/sphere parametric body mesh topology
        num_rings = 10
        num_segments = 12
        verts = []
        tris = []
        weights = []

        h = self.parameters["height"]
        r = self.parameters["chest"] / (2.0 * np.pi)

        for i in range(num_rings):
            y = (i / (num_rings - 1)) * h
            ring_r = r * (0.8 + 0.2 * np.sin(i / num_rings * np.pi))
            joint_name = "upper_arm_l" if y > 1.2 else ("chest" if y > 0.8 else ("pelvis" if y > 0.4 else "thigh_l"))

            for j in range(num_segments):
                theta = (j / num_segments) * 2.0 * np.pi
                x = ring_r * np.cos(theta)
                z = ring_r * np.sin(theta)
                verts.append([x, y, z])
                weights.append([(joint_name, 1.0)])

        for i in range(num_rings - 1):
            for j in range(num_segments):
                next_j = (j + 1) % num_segments
                idx1 = i * num_segments + j
                idx2 = i * num_segments + next_j
                idx3 = (i + 1) * num_segments + j
                idx4 = (i + 1) * num_segments + next_j

                tris.append([idx1, idx3, idx2])
                tris.append([idx2, idx3, idx4])

        return np.array(verts, dtype=np.float32), np.array(tris, dtype=np.int32), weights

    def update_pose(self, pose_name: str, custom_rotations: Dict[str, Tuple[float, float, float]] = None):
        rotations = POSE_PRESETS.get(pose_name, {}).copy()
        if custom_rotations:
            rotations.update(custom_rotations)

        # Reset transforms to bind
        for j_id, j_node in self.skeleton.joints.items():
            j_node.current_local_transform.rotation = Quaternion.identity()

        # Apply target pose rotations
        for j_id, euler in rotations.items():
            if j_id in self.skeleton.joints:
                q = Quaternion.from_euler_degrees(*euler)
                self.skeleton.joints[j_id].current_local_transform.rotation = q

        self.skeleton.update_transforms()
        self._apply_lbs()
        self.current_pose = pose_name
        self.revision += 1

    def _apply_lbs(self):
        # Linear Blend Skinning
        self.deformed_positions = np.zeros_like(self.bind_positions)
        for idx, (bind_pos, w_list) in enumerate(zip(self.bind_positions, self.skin_weights)):
            pos_acc = np.zeros(3, dtype=np.float32)
            total_w = 0.0
            for j_id, w in w_list:
                if j_id in self.skeleton.joints and w > 0:
                    j_node = self.skeleton.joints[j_id]
                    # Transform vertex by world matrix * inv bind
                    skin_mat = np.dot(j_node.world_matrix, j_node.inverse_bind_matrix)
                    pt_h = np.append(bind_pos, 1.0)
                    t_pt = np.dot(skin_mat, pt_h)[:3]
                    pos_acc += t_pt * w
                    total_w += w
            self.deformed_positions[idx] = pos_acc if total_w > 0 else bind_pos

    def get_landmarks(self) -> Dict[str, np.ndarray]:
        landmarks = {}
        for j_id in ["head", "neck", "shoulder_l", "shoulder_r", "chest", "pelvis", "hand_l", "hand_r", "foot_l", "foot_r"]:
            if j_id in self.skeleton.joints:
                landmarks[j_id] = self.skeleton.joints[j_id].world_matrix[0:3, 3]
        return landmarks
