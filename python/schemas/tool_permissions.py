"""
Tool name -> ToolPermission category mapping, and the enforcement helper
that consults it. Previously (per 14_security_audit.md F3) ToolMetadata
declared a `permission` field but nothing ever branched on it. This module
is what `agent_graph.py` now calls before treating any planned tool step
as authorized.
"""
from typing import Dict

from python.schemas.tool_schemas import ToolPermission

# Every tool name the current MockLLMProvider (or any future provider) can
# plan for must appear here. An unknown tool name fails closed as
# DESTRUCTIVE (the most restrictive category) rather than defaulting to
# READ_ONLY, so a typo or a new/unreviewed tool name cannot silently gain
# unchecked write access.
TOOL_PERMISSIONS: Dict[str, ToolPermission] = {
    "inspect_scene": ToolPermission.READ_ONLY,
    "validate_garment": ToolPermission.READ_ONLY,
    "create_garment": ToolPermission.MUTATING,
    "create_panel": ToolPermission.MUTATING,
    "create_seam": ToolPermission.MUTATING,
    "generate_mesh": ToolPermission.MUTATING,
    "set_garment_parameter": ToolPermission.MUTATING,
    # simulate_garment is LONG_RUNNING: cloth simulation is a compute-heavy
    # operation that must not block the HTTP request/response cycle. It is
    # dispatched into JobManager rather than executed inline — see
    # python/graph/agent_graph.py (Phase 27 Wave 4, Phase 2).
    "simulate_garment": ToolPermission.LONG_RUNNING,
    "generate_parametric_tshirt": ToolPermission.MUTATING,
    "delete_garment": ToolPermission.DESTRUCTIVE,
    "delete_panel": ToolPermission.DESTRUCTIVE,
    "freeze_revision": ToolPermission.DESTRUCTIVE,
    "prepare_production_handoff": ToolPermission.DESTRUCTIVE,
    # Real semantic sewing tools
    "add_dart": ToolPermission.MUTATING,
    "add_pleat": ToolPermission.MUTATING,
    "add_notch": ToolPermission.MUTATING,
    "modify_seam_allowance": ToolPermission.MUTATING,
    "validate_sewing_plan": ToolPermission.READ_ONLY,
    # Real simulation & physics tools
    "set_simulation_quality": ToolPermission.MUTATING,
    "set_fabric_material": ToolPermission.MUTATING,
    "set_gravity": ToolPermission.MUTATING,
    "set_wind": ToolPermission.MUTATING,
    # Real design project tools
    "create_design_project": ToolPermission.MUTATING,
    "create_colorway": ToolPermission.MUTATING,
    "create_collection": ToolPermission.MUTATING,
    # Garment engineering analysis on the production C++ engine (read-only for
    # the project; fit and motion runs are compute-heavy, so LONG_RUNNING).
    "list_simulation_garments": ToolPermission.READ_ONLY,
    "fit_garment_on_avatar": ToolPermission.LONG_RUNNING,
    "analyze_garment_motion": ToolPermission.LONG_RUNNING,
    # Unified design commands on editable pattern documents (preview is read-only; apply needs approval).
    "inspect_garment_pattern": ToolPermission.READ_ONLY,
    "preview_design_command": ToolPermission.READ_ONLY,
    "apply_design_command": ToolPermission.MUTATING,
    "render_garment_document": ToolPermission.LONG_RUNNING,
    # Outfits (phase 12): library and outfit view are read-only; outfit edits go through apply_design_command.
    "list_garment_styles": ToolPermission.READ_ONLY,
    "list_fabric_records": ToolPermission.READ_ONLY,
    "check_fabric_record": ToolPermission.READ_ONLY,
    "inspect_outfit": ToolPermission.READ_ONLY,
    "explain_outfit_build": ToolPermission.READ_ONLY,   # phase 13: outfit pose / transfer / settings, no fit
    # Persistent GarmentDocument lifecycle & human-approved design edits (Phase 10).
    "create_garment_document": ToolPermission.MUTATING,
    "open_garment_document": ToolPermission.MUTATING,
    "inspect_garment_document": ToolPermission.READ_ONLY,
    "preview_garment_design_change": ToolPermission.READ_ONLY,
    "apply_garment_design_change": ToolPermission.MUTATING,
    "save_garment_document": ToolPermission.MUTATING,
    "undo_garment_document_change": ToolPermission.MUTATING,
    "compare_garment_revisions": ToolPermission.READ_ONLY,
}


def permission_for(tool_name: str) -> ToolPermission:
    return TOOL_PERMISSIONS.get(tool_name, ToolPermission.DESTRUCTIVE)


# Minimum workspace permission (from PermissionMatrix.ROLE_PERMISSIONS)
# required to invoke a tool of a given ToolPermission category.
CATEGORY_REQUIRED_PERMISSION: Dict[ToolPermission, str] = {
    ToolPermission.READ_ONLY: "VIEW_PROJECT",
    ToolPermission.MUTATING: "EDIT_DESIGN",
    ToolPermission.DESTRUCTIVE: "APPROVE_PRODUCTION",
    ToolPermission.LONG_RUNNING: "EDIT_DESIGN",
}
