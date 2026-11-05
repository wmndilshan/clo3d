"""
Multimodal Feature Set Model.
Holds normalized visual features, landmarks, semantic components, text features, and material cues.
"""
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Any
from python.multimodal.vision import Landmark, DetectedComponent


@dataclass
class MultimodalFeatureSet:
    observation_id: str
    view_type: str
    landmarks: List[Landmark] = field(default_factory=list)
    components: List[DetectedComponent] = field(default_factory=list)
    material_cues: Dict[str, Any] = field(default_factory=dict)
    colors: Dict[str, List[float]] = field(default_factory=dict)
    text_prompts: List[str] = field(default_factory=list)
