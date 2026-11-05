"""
Phase 22 — Multimodal Training Pairs.
Defines cross-modal pair types for foundation model training.

Engineering Rule: MODEL PREDICTIONS ARE NOT MEASUREMENTS.
Uncertainty must remain explicit, especially for material parameter prediction.
"""
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Any


@dataclass
class ImagePatternPair:
    """image → pattern parameters."""
    pair_id: str
    sample_id: str
    image_ref: str
    pattern_params: Dict[str, float]         # e.g. length_cm, width_cm, ease_chest
    confidence: float = 1.0
    source: str = "annotation"               # annotation, production, agent


@dataclass
class SketchPatternPair:
    """sketch → construction graph."""
    pair_id: str
    sample_id: str
    sketch_ref: str
    construction_graph_ref: str
    component_labels: List[str] = field(default_factory=list)
    seam_labels: List[str] = field(default_factory=list)
    confidence: float = 1.0


@dataclass
class TextPatternPair:
    """text description → garment parameters."""
    pair_id: str
    sample_id: str
    text_description: str
    garment_type: str
    pattern_params: Dict[str, float]
    ambiguity_score: float = 0.0             # how ambiguous is the text?


@dataclass
class Image3DPair:
    """image → 3D reconstruction."""
    pair_id: str
    sample_id: str
    image_ref: str
    mesh_3d_ref: str
    view_count: int = 1
    reconstruction_confidence: float = 1.0


@dataclass
class Pattern3DPair:
    """pattern → drape representation."""
    pair_id: str
    sample_id: str
    pattern_ref: str
    simulation_ref: str
    material_params: Dict[str, float] = field(default_factory=dict)
    drape_quality_score: float = 1.0


@dataclass
class GarmentConstructionPair:
    """garment image → construction graph."""
    pair_id: str
    sample_id: str
    image_ref: str
    construction_graph_ref: str
    garment_type: str = "UNKNOWN"
    component_count: int = 0


@dataclass
class MaterialLearningPair:
    """
    visual material cues ↔ physical material parameters.
    Physical parameters carry explicit uncertainty — MODEL PREDICTIONS ARE NOT MEASUREMENTS.
    """
    pair_id: str
    sample_id: str
    image_ref: str
    material_name: str
    visual_cues: Dict[str, Any]              # color, texture, gloss, roughness
    physical_params: Dict[str, float]        # bending_stiffness, stretch_stiffness, density
    physical_params_uncertainty: Dict[str, float] = field(default_factory=dict)   # explicit uncertainty
    measured: bool = False                   # True only if physically measured, not predicted


@dataclass
class FitLearningPair:
    """pattern + avatar + simulation → fit diagnostics."""
    pair_id: str
    sample_id: str
    pattern_ref: str
    avatar_ref: str
    simulation_ref: str
    fit_diagnostics: Dict[str, Any]          # ease_actual, penetration_mm, tension_map_ref
    avatar_measurements: Dict[str, float] = field(default_factory=dict)
    human_validated: bool = False
