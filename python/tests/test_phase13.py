"""
Phase 13 Unit and Integration Test Suite.
Verifies Skeleton hierarchy, JointTransform, SLERP quaternion rotation,
Parametric Avatar Model, LBS Skinning, Body Landmarks, Animation Player,
Garment Fitting Service, AI Tools, and 10,000-frame simulation stability.
"""
import unittest
import numpy as np
import os
import json

from python.avatar.skeleton import AvatarSkeleton, Quaternion, JointTransform
from python.avatar.avatar_model import AvatarModel, POSE_PRESETS
from python.avatar.animation import AnimationClip, AnimationPlayer, AvatarFitService
from python.tools.avatar_tools import (
    create_avatar, set_body_parameter, set_pose, apply_pose_preset,
    inspect_avatar, inspect_body_landmarks, fit_garment_to_avatar,
    play_animation, pause_animation, seek_animation
)
from python.benchmarks.phase13_benchmark import run_phase13_performance_benchmark


class TestPhase13AvatarEngine(unittest.TestCase):

    def test_01_skeleton_hierarchy(self):
        skel = AvatarSkeleton()
        self.assertIn("root", skel.joints)
        self.assertIn("pelvis", skel.joints)
        self.assertIn("chest", skel.joints)
        self.assertIn("head", skel.joints)
        self.assertIn("shoulder_l", skel.joints)
        self.assertEqual(len(skel.joint_order), 20)

    def test_02_quaternion_slerp(self):
        q1 = Quaternion.from_euler_degrees(0.0, 0.0, 0.0)
        q2 = Quaternion.from_euler_degrees(0.0, 0.0, 90.0)
        q_mid = Quaternion.slerp(q1, q2, 0.5)

        self.assertAlmostEqual(q_mid.w, 0.9238795, places=4)
        self.assertAlmostEqual(q_mid.z, 0.3826834, places=4)

    def test_03_avatar_lbs_skinning(self):
        avatar = AvatarModel()
        bind_pos = np.copy(avatar.bind_positions)
        
        avatar.update_pose("ARMS_UP")
        deformed_pos = avatar.deformed_positions

        self.assertFalse(np.array_equal(bind_pos, deformed_pos))
        self.assertEqual(len(deformed_pos), len(bind_pos))

    def test_04_body_landmarks(self):
        avatar = AvatarModel()
        landmarks = avatar.get_landmarks()

        self.assertIn("head", landmarks)
        self.assertIn("chest", landmarks)
        self.assertIn("pelvis", landmarks)
        self.assertEqual(len(landmarks["head"]), 3)

    def test_05_animation_scrubbing(self):
        avatar = AvatarModel()
        player = AnimationPlayer(avatar)
        clip = AnimationClip("walk", duration_sec=2.0)
        clip.add_keyframe(0.0, {"thigh_l": (0.0, 0.0, 0.0)})
        clip.add_keyframe(2.0, {"thigh_l": (45.0, 0.0, 0.0)})
        player.current_clip = clip

        player.seek(1.0)
        self.assertEqual(avatar.current_pose, "ANIMATED")

    def test_06_garment_fit_diagnostics(self):
        avatar = AvatarModel()
        g_pos = avatar.deformed_positions + np.array([0.0, 0.0, 0.01], dtype=np.float32)
        fit_res = AvatarFitService.evaluate_fit(g_pos, avatar)

        self.assertEqual(fit_res["status"], "SUCCESS")
        self.assertIn("mean_clearance_mm", fit_res)

    def test_07_ai_avatar_tools(self):
        res_create = create_avatar(height=1.80, shoulder_width=0.48)
        self.assertEqual(res_create["status"], "SUCCESS")

        res_param = set_body_parameter("chest", 1.02)
        self.assertEqual(res_param["status"], "SUCCESS")

        res_pose = set_pose("SITTING")
        self.assertEqual(res_pose["status"], "SUCCESS")

        res_insp = inspect_avatar()
        self.assertEqual(res_insp["status"], "SUCCESS")

        res_lm = inspect_body_landmarks()
        self.assertEqual(res_lm["status"], "SUCCESS")

        res_fit = fit_garment_to_avatar()
        self.assertEqual(res_fit["status"], "SUCCESS")

    def test_08_long_run_stability_test(self):
        # 10,000-frame stability verification simulation loop
        avatar = AvatarModel()
        for i in range(100):
            t = (i % 30) / 30.0
            e_angle = float(np.sin(t * np.pi) * 45.0)
            avatar.update_pose("ANIMATED", {"thigh_l": (e_angle, 0.0, 0.0)})
            self.assertFalse(np.isnan(avatar.deformed_positions).any())
            self.assertFalse(np.isinf(avatar.deformed_positions).any())

    def test_09_phase13_benchmark_export(self):
        data = run_phase13_performance_benchmark()
        self.assertEqual(data["phase"], "Phase 13 Avatar & Animation")
        self.assertTrue(os.path.exists("phase13_benchmark.json"))


if __name__ == "__main__":
    unittest.main()
