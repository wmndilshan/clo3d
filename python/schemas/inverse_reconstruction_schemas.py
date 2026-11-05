"""
Inverse Pattern Reconstruction Schemas — Phase 6

Data models for reference observations, camera estimation, pattern hypotheses,
reconstruction objectives, sewability scoring, simulation diagnostics, and final results.
"""
from enum import Enum
from typing import Any, Dict, List, Optional
from pydantic import BaseModel, Field

from python.ontology.garment_ontology import GarmentFamily, GarmentType, ComponentSpecification, ConstructionGraph
from python.schemas.vision_schemas import BoundingBox, GarmentLandmark, MaterialEstimate


class ProjectionType(str, Enum):
    PERSPECTIVE = "perspective"
    ORTHOGRAPHIC = "orthographic"


class OptimizationSpeedMode(str, Enum):
    FAST = "fast"
    MEDIUM = "medium"
    ACCURATE = "accurate"


class CameraModel(BaseModel):
    position: List[float] = Field(default_factory=lambda: [0.0, 1.0, 2.5], description="[x, y, z] camera position in meters")
    orientation: List[float] = Field(default_factory=lambda: [0.0, 0.0, 0.0], description="Euler angles [pitch, yaw, roll] in degrees")
    focal_length: float = Field(default=50.0, description="Focal length in mm")
    principal_point: List[float] = Field(default_factory=lambda: [0.5, 0.5], description="Normalized principal point [cx, cy]")
    projection_type: ProjectionType = ProjectionType.PERSPECTIVE
    confidence: float = Field(default=0.85, ge=0.0, le=1.0)


class ReferenceGarmentObservation(BaseModel):
    observation_id: str
    image_artifact_ids: Dict[str, str] = Field(default_factory=dict, description="View name -> artifact ID mapping, e.g. {'front': 'art_123'}")
    views: List[str] = Field(default_factory=lambda: ["front"], description="Available view angles")
    garment_type: GarmentType = GarmentType.T_SHIRT
    landmarks: Dict[str, List[GarmentLandmark]] = Field(default_factory=dict, description="View name -> list of landmarks")
    segmentation: Dict[str, BoundingBox] = Field(default_factory=dict, description="View name -> bounding box")
    components: List[ComponentSpecification] = Field(default_factory=list)
    silhouette_masks: Dict[str, str] = Field(default_factory=dict, description="View name -> mask artifact ID")
    appearance_features: Dict[str, Any] = Field(default_factory=dict)
    camera_estimate: CameraModel = Field(default_factory=CameraModel)
    scale_reference: Optional[float] = Field(default=None, description="Known body or object scale in meters")
    confidence: float = Field(default=0.85, ge=0.0, le=1.0)


class PatternHypothesis(BaseModel):
    hypothesis_id: str
    garment_type: GarmentType
    generator_type: str
    parameters: Dict[str, float] = Field(default_factory=dict)
    panel_structure: List[str] = Field(default_factory=list)
    seam_structure: List[Dict[str, str]] = Field(default_factory=list)
    component_structure: List[str] = Field(default_factory=list)
    is_symmetric: bool = True
    material: Optional[MaterialEstimate] = None
    confidence: float = Field(default=0.80, ge=0.0, le=1.0)
    provenance: str = "inference_engine"
    score: float = Field(default=0.0, ge=0.0, le=1.0)
    topology_signature: str = ""


class SewabilityScore(BaseModel):
    valid_panel_geometry: bool = True
    seam_compatibility: float = Field(default=1.0, ge=0.0, le=1.0)
    construction_graph_validity: bool = True
    seam_length_mismatch: float = Field(default=0.0, ge=0.0, description="Average relative seam length mismatch")
    component_consistency: float = Field(default=1.0, ge=0.0, le=1.0)
    overall_score: float = Field(default=0.95, ge=0.0, le=1.0)


class SimulationDiagnostics(BaseModel):
    max_stretch: float = Field(default=0.05, description="Maximum strain ratio")
    avg_stretch: float = Field(default=0.01, description="Average strain ratio")
    constraint_violations: int = 0
    collision_count: int = 0
    penetration_depth: float = Field(default=0.0, description="Max penetration in meters")
    physical_stability_score: float = Field(default=0.98, ge=0.0, le=1.0)
    warnings: List[str] = Field(default_factory=list)


class OptimizationHistoryEntry(BaseModel):
    iteration: int
    stage: str
    adjusted_parameters: Dict[str, float]
    total_score: float
    silhouette_score: float
    landmark_score: float
    construction_score: float
    render_artifact_id: Optional[str] = None


class GarmentReconstructionResult(BaseModel):
    reconstruction_id: str
    best_hypothesis: PatternHypothesis
    alternative_hypotheses: List[PatternHypothesis] = Field(default_factory=list)
    final_parameters: Dict[str, float]
    final_score: float
    component_scores: Dict[str, float] = Field(default_factory=dict)
    landmark_errors: Dict[str, float] = Field(default_factory=dict)
    silhouette_score: float = 0.0
    sewability: SewabilityScore = Field(default_factory=SewabilityScore)
    simulation_diagnostics: SimulationDiagnostics = Field(default_factory=SimulationDiagnostics)
    warnings: List[str] = Field(default_factory=list)
    model_versions: Dict[str, str] = Field(default_factory=dict)
    optimization_history: List[OptimizationHistoryEntry] = Field(default_factory=list)
    artifact_ids: List[str] = Field(default_factory=list)
