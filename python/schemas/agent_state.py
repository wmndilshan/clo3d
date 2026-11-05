from typing import Dict, Any, List, Optional
from pydantic import BaseModel, Field

class GarmentAgentState(BaseModel):
    # ── Phase 2 fields (unchanged) ────────────────────────────────────────────
    request_id: str
    session_id: str
    user_id: str = ""
    workspace_id: str = ""
    approved: bool = False
    user_prompt: str
    scene_revision: int = 1
    scene_snapshot: Dict[str, Any] = Field(default_factory=dict)
    garment_snapshot: Dict[str, Any] = Field(default_factory=dict)
    plan: List[Dict[str, Any]] = Field(default_factory=list)
    pending_tool_calls: List[Dict[str, Any]] = Field(default_factory=list)
    tool_history: List[Dict[str, Any]] = Field(default_factory=list)
    tool_results: List[Dict[str, Any]] = Field(default_factory=list)
    job_ids: List[str] = Field(default_factory=list)
    final_response: str = ""
    error: Optional[str] = None

    # ── Phase 4 vision fields ─────────────────────────────────────────────────
    image_artifact_id: Optional[str] = None
    vision_result: Optional[Dict[str, Any]] = None        # serialised GarmentSpecification
    garment_specification: Optional[Dict[str, Any]] = None
    reconstruction_job_id: Optional[str] = None
    reconstruction_quality: Optional[Dict[str, Any]] = None  # serialised ReconstructionQuality
    optimization_history: List[Dict[str, Any]] = Field(default_factory=list)
    user_overrides: Dict[str, Any] = Field(default_factory=dict)
    clarification_required: bool = False
    low_confidence_params: List[str] = Field(default_factory=list)
