"""
Workspace Model & Project Membership.
Defines Workspace, member role definitions (OWNER, ADMIN, DESIGNER, PATTERN_MAKER, etc.),
and workspace project containment.
"""
from dataclasses import dataclass, field
from typing import List, Dict, Tuple, Optional, Any
import time


@dataclass
class ProjectMember:
    user_id: str
    username: str
    role: str # OWNER, ADMIN, DESIGNER, PATTERN_MAKER, TECH_DESIGNER, 3D_ARTIST, REVIEWER, PRODUCTION, VIEWER
    email: str = ""


@dataclass
class Workspace:
    workspace_id: str
    name: str
    description: str = ""
    owner_id: str = "user_admin"
    created_at: float = field(default_factory=time.time)
    updated_at: float = field(default_factory=time.time)
    status: str = "ACTIVE" # ACTIVE, ON_HOLD, ARCHIVED
    members: List[ProjectMember] = field(default_factory=list)
    project_ids: List[str] = field(default_factory=list)

    def add_member(self, member: ProjectMember) -> None:
        if not any(m.user_id == member.user_id for m in self.members):
            self.members.append(member)

    def get_member_role(self, user_id: str) -> Optional[str]:
        for m in self.members:
            if m.user_id == user_id:
                return m.role
        return None
