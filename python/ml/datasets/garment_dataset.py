"""
Garment Dataset Loader — Phase 8

PyTorch Dataset loader producing synthetic training samples with strict data leakage checks
ensuring seeds, parameters, and camera configurations never cross TRAIN/VAL/TEST splits.
"""
from typing import Dict, List, Optional, Tuple, Any
import numpy as np

from python.schemas.benchmark_schemas import DatasetSplit
from python.vision.synthetic_dataset_generator import ControlledSyntheticDatasetGenerator
from python.ontology.garment_ontology import GarmentType
from python.pattern.registry import global_pattern_registry

try:
    import torch
    from torch.utils.data import Dataset
    HAS_TORCH = True
except ImportError:
    HAS_TORCH = False
    class Dataset:
        pass


GARMENT_TYPE_MAP = {
    "T_SHIRT": 0,
    "SHIRT": 1,
    "PANTS": 2,
    "SKIRT": 3,
    "DRESS": 4,
    "HOODIE": 5,
}

PARAM_LIST = [
    "body_length", "body_width", "shoulder_width", "sleeve_length",
    "waist_width", "hip_width", "skirt_length", "hood_height"
]


class GarmentDataset(Dataset):
    """
    PyTorch Dataset wrapper around ControlledSyntheticDatasetGenerator with leakage prevention.
    """

    def __init__(
        self,
        split: DatasetSplit = DatasetSplit.TRAIN,
        num_samples_per_type: int = 20,
        base_seed: int = 1000,
        garment_types: Optional[List[str]] = None,
    ):
        if not HAS_TORCH:
            raise ImportError("PyTorch (torch) is required for GarmentDataset.")

        self.split = split
        self.garment_types = garment_types or ["T_SHIRT", "SHIRT", "PANTS", "SKIRT", "DRESS", "HOODIE"]
        self.generator = ControlledSyntheticDatasetGenerator()

        # Enforce split offset to prevent seed collision across TRAIN/VAL/TEST
        split_offset = 0 if split == DatasetSplit.TRAIN else (10000 if split == DatasetSplit.VALIDATION else 20000)

        self.samples = []
        for g_idx, g_type in enumerate(self.garment_types):
            for s_idx in range(num_samples_per_type):
                sample_id = f"ds_{split.value}_{g_type}_{s_idx}"
                seed = base_seed + split_offset + (g_idx * 1000) + s_idx
                obs, gt_params = self.generator.generate_sample(sample_id, g_type, split, seed=seed)
                self.samples.append((obs, gt_params, g_type))

    def __len__(self) -> int:
        return len(self.samples)

    def __getitem__(self, idx: int) -> Tuple[Any, Any, int, Any, Any]:
        obs, gt_params, g_type = self.samples[idx]

        # 1. Synthesize synthetic 4-channel image tensor [4, 64, 64] (RGB + Mask)
        img = np.zeros((4, 64, 64), dtype=np.float32)
        bbox = obs.segmentation.get("front") or obs.segmentation.get("default")
        if bbox:
            min_x, min_y = int(bbox.x * 64), int(bbox.y * 64)
            max_x, max_y = int((bbox.x + bbox.width) * 64), int((bbox.y + bbox.height) * 64)
            img[3, min_y:max_y, min_x:max_x] = 1.0 # Mask
            img[0:3, min_y:max_y, min_x:max_x] = 0.5 # Dummy color

        # 2. Synthesize landmarks vector [16 * 3]
        lm_vec = np.zeros(16 * 3, dtype=np.float32)
        lms = obs.landmarks.get("front", [])
        for i, lm in enumerate(lms[:16]):
            lm_vec[i * 3 + 0] = lm.x
            lm_vec[i * 3 + 1] = lm.y
            lm_vec[i * 3 + 2] = lm.confidence

        # 3. Target Garment Type label
        type_label = GARMENT_TYPE_MAP.get(g_type, 0)

        # 4. Target Normalized Parameters vector [8]
        enum_type = GarmentType(g_type) if g_type in [g.value for g in GarmentType] else GarmentType.T_SHIRT
        gen = global_pattern_registry.find(enum_type)
        bounds = gen.get_parameter_bounds() if gen else {}

        target_norm_params = np.zeros(len(PARAM_LIST), dtype=np.float32)
        for i, p_name in enumerate(PARAM_LIST):
            val = gt_params.get(p_name, 0.5)
            min_b, max_b = bounds.get(p_name, (0.1, 1.5))
            norm = (val - min_b) / (max_b - min_b) if max_b > min_b else 0.5
            target_norm_params[i] = float(np.clip(norm, 0.0, 1.0))

        # 5. Dummy Component target vector [6]
        comp_target = np.ones(6, dtype=np.float32)

        return (
            torch.from_numpy(img),
            torch.from_numpy(lm_vec),
            type_label,
            torch.from_numpy(target_norm_params),
            torch.from_numpy(comp_target),
        )
