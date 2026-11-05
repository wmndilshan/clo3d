"""
AI Semantic Sewing Tools for Phase 9.
Exposes transactional semantic actions for Darts, Pleats, Notches, Grainlines,
Seam Allowances, and Sewing Graph validation to AI assistants and UI commands.
"""
from typing import Dict, Any, List, Optional
from pydantic import BaseModel

from python.pattern.geometry.curves import Point2D
from python.pattern.geometry.seam_allowance import SeamAllowanceConfig
from python.pattern.sewing.types import (
    Dart, DartType, Pleat, PleatType, Notch, NotchType, Grainline, GrainlineType
)
from python.pattern.sewing_graph import SewingGraph, SewingInstruction, SewOperation
from python.pattern.validation import PatternValidator, SewingValidator


def add_dart(
    panel_id: str,
    dart_type: str,
    intake_m: float,
    length_m: float,
    pos_x: float,
    pos_y: float,
    direction_deg: float = 90.0,
    dart_id: Optional[str] = None
) -> Dict[str, Any]:
    """
    Semantic AI Tool: Add a bust, waist, or shoulder dart to a panel.
    """
    d_id = dart_id or f"dart_{panel_id}_{dart_type.lower()}"
    try:
        dt = DartType[dart_type.upper()]
    except KeyError:
        dt = DartType.CUSTOM

    dart = Dart(
        id=d_id,
        panel_id=panel_id,
        type=dt,
        intake_m=intake_m,
        length_m=length_m,
        position=Point2D(x=pos_x, y=pos_y),
        direction_deg=direction_deg
    )
    tip, legs = dart.generate_geometry()

    return {
        "status": "SUCCESS",
        "dart_id": d_id,
        "panel_id": panel_id,
        "type": dt.value,
        "intake_m": intake_m,
        "length_m": length_m,
        "tip": tip.model_dump(),
        "legs": [leg.model_dump() for leg in legs]
    }


def add_pleat(
    panel_id: str,
    pleat_type: str,
    width_m: float,
    depth_m: float,
    pos_x: float,
    pos_y: float,
    count: int = 1,
    pleat_id: Optional[str] = None
) -> Dict[str, Any]:
    """
    Semantic AI Tool: Add a knife or box pleat to a panel.
    """
    p_id = pleat_id or f"pleat_{panel_id}_{pleat_type.lower()}"
    try:
        pt = PleatType[pleat_type.upper()]
    except KeyError:
        pt = PleatType.CUSTOM

    pleat = Pleat(
        id=p_id,
        panel_id=panel_id,
        type=pt,
        width_m=width_m,
        depth_m=depth_m,
        position=Point2D(x=pos_x, y=pos_y),
        fold_count=count
    )

    return {
        "status": "SUCCESS",
        "pleat_id": p_id,
        "panel_id": panel_id,
        "type": pt.value,
        "width_m": width_m,
        "depth_m": depth_m,
        "fold_count": count
    }


def add_notch(
    edge_id: str,
    position: float,
    notch_type: str = "MATCH",
    notch_id: Optional[str] = None
) -> Dict[str, Any]:
    """
    Semantic AI Tool: Add an alignment or sleeve notch to a seam edge.
    """
    n_id = notch_id or f"notch_{edge_id}_{int(position*100)}"
    try:
        nt = NotchType[notch_type.upper()]
    except KeyError:
        nt = NotchType.MATCH

    notch = Notch(
        id=n_id,
        edge_id=edge_id,
        position=position,
        type=nt
    )

    return {
        "status": "SUCCESS",
        "notch_id": n_id,
        "edge_id": edge_id,
        "position": position,
        "type": nt.value
    }


def modify_seam_allowance(
    edge_id: str,
    allowance_m: float,
    config: Optional[SeamAllowanceConfig] = None
) -> Dict[str, Any]:
    """
    Semantic AI Tool: Modify edge-specific seam allowance or hem depth.
    """
    cfg = config or SeamAllowanceConfig()
    cfg.edge_allowances[edge_id] = allowance_m
    return {
        "status": "SUCCESS",
        "edge_id": edge_id,
        "allowance_m": allowance_m,
        "global_allowance_m": cfg.global_allowance_m
    }


def validate_sewing_plan_tool(graph_dict: Dict[str, Any], edge_lengths: Dict[str, float]) -> Dict[str, Any]:
    """
    Semantic AI Tool: Validate seam length mismatches and dependency cycles in a sewing plan.
    """
    graph = SewingGraph(**graph_dict)
    # Convert edge lengths tuple keys
    converted_lengths = {}
    for k, v in edge_lengths.items():
        parts = k.split(":")
        if len(parts) == 2:
            converted_lengths[(parts[0], parts[1])] = v

    report = SewingValidator.validate_sewing_graph(graph, converted_lengths)
    return {
        "is_valid": report.is_valid,
        "errors": report.errors,
        "warnings": report.warnings
    }
