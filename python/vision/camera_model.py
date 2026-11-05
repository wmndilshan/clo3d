"""
Camera Model & Estimation Module — Phase 6

Provides CameraModel estimation, 3D point projection to 2D image coordinates,
and multi-view camera pose fitting from bounding boxes, landmarks, and body scale.
"""
import math
from typing import List, Tuple, Dict, Optional
from python.schemas.inverse_reconstruction_schemas import CameraModel, ProjectionType
from python.schemas.vision_schemas import BoundingBox, GarmentLandmark


class CameraEstimator:
    """
    Estimates camera distance, orientation, and focal length from garment observations,
    landmarks, and reference body geometry.
    """

    def estimate_camera(
        self,
        bounding_box: BoundingBox,
        landmarks: List[GarmentLandmark],
        view_name: str = "front",
        scale_reference: Optional[float] = None,
    ) -> CameraModel:
        """
        Estimate camera position and properties for a given view.
        """
        # Default human body height reference: ~1.7m
        body_height = scale_reference if scale_reference else 1.7
        bbox_height_ratio = bounding_box.height
        
        # Approximate distance based on object height in viewport vs actual height
        # Assume FOV ~ 45deg (focal length ~ 50mm)
        dist = max(1.0, round(body_height / max(0.1, bbox_height_ratio * 0.8), 2))

        yaw = 0.0
        pitch = 0.0
        roll = 0.0

        if view_name == "back":
            yaw = 180.0
        elif view_name == "side" or view_name == "right":
            yaw = 90.0
        elif view_name == "left":
            yaw = -90.0

        # Refine pitch/yaw slightly if landmark asymmetry indicates perspective tilt
        shoulder_lms = [lm for lm in landmarks if "shoulder" in lm.type.value]
        if len(shoulder_lms) == 2:
            dx = shoulder_lms[1].x - shoulder_lms[0].x
            dy = shoulder_lms[1].y - shoulder_lms[0].y
            tilt_angle = math.degrees(math.atan2(dy, max(1e-4, abs(dx))))
            roll = round(tilt_angle, 2)

        return CameraModel(
            position=[0.0, 1.0, dist if view_name != "back" else -dist],
            orientation=[pitch, yaw, roll],
            focal_length=50.0,
            principal_point=[0.5, 0.5],
            projection_type=ProjectionType.PERSPECTIVE,
            confidence=0.85 if scale_reference else 0.75,
        )

    def project_point(
        self,
        point_3d: List[float],
        camera: CameraModel,
        viewport_size: Tuple[int, int] = (512, 512),
    ) -> Tuple[float, float]:
        """
        Project a 3D point [x, y, z] to 2D normalized image coordinates [0..1, 0..1].
        """
        px, py, pz = point_3d
        cx, cy, cz = camera.position

        # Relative coordinates to camera
        rel_x = px - cx
        rel_y = py - cy
        rel_z = pz - cz

        if camera.projection_type == ProjectionType.ORTHOGRAPHIC:
            norm_x = 0.5 + rel_x / 2.0
            norm_y = 0.5 - rel_y / 2.0
        else:
            # Perspective projection
            f_norm = camera.focal_length / 35.0  # normalized focal scale
            denom = max(0.1, abs(rel_z))
            norm_x = camera.principal_point[0] + (rel_x * f_norm) / denom
            norm_y = camera.principal_point[1] - (rel_y * f_norm) / denom

        norm_x = max(0.0, min(1.0, round(norm_x, 4)))
        norm_y = max(0.0, min(1.0, round(norm_y, 4)))
        return norm_x, norm_y

    def refine_camera(
        self,
        camera: CameraModel,
        observed_bbox: BoundingBox,
        rendered_bbox: BoundingBox,
    ) -> CameraModel:
        """
        Refines camera distance and position to fit rendering to observed bounding box
        without distorting garment geometry parameters.
        """
        refined = camera.model_copy(deep=True)
        if observed_bbox.height > 1e-4 and rendered_bbox.height > 1e-4:
            scale_ratio = rendered_bbox.height / observed_bbox.height
            # Adjust Z distance proportionally
            curr_z = refined.position[2]
            new_z = max(0.5, round(curr_z * scale_ratio, 2))
            refined.position[2] = new_z
        return refined
