"""
Phase 27 Wave 10 — Classical Garment Segmenter.

Replaces hardcoded mask ratio stubs (garment_mask_ratio = 0.35) with deterministic
pixel-dependent segmentation using color disparity, adaptive thresholding, connected
component filtering, and morphological cleanup.
"""

from typing import Tuple, Dict, Any, Optional
import numpy as np
from PIL import Image, ImageFilter

from python.schemas.vision_schemas import BoundingBox, SegmentationResult
from python.vision.segmenter import IGarmentSegmenter
from python.vision.image_decoder import DecodedImage, NormalizedTensor, ImageDecoder, PixelNormalizer
from python.artifacts.artifact_store import ImageArtifact


class ClassicalGarmentSegmenter(IGarmentSegmenter):
    """
    Deterministic classical CV garment segmenter.
    Inspects actual image pixels to isolate garment foreground region.
    """

    def segment(self, artifact: ImageArtifact) -> SegmentationResult:
        decoder = ImageDecoder()
        if hasattr(artifact, "path") and artifact.path:
            decoded = decoder.decode_path(artifact.path)
        else:
            raise ValueError("ImageArtifact has no valid file path for segmentation")
        
        return self.segment_decoded(decoded)

    def segment_decoded(self, decoded: DecodedImage) -> SegmentationResult:
        normalizer = PixelNormalizer()
        norm_tensor = normalizer.normalize(decoded, target_size=(decoded.width, decoded.height), keep_aspect_ratio=False)
        return self.segment_tensor(norm_tensor)

    def segment_tensor(self, tensor: NormalizedTensor) -> SegmentationResult:
        rgb = tensor.data  # float32 array in [0.0, 1.0], shape (H, W, 3)
        h, w, _ = rgb.shape
        total_pixels = h * w

        # 1. Estimate background color from 4 corner margins
        corner_w = max(1, w // 10)
        corner_h = max(1, h // 10)

        c_tl = rgb[:corner_h, :corner_w].mean(axis=(0, 1))
        c_tr = rgb[:corner_h, -corner_w:].mean(axis=(0, 1))
        c_bl = rgb[-corner_h:, :corner_w].mean(axis=(0, 1))
        c_br = rgb[-corner_h:, -corner_w:].mean(axis=(0, 1))

        bg_estimated = (c_tl + c_tr + c_bl + c_br) / 4.0

        # 2. Color distance map from estimated background
        color_diff = np.linalg.norm(rgb - bg_estimated, axis=-1)

        # 3. Dynamic thresholding
        diff_mean = float(color_diff.mean())
        diff_max = float(color_diff.max())
        threshold = max(0.08, diff_mean + (diff_max - diff_mean) * 0.20)

        initial_mask = (color_diff > threshold).astype(np.uint8)

        # 4. Morphological smoothing (PIL MaxFilter / MinFilter for dilation/erosion)
        mask_pil = Image.fromarray((initial_mask * 255).astype(np.uint8), mode="L")

        # Closing (Dilation then Erosion) to bridge small interior gaps
        closed_pil = mask_pil.filter(ImageFilter.MaxFilter(size=5)).filter(ImageFilter.MinFilter(size=5))
        smooth_mask = (np.array(closed_pil, dtype=np.float32) > 128).astype(np.uint8)

        # 5. Connected component extraction (BFS flood fill) to select largest central component
        binary_mask, component_count, largest_component_size = self._extract_largest_central_component(smooth_mask)

        # 6. Compute bounding box from binary_mask
        rows = np.any(binary_mask, axis=1)
        cols = np.any(binary_mask, axis=0)

        if rows.any() and cols.any():
            y_min, y_max = int(np.where(rows)[0][0]), int(np.where(rows)[0][-1])
            x_min, x_max = int(np.where(cols)[0][0]), int(np.where(cols)[0][-1])
            bbox = BoundingBox(
                x=float(x_min),
                y=float(y_min),
                width=float(max(1, x_max - x_min + 1)),
                height=float(max(1, y_max - y_min + 1)),
            )
            garment_pixel_count = int(binary_mask.sum())
        else:
            # Fallback if no foreground detected (e.g., solid background)
            x_min = int(w * 0.15)
            y_min = int(h * 0.05)
            bbox_w = int(w * 0.70)
            bbox_h = int(h * 0.90)
            bbox = BoundingBox(x=float(x_min), y=float(y_min), width=float(bbox_w), height=float(bbox_h))
            binary_mask[y_min : y_min + bbox_h, x_min : x_min + bbox_w] = 1
            garment_pixel_count = int(binary_mask.sum())

        foreground_ratio = round(garment_pixel_count / float(total_pixels), 4)

        # Confidence based on foreground/background contrast
        contrast_metric = min(1.0, float(color_diff[binary_mask > 0].mean() if garment_pixel_count > 0 else 0.5))
        confidence = round(max(0.50, min(0.99, 0.60 + contrast_metric * 0.35)), 2)

        res = SegmentationResult(
            mask_path=None,
            bounding_box=bbox,
            confidence=confidence,
            image_width=w,
            image_height=h,
            garment_pixel_count=garment_pixel_count,
            binary_mask=binary_mask,
            foreground_ratio=foreground_ratio,
            connected_components_count=component_count,
        )

        return res

    def _extract_largest_central_component(self, mask: np.ndarray) -> Tuple[np.ndarray, int, int]:
        h, w = mask.shape
        visited = np.zeros((h, w), dtype=bool)
        labels = np.zeros((h, w), dtype=np.int32)
        current_label = 0
        component_sizes: Dict[int, int] = {}
        component_centroids: Dict[int, Tuple[float, float]] = {}

        # Scan and flood-fill 4-connected components
        for r in range(h):
            for c in range(w):
                if mask[r, c] == 1 and not visited[r, c]:
                    current_label += 1
                    queue = [(r, c)]
                    visited[r, c] = True
                    size = 0
                    sum_r, sum_c = 0, 0

                    while queue:
                        curr_r, curr_c = queue.pop()
                        labels[curr_r, curr_c] = current_label
                        size += 1
                        sum_r += curr_r
                        sum_c += curr_c

                        for dr, dc in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                            nr, nc = curr_r + dr, curr_c + dc
                            if 0 <= nr < h and 0 <= nc < w and mask[nr, nc] == 1 and not visited[nr, nc]:
                                visited[nr, nc] = True
                                queue.append((nr, nc))

                    component_sizes[current_label] = size
                    component_centroids[current_label] = (sum_r / size, sum_c / size)

        if not component_sizes:
            return np.zeros((h, w), dtype=np.uint8), 0, 0

        # Score components by size & distance to image center
        center_r, center_c = h / 2.0, w / 2.0
        diag = np.sqrt(h**2 + w**2)

        best_label = 1
        best_score = -1.0

        for label_id, size in component_sizes.items():
            if size < (h * w * 0.005):  # Ignore tiny noise components
                continue
            cent_r, cent_c = component_centroids[label_id]
            dist_to_center = np.sqrt((cent_r - center_r) ** 2 + (cent_c - center_c) ** 2) / diag
            score = float(size) * (1.0 - 0.5 * dist_to_center)
            if score > best_score:
                best_score = score
                best_label = label_id

        largest_mask = (labels == best_label).astype(np.uint8)
        return largest_mask, current_label, component_sizes.get(best_label, 0)
