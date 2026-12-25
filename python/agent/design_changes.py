"""
Changes to a garment that was made from a design (Phase 19).

A planner names only what changes (tool change_garment). Here that becomes the two steps every design change takes: a
preview and an apply that needs approval, both with the same compose_garment command. The rest of the design is copied
from the document, never from the planner. The C++ command refuses a garment whose pieces were changed by hand.
"""
from typing import Any, Dict, List, Optional, Tuple

from python.design.design_request import RANGES, applies, clamp, default_of
from python.design.garment_designer import compose_command, designs_of

TOOL = "change_garment"
# They change template documents by parameter; a planner that sees a designed garment must not be offered them.
_TEMPLATE_TOOLS = ("preview_garment_design_change", "apply_garment_design_change")


def scene_designs(scene: Dict[str, Any], document: Optional[Dict[str, Any]] = None) -> Dict[str, Dict[str, Any]]:
    """{"" or garment id: design} of the open document: what the desktop sends, else the session's document."""
    if isinstance(scene.get("design"), dict) and scene["design"].get("type"):
        return {"": scene["design"]}
    if isinstance(scene.get("designs"), dict):
        return {k: d for k, d in scene["designs"].items() if isinstance(d, dict) and d.get("type")}
    if document and scene.get("document_id") in (None, document.get("documentId")):
        return {k: d for k, d in designs_of(document).items() if d.get("type")}
    return {}


def planner_view(scene: Dict[str, Any], designs: Dict[str, Dict[str, Any]], tools: List[str]) -> Tuple[Dict[str, Any], List[str]]:
    """The scene and the tools a planner is shown. A design holds only what was asked for, so the values in effect are added:
    'a little more' needs a number to start from."""
    if not designs:
        return scene, [t for t in tools if t != TOOL]
    shown = {k: {**{p: default_of(d, p) for p in sorted(RANGES) if applies(d, p)},
                 **{p: v for p, v in d.items() if p != "edited"}} for k, d in designs.items()}
    scene = {k: v for k, v in scene.items() if k not in ("design", "designs")}
    scene.update({"design": shown[""]} if "" in shown else {"designs": shown})
    return scene, [t for t in tools if t not in _TEMPLATE_TOOLS]


def expand(params: Dict[str, Any], designs: Dict[str, Dict[str, Any]], path: Optional[str], reason: str) -> List[Dict[str, Any]]:
    """The preview and apply steps of one change_garment call with validated parameters. Raises ValueError with what to correct."""
    if not designs:
        raise ValueError("no garment made from a design is open; design_garment makes a new one")
    key = params.get("garment") or ""
    if key not in designs:
        if len(designs) > 1:
            raise ValueError(f"'garment' must be one of {', '.join(sorted(designs))}")
        key = next(iter(designs))
    changes = {k: v for k, v in params["changes"].items() if v is not None}
    design = {**designs[key], **{k: clamp(k, v) if k in RANGES else v for k, v in changes.items()}}
    unfit = [k for k in changes if not applies(design, k)]
    if unfit:
        raise ValueError(f"a {design['type']} has no {', '.join(unfit)}")
    p: Dict[str, Any] = {"commands": [compose_command(key, design)]}
    if path:   # the document the user has open, not whatever this session worked on last
        p["path"] = path
    return [{"tool": "preview_design_command", "params": p},
            {"tool": "apply_design_command", "params": {**p, "save": bool(path), "reason": reason[:200]}}]
