"""
Sewable Feature Models for Phase 9.
Defines rich domain semantics for SeamTypes, Notches, Grainlines, Darts, Pleats, Gathers,
CutInstructions, and Size Grading rules.
"""
import math
from enum import Enum
from typing import List, Tuple, Optional, Dict, Any
from pydantic import BaseModel, Field
from python.pattern.geometry.curves import Point2D


class SeamType(str, Enum):
    STANDARD    = "STANDARD"
    FRENCH      = "FRENCH"
    FLAT_FELLED = "FLAT_FELLED"
    LAPPED      = "LAPPED"
    BOUND       = "BOUND"
    PIPED       = "PIPED"
    OVERLAPPED  = "OVERLAPPED"
    UNKNOWN     = "UNKNOWN"


class NotchType(str, Enum):
    MATCH        = "MATCH"
    BALANCE      = "BALANCE"
    CENTER       = "CENTER"
    FOLD         = "FOLD"
    PLEAT        = "PLEAT"
    GRAIN        = "GRAIN"
    SLEEVE_FRONT = "SLEEVE_FRONT"
    SLEEVE_BACK  = "SLEEVE_BACK"


class Notch(BaseModel):
    id: str
    edge_id: str
    position: float = Field(..., description="Normalized position along edge [0.0, 1.0]")
    depth_m: float = 0.005
    width_m: float = 0.003
    type: NotchType = NotchType.MATCH
    semantic_role: str = "ALIGNMENT"


class GrainlineType(str, Enum):
    STRAIGHT = "STRAIGHT"
    CROSS    = "CROSS"
    BIAS     = "BIAS"
    UNKNOWN  = "UNKNOWN"


class Grainline(BaseModel):
    start: Point2D
    end: Point2D
    angle_deg: float = 90.0
    type: GrainlineType = GrainlineType.STRAIGHT
    is_valid: bool = True

    def validate_geometry(self, panel_bbox: Tuple[Point2D, Point2D]) -> bool:
        min_p, max_p = panel_bbox
        length = self.start.distance_to(self.end)
        if length < 1e-4:
            self.is_valid = False
            return False
        # Check inside bounding box bounds
        inside = (min_p.x <= self.start.x <= max_p.x and min_p.y <= self.start.y <= max_p.y)
        self.is_valid = inside
        return inside


class DartType(str, Enum):
    BUST     = "BUST"
    WAIST    = "WAIST"
    SHOULDER = "SHOULDER"
    ELBOW    = "ELBOW"
    CUSTOM   = "CUSTOM"


class Dart(BaseModel):
    id: str
    panel_id: str
    type: DartType = DartType.WAIST
    intake_m: float = 0.03   # Dart width at base
    length_m: float = 0.12   # Distance from base to apex
    position: Point2D        # Base position on edge
    direction_deg: float = 90.0 # Angle pointing to tip
    tip: Optional[Point2D] = None
    legs: List[Point2D] = Field(default_factory=list)

    def generate_geometry(self) -> Tuple[Point2D, List[Point2D]]:
        """Generate tip and leg points based on intake, length, and direction."""
        rad = math.radians(self.direction_deg)
        tip_x = self.position.x + math.cos(rad) * self.length_m
        tip_y = self.position.y + math.sin(rad) * self.length_m
        self.tip = Point2D(x=tip_x, y=tip_y)

        perp_rad = rad + math.pi / 2.0
        half_intake = self.intake_m * 0.5
        leg1 = Point2D(x=self.position.x + math.cos(perp_rad)*half_intake, y=self.position.y + math.sin(perp_rad)*half_intake)
        leg2 = Point2D(x=self.position.x - math.cos(perp_rad)*half_intake, y=self.position.y - math.sin(perp_rad)*half_intake)
        self.legs = [leg1, leg2]
        return (self.tip, self.legs)


class PleatType(str, Enum):
    BOX      = "BOX"
    INVERTED = "INVERTED"
    KNIFE    = "KNIFE"
    CUSTOM   = "CUSTOM"


class Pleat(BaseModel):
    id: str
    panel_id: str
    type: PleatType = PleatType.KNIFE
    width_m: float = 0.04
    depth_m: float = 0.02
    position: Point2D
    direction_deg: float = 0.0
    fold_count: int = 1
    fold_lines: List[Tuple[Point2D, Point2D]] = Field(default_factory=list)


class GatherRegion(BaseModel):
    id: str
    source_edge: str
    target_edge: str
    gather_ratio: float = 1.5  # source / target length ratio
    distribution: str = "UNIFORM"  # UNIFORM, CENTERED


class InternalLineType(str, Enum):
    DART   = "DART"
    PLEAT  = "PLEAT"
    FOLD   = "FOLD"
    CUT    = "CUT"
    CREASE = "CREASE"
    GATHER = "GATHER"


class CutSymmetry(str, Enum):
    SYMMETRIC   = "SYMMETRIC"
    MIRRORED    = "MIRRORED"
    ASYMMETRIC  = "ASYMMETRIC"
    CUT_ON_FOLD = "CUT_ON_FOLD"


class CutInstruction(BaseModel):
    panel_id: str
    quantity: int = 2
    material_layer: str = "MAIN"
    symmetry: CutSymmetry = CutSymmetry.MIRRORED
    cut_on_fold: bool = False
    cut_direction: float = 0.0


class EasingMode(str, Enum):
    UNIFORM  = "UNIFORM"
    CENTERED = "CENTERED"
    CUSTOM   = "CUSTOM"


class EasingProfile(BaseModel):
    total_ease_m: float = 0.0
    distribution: List[float] = Field(default_factory=list)
    mode: EasingMode = EasingMode.UNIFORM


class SeamLengthAnalysis(BaseModel):
    source_length: float
    target_length: float
    difference: float
    ratio: float
    easing_required: bool
    status: str = "COMPATIBLE" # COMPATIBLE, SEAM_LENGTH_MISMATCH


class PatternSize(str, Enum):
    XS  = "XS"
    S   = "S"
    M   = "M"
    L   = "L"
    XL  = "XL"
    XXL = "XXL"


class IGradingRule(BaseModel):
    parameter_name: str
    size_delta: Dict[PatternSize, float] = Field(default_factory=dict)
    direction: str = "SCALAR"
