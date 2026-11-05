"""
Role Permission Matrix and Tool Boundary Authorization.
Provides fine-grained permissions and enforces authorization checks
at the service/tool boundary.
"""
from typing import Dict, Set, Optional
from python.workspace.workspace_model import Workspace


class PermissionMatrix:
    ROLE_PERMISSIONS: Dict[str, Set[str]] = {
        "OWNER": {
            "VIEW_PROJECT", "EDIT_DESIGN", "EDIT_PATTERN", "EDIT_MATERIAL", "EDIT_PRODUCTION",
            "RUN_SIMULATION", "EXPORT_PATTERN", "APPROVE_DESIGN", "APPROVE_PRODUCTION", "MANAGE_MEMBERS",
            "FREEZE_REVISION", "PREPARE_HANDOFF"
        },
        "ADMIN": {
            "VIEW_PROJECT", "EDIT_DESIGN", "EDIT_PATTERN", "EDIT_MATERIAL", "EDIT_PRODUCTION",
            "RUN_SIMULATION", "EXPORT_PATTERN", "APPROVE_DESIGN", "APPROVE_PRODUCTION", "MANAGE_MEMBERS",
            "FREEZE_REVISION", "PREPARE_HANDOFF"
        },
        "DESIGNER": {
            "VIEW_PROJECT", "EDIT_DESIGN", "EDIT_MATERIAL", "RUN_SIMULATION", "APPROVE_DESIGN"
        },
        "PATTERN_MAKER": {
            "VIEW_PROJECT", "EDIT_PATTERN", "EDIT_PRODUCTION", "RUN_SIMULATION", "EXPORT_PATTERN"
        },
        "TECH_DESIGNER": {
            "VIEW_PROJECT", "EDIT_DESIGN", "EDIT_PATTERN", "EDIT_PRODUCTION", "EXPORT_PATTERN"
        },
        "3D_ARTIST": {
            "VIEW_PROJECT", "EDIT_DESIGN", "EDIT_MATERIAL", "RUN_SIMULATION"
        },
        "REVIEWER": {
            "VIEW_PROJECT", "APPROVE_DESIGN"
        },
        "PRODUCTION": {
            "VIEW_PROJECT", "EDIT_PRODUCTION", "EXPORT_PATTERN", "APPROVE_PRODUCTION", "PREPARE_HANDOFF"
        },
        "VIEWER": {
            "VIEW_PROJECT"
        }
    }

    @classmethod
    def check_permission(cls, workspace: Workspace, user_id: str, permission: str) -> bool:
        role = workspace.get_member_role(user_id)
        if not role:
            return False
        allowed = cls.ROLE_PERMISSIONS.get(role, set())
        return permission in allowed
