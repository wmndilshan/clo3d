from pydantic import BaseModel, Field
from typing import List, Dict, Any, Optional
from enum import Enum

class ToolPermission(str, Enum):
    READ_ONLY = "READ_ONLY"
    MUTATING = "MUTATING"
    DESTRUCTIVE = "DESTRUCTIVE"
    LONG_RUNNING = "LONG_RUNNING"

class ToolMetadata(BaseModel):
    name: str
    version: str = "1.0"
    description: str
    permission: ToolPermission = ToolPermission.READ_ONLY
    reversible: bool = True
    creates_job: bool = False

class ToolRequest(BaseModel):
    name: str
    version: str = "1.0"
    expected_revision: int = 0
    params: Dict[str, Any] = Field(default_factory=dict)
    request_id: Optional[str] = None

class ToolResult(BaseModel):
    success: bool = True
    current_revision: int = 0
    data: Dict[str, Any] = Field(default_factory=dict)
    error: Optional[str] = None
    error_code: Optional[str] = None

class AgentRequest(BaseModel):
    prompt: str
    session_id: str = "default_session"
    # No defaults for identity/workspace/revision: a request that omits
    # these is not "assumed trusted", it fails authorization/revision
    # checks explicitly (see python/api/main.py process_agent_request).
    user_id: str
    workspace_id: str
    expected_revision: int
    # DESTRUCTIVE-category tools (and approval-gated design/save tools) are
    # rejected unless the caller sets this explicit human approval flag.
    approved: bool = False
    scene_snapshot: Optional[Dict[str, Any]] = None

class AgentResponse(BaseModel):
    request_id: str
    status: str = "completed"
    plan: List[Dict[str, Any]] = Field(default_factory=list)
    tool_results: List[Dict[str, Any]] = Field(default_factory=list)
    final_response: str = ""
    current_revision: int = 0
    error_code: Optional[str] = None
