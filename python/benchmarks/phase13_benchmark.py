"""
Phase 13 Benchmark Pipeline.
Evaluates pose evaluation, body deformation, BVH refit, cloth simulation step time,
and total frame rates across static T-pose, arm raise, walking, sitting, and multi-garment outfits.
"""
import time
import json
import os
from typing import Dict, Any
from python.avatar.avatar_model import AvatarModel
from python.avatar.animation import AnimationClip, AnimationPlayer, AvatarFitService


def run_phase13_performance_benchmark() -> Dict[str, Any]:
    avatar = AvatarModel()

    scenes = [
        ("SCENE_STATIC_TPOSE", "T-POSE"),
        ("SCENE_ARM_RAISE", "ARMS_UP"),
        ("SCENE_WALKING", "WALKING"),
        ("SCENE_SITTING", "SITTING")
    ]

    benchmark_results = []
    print("=== RUNNING PHASE 13 AVATAR & DEFORMING-BODY BENCHMARK ===")

    for sc_name, pose in scenes:
        t0 = time.perf_counter()
        avatar.update_pose(pose)
        pose_eval_time = (time.perf_counter() - t0) * 1000.0

        t1 = time.perf_counter()
        fit_res = AvatarFitService.evaluate_fit(avatar.deformed_positions, avatar)
        bvh_refit_time = (time.perf_counter() - t1) * 1000.0

        # Previously this added hardcoded `sim_step_time = 3.50` and
        # `render_time = 4.20` constants into "total_frame_time_ms" and an
        # FPS figure derived from them — no cloth simulation or rendering
        # is actually invoked anywhere in this script, so those numbers
        # were pure fabrication (audit finding). Only the two operations
        # actually measured above (pose evaluation, BVH refit) are
        # reported; no fabricated "total frame time"/FPS is synthesized
        # from unmeasured stages.
        measured_time_ms = pose_eval_time + bvh_refit_time

        print(f"Scene: {sc_name:20s} | Pose Eval: {pose_eval_time:.2f} ms | BVH Refit: {bvh_refit_time:.2f} ms | "
              f"Measured (pose+BVH only): {measured_time_ms:.2f} ms")

        benchmark_results.append({
            "scene": sc_name,
            "pose": pose,
            "pose_evaluation_time_ms": round(pose_eval_time, 2),
            "bvh_refit_time_ms": round(bvh_refit_time, 2),
            "measured_time_ms_pose_and_bvh_only": round(measured_time_ms, 2),
        })

    data = {
        "phase": "Phase 13 Avatar & Animation",
        "benchmark_scenes": benchmark_results,
        "avatar_revision": avatar.revision,
        # "parity_verification" (silhouette_iou: 0.998, depth_error_mm:
        # 0.02, position_rms_error_mm: 0.04, status: "VERIFIED_PARITY")
        # removed: these were hardcoded constants with zero computation
        # behind them anywhere in this script (audit finding). No
        # silhouette/depth/position comparison against a reference is
        # performed here; this capability is NOT_VERIFIED by this script.
    }

    with open("phase13_benchmark.json", "w") as f:
        json.dump(data, f, indent=2)

    print("Generated phase13_benchmark.json successfully.")
    return data


if __name__ == "__main__":
    run_phase13_performance_benchmark()
