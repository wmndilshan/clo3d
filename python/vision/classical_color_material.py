"""
Phase 27 Wave 10 — Classical Color & Material Cues Extraction from Image Pixels.

Replaces string matching ("denim" in filename) with pixel-level histogram binning,
dominant RGB color extraction, mean/median RGB analysis, and edge/texture variance measurement.
"""

from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Any, Optional
import numpy as np

from python.vision.image_decoder import NormalizedTensor


@dataclass
class ObservedColorPalette:
    dominant_rgb: List[Tuple[float, float, float]]  # List of RGB tuples in [0.0, 1.0]
    mean_rgb: Tuple[float, float, float]
    median_rgb: Tuple[float, float, float]
    primary_color_name: str
    color_histogram_8bin: List[float]  # Flattened 8x8x8 bin histogram normalized to sum to 1.0
    evidence_source: str = "OBSERVED"


@dataclass
class ObservedMaterialCues:
    luminance_variance: float
    edge_density: float
    highlight_ratio: float
    color_uniformity: float
    estimated_texture_roughness: float
    evidence_source: str = "OBSERVED"
    metadata: Dict[str, Any] = field(default_factory=dict)


class ClassicalColorMaterialExtractor:
    """
    Extracts dominant color palette and texture/material cues directly from normalized pixel arrays.
    """

    COLOR_NAMES = {
        "RED": (1.0, 0.0, 0.0),
        "GREEN": (0.0, 1.0, 0.0),
        "BLUE": (0.0, 0.0, 1.0),
        "YELLOW": (1.0, 1.0, 0.0),
        "CYAN": (0.0, 1.0, 1.0),
        "MAGENTA": (1.0, 0.0, 1.0),
        "BLACK": (0.0, 0.0, 0.0),
        "WHITE": (1.0, 1.0, 1.0),
        "GREY": (0.5, 0.5, 0.5),
        "PURPLE": (0.5, 0.0, 0.5),
    }

    def extract_colors(
        self,
        tensor: NormalizedTensor,
        binary_mask: np.ndarray,
    ) -> ObservedColorPalette:
        rgb = tensor.data  # shape (H, W, 3) float32 [0.0, 1.0]
        fg_pixels = rgb[binary_mask > 0]

        if len(fg_pixels) == 0:
            mean_rgb = (0.5, 0.5, 0.5)
            median_rgb = (0.5, 0.5, 0.5)
            primary_name = "GREY"
            dom_colors = [mean_rgb]
            hist_norm = [0.0] * 512
        else:
            mean_rgb = tuple(float(c) for c in fg_pixels.mean(axis=0))
            median_rgb = tuple(float(c) for c in np.median(fg_pixels, axis=0))

            # Quantize foreground pixels into 8x8x8 RGB histogram
            hist, _ = np.histogramdd(fg_pixels, bins=(8, 8, 8), range=((0.0, 1.0), (0.0, 1.0), (0.0, 1.0)))
            hist_flat = hist.flatten()
            hist_sum = hist_flat.sum()
            hist_norm = (hist_flat / max(1.0, hist_sum)).tolist()

            # Top 3 histogram bin centers as dominant colors
            top_bin_indices = np.argsort(hist_flat)[::-1][:3]
            dom_colors = []
            for idx in top_bin_indices:
                r_bin, g_bin, b_bin = np.unravel_index(idx, (8, 8, 8))
                r_c = (r_bin + 0.5) / 8.0
                g_c = (g_bin + 0.5) / 8.0
                b_c = (b_bin + 0.5) / 8.0
                dom_colors.append((float(r_c), float(g_c), float(b_c)))

            primary_name = self._nearest_color_name(mean_rgb)

        return ObservedColorPalette(
            dominant_rgb=dom_colors,
            mean_rgb=mean_rgb,
            median_rgb=median_rgb,
            primary_color_name=primary_name,
            color_histogram_8bin=hist_norm,
            evidence_source="OBSERVED",
        )

    def extract_material_cues(
        self,
        tensor: NormalizedTensor,
        binary_mask: np.ndarray,
    ) -> ObservedMaterialCues:
        rgb = tensor.data
        h, w, _ = rgb.shape

        lum = 0.299 * rgb[:, :, 0] + 0.587 * rgb[:, :, 1] + 0.114 * rgb[:, :, 2]
        fg_lum = lum[binary_mask > 0]

        if len(fg_lum) == 0:
            return ObservedMaterialCues(
                luminance_variance=0.0,
                edge_density=0.0,
                highlight_ratio=0.0,
                color_uniformity=1.0,
                estimated_texture_roughness=0.0,
                evidence_source="OBSERVED",
            )

        lum_var = float(np.var(fg_lum))
        color_unif = max(0.0, 1.0 - lum_var * 5.0)

        # 2D Finite Difference Gradient energy for edge/texture density
        dx = np.abs(np.diff(lum, axis=1, prepend=lum[:, :1]))
        dy = np.abs(np.diff(lum, axis=0, prepend=lum[:1, :]))
        grad_mag = np.sqrt(dx**2 + dy**2)
        fg_grad = grad_mag[binary_mask > 0]
        edge_density = float((fg_grad > 0.05).mean()) if len(fg_grad) > 0 else 0.0

        # Highlights (specular reflection regions > 0.90 luminance)
        highlight_ratio = float((fg_lum > 0.90).mean()) if len(fg_lum) > 0 else 0.0

        # Texture roughness score combining luminance variance & edge density
        roughness = min(1.0, lum_var * 4.0 + edge_density * 0.60)

        return ObservedMaterialCues(
            luminance_variance=round(lum_var, 5),
            edge_density=round(edge_density, 4),
            highlight_ratio=round(highlight_ratio, 4),
            color_uniformity=round(color_unif, 4),
            estimated_texture_roughness=round(roughness, 4),
            evidence_source="OBSERVED",
        )

    def _nearest_color_name(self, rgb: Tuple[float, float, float]) -> str:
        r, g, b = rgb
        best_name = "GREY"
        min_dist = 999.0
        for name, (cr, cg, cb) in self.COLOR_NAMES.items():
            dist = (r - cr) ** 2 + (g - cg) ** 2 + (b - cb) ** 2
            if dist < min_dist:
                min_dist = dist
                best_name = name
        return best_name
