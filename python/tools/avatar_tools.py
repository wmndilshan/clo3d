"""
AI Semantic Avatar & Pose Tools.
Enables natural language AI tools to modify body parameters, set poses,
playback animations, and evaluate garment fitting diagnostics.
"""
from typing import Dict, Any, Optional
from python.avatar.avatar_model import AvatarModel, POSE_PRESETS
from python.avatar.animation import AnimationClip, AnimationPlayer, AvatarFitService

_GLOBAL_AVATAR_INSTANCE = AvatarModel()
_GLOBAL_ANIMATION_PLAYER = AnimationPlayer(_GLOBAL_AVATAR_INSTANCE)


def get_global_avatar() -> AvatarModel:
    return _GLOBAL_AVATAR_INSTANCE


def create_avatar(height: float = 1.75, shoulder_width: float = 0.45, chest: float = 0.95) -> Dict[str, Any]:
    global _GLOBAL_AVATAR_INSTANCE, _GLOBAL_ANIMATION_PLAYER
    _GLOBAL_AVATAR_INSTANCE = AvatarModel()
    _GLOBAL_AVATAR_INSTANCE.parameters["height"] = float(height)
    _GLOBAL_AVATAR_INSTANCE.parameters["shoulder_width"] = float(shoulder_width)
    _GLOBAL_AVATAR_INSTANCE.parameters["chest"] = float(chest)
    _GLOBAL_ANIMATION_PLAYER = AnimationPlayer(_GLOBAL_AVATAR_INSTANCE)
    return {
        "status": "SUCCESS",
        "avatar_id": _GLOBAL_AVATAR_INSTANCE.avatar_id,
        "parameters": _GLOBAL_AVATAR_INSTANCE.parameters,
        "pose": _GLOBAL_AVATAR_INSTANCE.current_pose
    }


def set_body_parameter(param_name: str, value: float) -> Dict[str, Any]:
    avatar = get_global_avatar()
    if param_name in avatar.parameters:
        avatar.parameters[param_name] = float(value)
        avatar.revision += 1
        return {"status": "SUCCESS", "parameter": param_name, "value": value}
    return {"status": "ERROR", "message": f"Unknown body parameter {param_name}"}


def set_pose(pose_name: str) -> Dict[str, Any]:
    avatar = get_global_avatar()
    if pose_name not in POSE_PRESETS:
        return {"status": "ERROR", "message": f"Unknown pose preset {pose_name}. Valid presets: {list(POSE_PRESETS.keys())}"}
    avatar.update_pose(pose_name)
    return {"status": "SUCCESS", "current_pose": pose_name, "revision": avatar.revision}


def apply_pose_preset(preset_name: str) -> Dict[str, Any]:
    return set_pose(preset_name)


def inspect_avatar() -> Dict[str, Any]:
    avatar = get_global_avatar()
    return {
        "status": "SUCCESS",
        "avatar_id": avatar.avatar_id,
        "parameters": avatar.parameters,
        "current_pose": avatar.current_pose,
        "revision": avatar.revision,
        "vertex_count": len(avatar.deformed_positions),
        "triangle_count": len(avatar.triangles)
    }


def inspect_body_landmarks() -> Dict[str, Any]:
    avatar = get_global_avatar()
    landmarks = avatar.get_landmarks()
    return {
        "status": "SUCCESS",
        "landmarks": {k: v.tolist() for k, v in landmarks.items()}
    }


def fit_garment_to_avatar(garment_positions: Optional[Any] = None) -> Dict[str, Any]:
    avatar = get_global_avatar()
    import numpy as np
    if garment_positions is None:
        # Default sample garment mesh positions
        garment_positions = avatar.deformed_positions + np.array([0.0, 0.0, 0.02], dtype=np.float32)
    return AvatarFitService.evaluate_fit(np.array(garment_positions), avatar)


def play_animation() -> Dict[str, Any]:
    _GLOBAL_ANIMATION_PLAYER.play()
    return {"status": "SUCCESS", "state": "PLAYING"}


def pause_animation() -> Dict[str, Any]:
    _GLOBAL_ANIMATION_PLAYER.pause()
    return {"status": "SUCCESS", "state": "PAUSED"}


def seek_animation(time_sec: float) -> Dict[str, Any]:
    _GLOBAL_ANIMATION_PLAYER.seek(time_sec)
    return {"status": "SUCCESS", "time_sec": time_sec}
