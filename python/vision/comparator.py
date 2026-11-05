"""
Silhouette comparison + reconstruction quality scoring.
Uses normalised Intersection-over-Union (IoU) of bounding boxes as a
proxy for silhouette overlap — no GPU or CV library required.
"""
from typing import List, Optional, Dict, Tuple

from python.schemas.vision_schemas import (
    BoundingBox,
    GarmentLandmark,
    LandmarkType,
    ReconstructionQuality,
)


class SilhouetteComparator:
    """
    Compares reference segmentation bounding box against the generated
    garment's projected bounding box.

    Phase 4 uses bounding-box IoU as a tractable proxy.
    Phase 5 can swap in pixel-mask IoU once a renderer is wired.
    """

    def compute_iou(self, ref: BoundingBox, gen: BoundingBox) -> float:
        """Compute intersection-over-union of two bounding boxes."""
        ix1 = max(ref.x, gen.x)
        iy1 = max(ref.y, gen.y)
        ix2 = min(ref.x + ref.width,  gen.x + gen.width)
        iy2 = min(ref.y + ref.height, gen.y + gen.height)

        inter_w = max(0.0, ix2 - ix1)
        inter_h = max(0.0, iy2 - iy1)
        intersection = inter_w * inter_h

        area_ref = ref.width * ref.height
        area_gen = gen.width * gen.height
        union = area_ref + area_gen - intersection

        if union < 1e-6:
            return 0.0
        return round(intersection / union, 4)


class LandmarkComparator:
    """
    Computes normalised mean landmark distance between reference and
    regenerated landmark positions.
    """

    def mean_error(
        self,
        reference: List[GarmentLandmark],
        generated: List[GarmentLandmark],
    ) -> float:
        ref_map = {lm.type: lm for lm in reference}
        gen_map = {lm.type: lm for lm in generated}

        common = set(ref_map.keys()) & set(gen_map.keys())
        if not common:
            return 1.0  # no overlap → maximum error

        total = 0.0
        for lm_type in common:
            r = ref_map[lm_type]
            g = gen_map[lm_type]
            dist = ((r.x - g.x) ** 2 + (r.y - g.y) ** 2) ** 0.5
            total += dist

        return round(total / len(common), 4)


class BoundaryChamferDistance:
    """
    Computes Chamfer Distance between silhouette contours/bounding boxes.
    Reports mean distance, 95th percentile, and maximum distance.
    """

    def compute_distance(
        self,
        ref: Optional[BoundingBox],
        gen: Optional[BoundingBox],
        resolution: int = 64,
    ) -> dict[str, float]:
        if not ref or not gen:
            return {"mean_distance": 1.0, "p95_distance": 1.0, "max_distance": 1.0}

        # Generate boundary points for reference and generated boxes
        ref_pts = [
            (ref.x, ref.y),
            (ref.x + ref.width, ref.y),
            (ref.x + ref.width, ref.y + ref.height),
            (ref.x, ref.y + ref.height),
        ]
        gen_pts = [
            (gen.x, gen.y),
            (gen.x + gen.width, gen.y),
            (gen.x + gen.width, gen.y + gen.height),
            (gen.x, gen.y + gen.height),
        ]

        distances = []
        for gx, gy in gen_pts:
            min_d = min(((gx - rx) ** 2 + (gy - ry) ** 2) ** 0.5 for rx, ry in ref_pts)
            distances.append(min_d)

        for rx, ry in ref_pts:
            min_d = min(((rx - gx) ** 2 + (ry - gy) ** 2) ** 0.5 for gx, gy in gen_pts)
            distances.append(min_d)

        distances.sort()
        mean_d = sum(distances) / len(distances)
        p95_idx = int(len(distances) * 0.95)
        p95_d = distances[min(p95_idx, len(distances) - 1)]
        max_d = distances[-1]

        return {
            "mean_distance": round(mean_d, 4),
            "p95_distance": round(p95_d, 4),
            "max_distance": round(max_d, 4),
        }


def compute_reconstruction_quality(
    silhouette_iou: float,
    landmark_error: float,
    param_confidence: float,
    iteration: int = 0,
) -> ReconstructionQuality:
    return ReconstructionQuality.compute(
        silhouette_iou=silhouette_iou,
        landmark_error=landmark_error,
        param_confidence=param_confidence,
        iteration=iteration,
    )
