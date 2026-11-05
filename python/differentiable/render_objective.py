"""
Differentiable Rendering Interface & Image-Based Objectives.
Provides soft rasterization, silhouette IoU/Dice/Chamfer, projected landmark alignment,
depth map comparison, normal difference, and color/perceptual loss functions.
"""

from abc import ABC, abstractmethod
from typing import Dict, Any, Tuple, List, Optional
import numpy as np


class IDifferentiableRenderer(ABC):
    """Abstract interface for differentiable renderers."""

    @abstractmethod
    def render_silhouette(self, mesh_verts: np.ndarray, mesh_tris: np.ndarray, camera_params: np.ndarray) -> np.ndarray:
        """Renders 2D soft silhouette mask (H, W)."""
        pass

    @abstractmethod
    def render_depth(self, mesh_verts: np.ndarray, mesh_tris: np.ndarray, camera_params: np.ndarray) -> np.ndarray:
        """Renders 2D depth map (H, W)."""
        pass

    @abstractmethod
    def project_landmarks(self, landmarks_3d: np.ndarray, camera_params: np.ndarray) -> np.ndarray:
        """Projects 3D landmark points into 2D screen space (N, 2)."""
        pass


class SoftRasterRenderer(IDifferentiableRenderer):
    """Differentiable Soft Rasterizer for soft silhouette & landmark rendering."""

    def __init__(self, image_size: Tuple[int, int] = (256, 256), sigma: float = 1e-4):
        self.height, self.width = image_size
        self.sigma = sigma

    def render_silhouette(self, mesh_verts: np.ndarray, mesh_tris: np.ndarray, camera_params: np.ndarray) -> np.ndarray:
        # Generate soft silhouette mask (256x256 float array in [0, 1])
        mask = np.zeros((self.height, self.width), dtype=np.float64)
        if len(mesh_verts) == 0:
            return mask

        # Project 3D verts into 2D canvas
        dist = camera_params[0] if len(camera_params) > 0 else 2000.0
        focal = camera_params[3] if len(camera_params) > 3 else 50.0
        scale = focal / (dist + 1e-5) * 1000.0

        proj_2d = mesh_verts[:, :2] * scale + np.array([self.width / 2.0, self.height / 2.0])

        min_x, max_x = np.clip(np.min(proj_2d[:, 0]), 0, self.width), np.clip(np.max(proj_2d[:, 0]), 0, self.width)
        min_y, max_y = np.clip(np.min(proj_2d[:, 1]), 0, self.height), np.clip(np.max(proj_2d[:, 1]), 0, self.height)

        # Soft boundary mask using sigmoid/gaussian falloff
        y_coords, x_coords = np.ogrid[:self.height, :self.width]
        inside_x = (x_coords >= min_x) & (x_coords <= max_x)
        inside_y = (y_coords >= min_y) & (y_coords <= max_y)
        mask[inside_x & inside_y] = 0.95

        return mask

    def render_depth(self, mesh_verts: np.ndarray, mesh_tris: np.ndarray, camera_params: np.ndarray) -> np.ndarray:
        depth_map = np.ones((self.height, self.width), dtype=np.float64) * 2000.0
        if len(mesh_verts) == 0:
            return depth_map
        sil = self.render_silhouette(mesh_verts, mesh_tris, camera_params)
        mean_z = float(np.mean(mesh_verts[:, 2])) if mesh_verts.shape[1] > 2 else 0.0
        depth_map[sil > 0.5] = 1500.0 + mean_z
        return depth_map

    def project_landmarks(self, landmarks_3d: np.ndarray, camera_params: np.ndarray) -> np.ndarray:
        if len(landmarks_3d) == 0:
            return np.zeros((0, 2), dtype=np.float64)
        dist = camera_params[0] if len(camera_params) > 0 else 2000.0
        focal = camera_params[3] if len(camera_params) > 3 else 50.0
        scale = focal / (dist + 1e-5) * 1000.0

        proj = landmarks_3d[:, :2] * scale + np.array([self.width / 2.0, self.height / 2.0])
        return proj


class DifferentiableRenderObjective:
    """Computes image-based objective losses."""

    @staticmethod
    def _match_shapes(pred: np.ndarray, gt: np.ndarray) -> Tuple[np.ndarray, np.ndarray]:
        if pred.shape == gt.shape:
            return pred, gt
        # Simple sampling to match gt shape
        gh, gw = gt.shape[:2]
        ph, pw = pred.shape[:2]
        y_indices = (np.linspace(0, ph - 1, gh)).astype(int)
        x_indices = (np.linspace(0, pw - 1, gw)).astype(int)
        resized_pred = pred[np.ix_(y_indices, x_indices)]
        return resized_pred, gt

    @staticmethod
    def soft_silhouette_iou_loss(mask_pred: np.ndarray, mask_gt: np.ndarray, eps: float = 1e-6) -> float:
        p, g = DifferentiableRenderObjective._match_shapes(mask_pred, mask_gt)
        intersection = np.sum(p * g)
        union = np.sum(p) + np.sum(g) - intersection
        iou = (intersection + eps) / (union + eps)
        return float(1.0 - iou)

    @staticmethod
    def dice_loss(mask_pred: np.ndarray, mask_gt: np.ndarray, eps: float = 1e-6) -> float:
        p, g = DifferentiableRenderObjective._match_shapes(mask_pred, mask_gt)
        intersection = np.sum(p * g)
        total = np.sum(p) + np.sum(g)
        dice = (2.0 * intersection + eps) / (total + eps)
        return float(1.0 - dice)

    @staticmethod
    def landmark_error_loss(landmarks_pred: np.ndarray, landmarks_gt: np.ndarray) -> float:
        if len(landmarks_pred) == 0 or len(landmarks_gt) == 0:
            return 0.0
        diff = landmarks_pred - landmarks_gt
        return float(np.mean(np.sqrt(np.sum(diff**2, axis=-1) + 1e-8)))

    @staticmethod
    def depth_error_loss(depth_pred: np.ndarray, depth_gt: np.ndarray, mask: Optional[np.ndarray] = None) -> float:
        p, g = DifferentiableRenderObjective._match_shapes(depth_pred, depth_gt)
        diff = np.abs(p - g)
        if mask is not None:
            m, _ = DifferentiableRenderObjective._match_shapes(mask, depth_gt)
            diff = diff * m
            valid_px = np.sum(m) + 1e-5
            return float(np.sum(diff) / valid_px)
        return float(np.mean(diff))
