"""
Export ZD_ECN procedural motions as SMPL pose clips for the CLO3D desktop app.

Runs the ZD_ECN deterministic motion generator (zd_ecn_motion/generator/motion_generator.py) and ZD_ECN's own
generator->SMPL converter (prompt_motion_app/tools/motion_to_smpl.py: frame reflections, arm base rotations, joint
limits, SMPL leg IK, ground contact) unchanged, then writes one binary clip per action:

    data/motions/zdecn/<name>.smplmotion
        char[8]  magic "SMPLMOT1"
        int32    frame count N
        float32  fps
        float32  aa[N][72]     SMPL local axis-angle (joint 0 = root in ZD_ECN's Z-up world)
        float32  root[N][3]    pelvis position in the Z-up world (metres, feet on z = 0)

The C++ loader (cpp/avatar/SmplMotionClip.h) applies the fixed Z-up -> Y-up display rotation used by the ZD_ECN
renderer. Usage:
    python tools/export_zdecn_motions.py --zdecn <path to ZD_ECN clone> [--out data/motions/zdecn] [--fps 30]
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

import numpy as np

# Each clip is padded with idle so it starts and ends near the rest stance and loops without a pose jump.
CLIPS = {
    "zdecn_walk": [("walk", 3.0, {"speed": 1.0, "step_frequency": 1.8})],
    "zdecn_jump": [("jump", 1.2, {"height": 0.35, "forward_distance": 0.0}), ("land", 0.8, {})],
    "zdecn_squat": [("squat", 2.4, {"depth": 0.6, "hold_duration": 0.4})],
    "zdecn_spin": [("spin", 2.0, {"angle_degrees": 360.0})],
    "zdecn_dance_step": [("dance_step", 3.0, {"cadence": "thei_tha"})],
    "zdecn_dance_mandiya": [("dance_mandiya", 3.0, {})],
    "zdecn_dance_turn": [("dance_turn", 2.5, {"angle_degrees": 360.0})],
    "zdecn_moonwalk": [("moonwalk", 3.0, {"stride": 0.18})],
    "zdecn_pop_hits": [("pop_hits", 3.0, {"tempo_bpm": 117.0})],
    "zdecn_pose_point": [("pose_point", 2.0, {})],
    "zdecn_toe_stand": [("toe_stand", 2.0, {})],
}


def build_plan(phases, fps):
    plan_phases = [{"phase_id": 0, "action": "idle", "duration": 0.6, "parameters": {}}]
    for action, duration, params in phases:
        plan_phases.append({"phase_id": len(plan_phases), "action": action, "duration": duration, "parameters": params})
    plan_phases.append({"phase_id": len(plan_phases), "action": "idle", "duration": 0.8, "parameters": {}})
    return {"target_fps": fps, "phases": plan_phases}


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--zdecn", type=Path, required=True)
    parser.add_argument("--out", type=Path, default=Path(__file__).resolve().parents[1] / "data/motions/zdecn")
    parser.add_argument("--fps", type=int, default=30)
    args = parser.parse_args()

    repo = args.zdecn.resolve()
    sys.path.insert(0, str(repo))
    sys.path.insert(0, str(repo / "prompt_motion_app/tools"))
    from zd_ecn_motion.generator.motion_generator import DeterministicMotionGenerator  # noqa: E402
    import motion_to_smpl  # noqa: E402

    smpl_rest = motion_to_smpl.load_smpl_rest()
    args.out.mkdir(parents=True, exist_ok=True)
    generator = DeterministicMotionGenerator()
    for name, phases in CLIPS.items():
        motion = generator.generate(build_plan(phases, args.fps))
        smpl = motion_to_smpl.convert(motion, smpl_rest)
        aa = np.ascontiguousarray(smpl["aa"], dtype=np.float32)
        # convert() returns trans = pelvis - J0 (offset added to LBS output); store the pelvis position itself.
        root = np.ascontiguousarray(smpl["trans"] + smpl_rest[1][0], dtype=np.float32)
        n = aa.shape[0]
        with open(args.out / f"{name}.smplmotion", "wb") as f:
            f.write(b"SMPLMOT1")
            f.write(struct.pack("<if", n, float(args.fps)))
            f.write(aa.tobytes())
            f.write(root.tobytes())
        print(f"{name}: {n} frames ({n / args.fps:.2f} s)")
    # Clip list read by the C++ loader (avoids directory enumeration in the app).
    (args.out / "index.txt").write_text("".join(f"{name}.smplmotion\n" for name in CLIPS), encoding="ascii")


if __name__ == "__main__":
    main()
