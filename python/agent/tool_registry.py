"""
Typed Tool Registry for LangGraph Agent Workflow.
Defines strict Pydantic schemas for inputs and outputs, validates arguments,
enforces role-based permissions and human approval gates, and executes real tools.
"""
from typing import Dict, Any, Literal, Optional, Callable, Type
from pydantic import BaseModel, ConfigDict, Field, ValidationError, field_validator, model_validator

from python.schemas.tool_schemas import ToolPermission
from python.schemas.tool_permissions import permission_for, CATEGORY_REQUIRED_PERMISSION
from python.workspace.permissions import PermissionMatrix
from python.workspace.workspace_model import Workspace
from python.agent.graph_state import ToolExecutionResult, ExecutionProvenance


# ─── Pydantic Input Schemas ──────────────────────────────────────────────────

class InspectSceneInput(BaseModel):
    pass

class ValidateGarmentInput(BaseModel):
    garment_id: Optional[str] = None

class CreateGarmentInput(BaseModel):
    name: str = Field(min_length=1)

class CreatePanelInput(BaseModel):
    name: str = Field(min_length=1)
    width_m: Optional[float] = Field(default=0.5, gt=0)
    height_m: Optional[float] = Field(default=0.7, gt=0)

class CreateSeamInput(BaseModel):
    panel_a: Any
    panel_b: Any

class GenerateParametricTShirtInput(BaseModel):
    body_length: Optional[float] = Field(default=0.7, gt=0)
    body_width: Optional[float] = Field(default=0.5, gt=0)
    sleeve_length: Optional[float] = Field(default=0.25, gt=0)

class GenerateMeshInput(BaseModel):
    resolution_mm: Optional[float] = Field(default=10.0, gt=0)

class SimulateGarmentInput(BaseModel):
    quality: Optional[str] = Field(default="STANDARD")
    duration_s: Optional[float] = Field(default=2.0, gt=0)

class SetGarmentParameterInput(BaseModel):
    parameter: str
    value: Any

class DeleteGarmentInput(BaseModel):
    garment_id: str

class DeletePanelInput(BaseModel):
    panel_id: str

class FreezeRevisionInput(BaseModel):
    revision_id: Optional[str] = None

class PrepareProductionHandoffInput(BaseModel):
    target: Optional[str] = "tech_pack"

# Real Semantic Sewing Tool Inputs
class AddDartInput(BaseModel):
    panel_id: str
    dart_type: str = "BUST"
    intake_m: float = Field(gt=0)
    length_m: float = Field(gt=0)
    pos_x: float
    pos_y: float
    direction_deg: float = 90.0
    dart_id: Optional[str] = None

class AddPleatInput(BaseModel):
    panel_id: str
    pleat_type: str = "KNIFE"
    width_m: float = Field(gt=0)
    depth_m: float = Field(gt=0)
    pos_x: float
    pos_y: float
    count: int = Field(default=1, ge=1)
    pleat_id: Optional[str] = None

class AddNotchInput(BaseModel):
    edge_id: str
    position: float = Field(ge=0.0, le=1.0)
    notch_type: str = "MATCH"
    notch_id: Optional[str] = None

class ValidateSewingPlanInput(BaseModel):
    graph_dict: Dict[str, Any]
    edge_lengths: Dict[str, float]

# Real Physics / Simulation Tool Inputs
class SetSimulationQualityInput(BaseModel):
    quality: str = Field(pattern="^(PREVIEW|STANDARD|HIGH|ULTRA)$")

class SetFabricMaterialInput(BaseModel):
    preset_name: str = Field(pattern="^(COTTON|DENIM|SILK|WOOL|POLYESTER|JERSEY)$")

class SetGravityInput(BaseModel):
    gx: float = 0.0
    gy: float = -9.81
    gz: float = 0.0

class SetWindInput(BaseModel):
    wx: float = 0.0
    wy: float = 0.0
    wz: float = 0.0

# Real Design Tool Inputs
class CreateDesignProjectInput(BaseModel):
    name: str = Field(min_length=1)
    brand: str = "Clo3D Couture"
    season: str = "Summer 2027"

class CreateColorwayInput(BaseModel):
    project_id: str
    colorway_name: str
    primary_color_hex: str = "#000000"

class CreateCollectionInput(BaseModel):
    name: str = Field(min_length=1)
    season: str = "Summer 2027"


# ─── Engine engineering-analysis tools (C++ production engine) ───────────────
# Garments and clips the engine knows are validated by the engine itself (it
# rejects unknown names with UNKNOWN_GARMENT / UNKNOWN_CLIP and lists the valid
# ones); the schema enforces types and ranges so a malformed plan never reaches
# a subprocess.
ENGINE_GARMENTS = ("jeans", "shorts", "boxer_shorts", "briefs", "boxer_briefs", "blouse")
DOCUMENT_GARMENTS = ("jeans", "shorts", "boxer_shorts", "briefs", "boxer_briefs", "blouse", "setin_tee", "revised_skirt", "pattern",
                     "aline_skirt", "fitted_tee", "outfit")
# Styles an outfit garment can be created from (add_garment 'style'): every document kind except the outfit itself.
OUTFIT_GARMENT_STYLES = tuple(k for k in DOCUMENT_GARMENTS if k != "outfit")
PATTERN_TEMPLATES = ("aline_skirt", "blank")
# Mirrors clo3d::doc::designCommandOps() (cpp/fitting/PatternCommands.h). The C++ engine is authoritative: it re-validates
# every command's arguments and the resulting pattern; this list only rejects an unknown op before a subprocess starts.
DESIGN_COMMAND_OPS = (
    "add_piece", "delete_piece", "rename_piece", "duplicate_piece", "mirror_piece", "translate_piece", "rotate_piece",
    "move_vertex", "insert_vertex", "remove_vertex", "set_edge_curve", "rename_edge",
    "set_seam_allowance", "add_notch", "remove_notch", "add_internal_line", "remove_internal_line", "set_grainline", "set_band_edge",
    "add_seam", "remove_seam", "set_edge_facing", "set_piece_layers", "set_placement", "set_fit_pose",
    "create_fabric", "update_fabric_visual", "update_fabric_physical", "set_fabric_measurement", "rename_fabric", "delete_fabric", "assign_fabric",
    "set_scene",
    "compose_garment",   # phase 17: the whole pattern drafted from a design description (GarmentComposer.h)
    # outfits (schema v4): garments of an outfit document
    "add_garment", "remove_garment", "duplicate_garment", "rename_garment", "set_garment_parameter", "set_garment_visibility",
    "set_garment_layer", "set_garment_placement", "nudge_garment", "reset_garment_placement", "assign_garment_fabric",
    "garment_command", "convert_garment_to_pattern",
)


class ListSimulationGarmentsInput(BaseModel):
    pass


class FitGarmentInput(BaseModel):
    garment: Optional[str] = Field(None, description="Registered garment id: " + ", ".join(ENGINE_GARMENTS))
    document_path: Optional[str] = Field(None, description="Saved GarmentDocument JSON file path (overrides registered default)")
    document: Optional[Dict[str, Any]] = Field(None, description="In-memory GarmentDocument JSON payload")
    use_active_document: bool = Field(False, description="When true, fit the active session GarmentDocument")

    @field_validator("garment")
    @classmethod
    def _known_garment(cls, v: Optional[str]) -> Optional[str]:
        if v is not None and v not in ENGINE_GARMENTS:
            raise ValueError(f"garment must be one of {ENGINE_GARMENTS}")
        return v

    @model_validator(mode="after")
    def _require_target(self) -> "FitGarmentInput":
        if not (self.garment or self.document_path or self.document or self.use_active_document):
            raise ValueError("Provide garment, document_path, document, or set use_active_document=True")
        return self


class AnalyzeGarmentMotionInput(BaseModel):
    garment: Optional[str] = Field(None, description="Registered garment id: " + ", ".join(ENGINE_GARMENTS))
    document_path: Optional[str] = Field(None, description="Saved GarmentDocument JSON file path")
    document: Optional[Dict[str, Any]] = Field(None, description="In-memory GarmentDocument JSON payload")
    use_active_document: bool = Field(False, description="When true, analyze the active session GarmentDocument")
    clips: Optional[list[str]] = Field(None, min_length=1, max_length=11,
                                       description="Motion clip names (e.g. 'Walk', 'Squat'); omit for all 11")
    quality: str = Field("accurate", pattern="^(accurate|interactive)$",
                         description="accurate = 8 substeps (the gated mode); interactive = 4 substeps (reported only)")
    clearance: int = Field(0, ge=0, le=2,
                           description="Supplementary geometric clearance report: 0 off, 1 per frame, 2 + swept per substep")

    @field_validator("garment")
    @classmethod
    def _known_garment(cls, v: Optional[str]) -> Optional[str]:
        if v is not None and v not in ENGINE_GARMENTS:
            raise ValueError(f"garment must be one of {ENGINE_GARMENTS}")
        return v

    @model_validator(mode="after")
    def _require_target(self) -> "AnalyzeGarmentMotionInput":
        if not (self.garment or self.document_path or self.document or self.use_active_document):
            raise ValueError("Provide garment, document_path, document, or set use_active_document=True")
        return self


# ─── Persistent Garment Document design tools (C++ engine backed) ────────────

class CreateGarmentDocumentInput(BaseModel):
    garment_kind: str = Field(..., description="Document garment kind: " + ", ".join(DOCUMENT_GARMENTS))
    name: Optional[str] = Field(None, description="Project display name")
    save_path: Optional[str] = Field(None, description="Optional path to save immediately after creation")
    template: Optional[str] = Field(None, description="garment_kind 'pattern' only: " + ", ".join(PATTERN_TEMPLATES))
    garments: Optional[list[Dict[str, Any]]] = Field(None, max_length=8,
                                                    description="garment_kind 'outfit' only: garments to add, each an add_garment argument object "
                                                                "{'style': one of " + ", ".join(OUTFIT_GARMENT_STYLES) + ", 'name'?, 'layer'?, "
                                                                "'fabric'?, 'parameters'?, 'template'? (pattern)}")
    discard_unsaved: bool = Field(False, description="Replace the session document even though it has unsaved changes, losing them. "
                                                     "Only when the user asked for that; needs human approval")

    @field_validator("garments")
    @classmethod
    def _known_styles(cls, v: Optional[list]) -> Optional[list]:
        if v is None:
            return v
        for g in v:
            if not isinstance(g, dict) or g.get("style") not in OUTFIT_GARMENT_STYLES:
                raise ValueError(f"each garment needs a 'style' from {OUTFIT_GARMENT_STYLES}")
        return v

    @model_validator(mode="after")
    def _garments_only_for_outfits(self) -> "CreateGarmentDocumentInput":
        if self.garments is not None and self.garment_kind != "outfit":
            raise ValueError("'garments' applies to garment_kind 'outfit' only")
        return self

    @field_validator("template")
    @classmethod
    def _known_template(cls, v: Optional[str]) -> Optional[str]:
        if v is not None and v not in PATTERN_TEMPLATES:
            raise ValueError(f"template must be one of {PATTERN_TEMPLATES}")
        return v

    @field_validator("garment_kind")
    @classmethod
    def _known_doc_kind(cls, v: str) -> str:
        if v not in DOCUMENT_GARMENTS:
            raise ValueError(f"garment_kind must be one of {DOCUMENT_GARMENTS}")
        return v


class OpenGarmentDocumentInput(BaseModel):
    path: str = Field(min_length=1, description="Path to saved GarmentDocument (.clo3d.json) or legacy v1 .clo3d project")
    discard_unsaved: bool = Field(False, description="Replace the session document even though it has unsaved changes, losing them. "
                                                     "Only when the user asked for that; needs human approval")


class InspectGarmentDocumentInput(BaseModel):
    path: Optional[str] = Field(None, description="Optional saved document path; defaults to active session document")
    include_parameters: bool = Field(True, description="Include typed editable parameter specifications")


class PreviewGarmentDesignChangeInput(BaseModel):
    param: str = Field(min_length=1, description="Parameter name (e.g. waistDrop, inseam, waistEase, chestEase, sweep, material.presetId, simulation.quality)")
    value: Any = Field(..., description="Proposed parameter value (strictly validated against engine bounds; never clamped)")
    path: Optional[str] = Field(None, description="Optional document file path; defaults to active session document")


class ApplyGarmentDesignChangeInput(BaseModel):
    param: str = Field(min_length=1, description="Parameter name to mutate on the active/target GarmentDocument")
    value: Any = Field(..., description="Validated new parameter value")
    path: Optional[str] = Field(None, description="Optional document file path; defaults to active session document")
    save: bool = Field(False, description="Persist atomically to disk after applying mutation")
    reason: Optional[str] = Field(None, description="Design rationale recorded in revision notes")


class SaveGarmentDocumentInput(BaseModel):
    path: Optional[str] = Field(None, description="Target file path (.clo3d.json); defaults to session's active file_path")


class UndoGarmentDocumentChangeInput(BaseModel):
    save: bool = Field(False, description="Persist restored document atomically to file_path if already saved")


class CompareGarmentRevisionsInput(BaseModel):
    before_path: Optional[str] = Field(None, description="Optional earlier document JSON file")
    after_path: Optional[str] = Field(None, description="Optional newer document JSON file")
    include_latest_fit: bool = Field(True, description="Include fit/motion history deltas if recorded in this session")


class InspectGarmentPatternInput(BaseModel):
    path: Optional[str] = Field(None, description="Optional saved document path; defaults to the active session document")


class DesignCommandsInput(BaseModel):
    commands: list[Dict[str, Any]] = Field(..., min_length=1, max_length=64,
                                           description="Design commands applied in order, atomically. Each is {'op': <name>, ...args}; ops: "
                                                       + ", ".join(DESIGN_COMMAND_OPS))
    path: Optional[str] = Field(None, description="Optional document file path; defaults to the active session document")

    @field_validator("commands")
    @classmethod
    def _known_ops(cls, v: list) -> list:
        for c in v:
            if not isinstance(c, dict) or c.get("op") not in DESIGN_COMMAND_OPS:
                raise ValueError(f"each command needs an 'op' from {DESIGN_COMMAND_OPS}")
        return v


class ListGarmentStylesInput(BaseModel):
    pass


class ListFabricRecordsInput(BaseModel):
    model_config = ConfigDict(extra="forbid")


class CheckFabricRecordInput(BaseModel):
    model_config = ConfigDict(extra="forbid")
    record_id: str = Field(..., min_length=1, max_length=120, description="id from list_fabric_records")
    preset: str = Field("woven_blouse", description="estimated preset for the values the record does not have")


class InspectOutfitInput(BaseModel):
    path: Optional[str] = Field(None, description="Optional saved outfit document path; defaults to the active session document")


class ExplainOutfitBuildInput(BaseModel):
    path: Optional[str] = Field(None, description="Optional saved outfit document path; defaults to the active session document")


class RenderGarmentDocumentInput(BaseModel):
    path: Optional[str] = Field(None, description="Saved document path; defaults to the active session document's file")
    output_name: str = Field("render.png", pattern=r"^[A-Za-z0-9_.-]{1,80}$", description="PNG file name inside the render directory")
    frames: int = Field(3, ge=1, le=120, description="Frames rendered after the fit before capturing")


class ApplyDesignCommandsInput(DesignCommandsInput):
    save: bool = Field(False, description="Persist atomically to the document's file after applying")
    reason: Optional[str] = Field(None, description="Design rationale recorded in the revision notes")


# ─── Designing garments (Phase 17) ───────────────────────────────────────────
# Mirrors clo3d::compose (cpp/fitting/GarmentComposer.h), which is authoritative.

_Sleeve = Literal["none", "cap", "short", "elbow", "long"]


class GarmentDesignSpec(BaseModel):
    """One garment, drafted from the avatar's measurements into an editable, sewn pattern. Lengths in metres; ease is a
    share of the body girth (0.08 = 8 % wider than the body). Leave out what the user did not ask for."""
    model_config = ConfigDict(extra="forbid")
    type: Literal["top", "dress", "skirt", "trousers", "jumpsuit"] = Field(..., description="trousers include shorts; a playsuit is a jumpsuit with a short inseam")
    neckline: Optional[Literal["crew", "scoop", "v", "boat", "square"]] = None
    shoulders: Optional[Literal["both", "left", "right", "none"]] = Field(None, description="left / right: one shoulder (the wearer's); none: strapless")
    sleeve_left: Optional[_Sleeve] = None
    sleeve_right: Optional[_Sleeve] = None
    neck_depth: Optional[float] = Field(None, ge=0.02, le=0.24)
    strap_width: Optional[float] = Field(None, ge=0.03, le=0.12)
    chest_ease: Optional[float] = Field(None, ge=0.0, le=0.40)
    waist_ease: Optional[float] = Field(None, ge=0.0, le=0.60)
    hip_ease: Optional[float] = Field(None, ge=0.0, le=0.40)
    leg_ease: Optional[float] = Field(None, ge=0.08, le=0.60, description="room at thigh and knee: 0.50 default for full-length trousers, 0.28 default of leg_shape slim, 0.58 wide; below 0.22 a woven leg binds in a squat")
    torso_ease: Optional[float] = Field(None, ge=0.0, le=0.12, description="jumpsuit: extra length from shoulder to crotch, metres")
    length: Optional[float] = Field(None, ge=0.10, le=1.10, description="skirt or dress: waist to hem (0.42 mini, 0.58 knee, 0.80 midi, 1.0 maxi); top: below the waist")
    inseam: Optional[float] = Field(None, ge=0.05, le=0.80, description="crotch to hem; always give it for trousers and jumpsuits: 0.10 shorts, 0.75 full length")
    flare: Optional[float] = Field(None, ge=0.0, le=2.0, description="skirt: hem girth minus hip girth")
    # Construction. Left out: chosen for the garment and its cloth, with the reason in the answer.
    waist_height: Optional[Literal["mid", "high"]] = Field(None, description="skirt, trousers: waist at the hip bones or at the natural waist")
    waist_finish: Optional[Literal["elastic", "band"]] = Field(None, description="skirt, trousers: held by its edge, or a double waistband")
    bust_dart: Optional[Literal["auto", "none", "side"]] = Field(None, description="top, dress, jumpsuit: darts from the side seams to the bust; auto cuts them in woven cloth where the bust needs the length")
    leg_shape: Optional[Literal["straight", "slim"]] = Field(None, description="full-length trousers and jumpsuits: slim is close at the thigh and tapered to the hem, with room to squat; prefer it to a small leg_ease")
    darts: Optional[Literal["none", "waist"]] = Field(None, description="dress, skirt: waist darts, front and back; not together with gathers")
    gather: Optional[float] = Field(None, ge=1.0, le=1.5, description="dress, or skirt with a band: waist edge of the skirt cut this many times as long and gathered")
    cuffs: Optional[Literal["none", "band"]] = Field(None, description="sleeves gathered into a double cuff")
    collar: Optional[Literal["none", "stand"]] = Field(None, description="stand collar; needs both shoulders and a crew neckline")
    closure: Optional[Literal["none", "zip_back", "zip_front"]] = Field(None, description="opening at the centre back or front; zip_front not with a V-neck")
    seat_rise: Optional[float] = Field(None, ge=0.0, le=0.08, description="trousers, jumpsuit: extra length at the centre back for sitting")
    fabric: Optional[str] = Field(None, description="physical preset (estimated values): cotton_jersey, denim, woven_blouse, silk_like, ...")
    bottom_fabric: Optional[str] = None
    color: Optional[list[float]] = Field(None, min_length=3, max_length=3, description="[r, g, b], 0-1")
    bottom_color: Optional[list[float]] = Field(None, min_length=3, max_length=3)


    @field_validator("waist_height", mode="before")
    @classmethod
    def _natural_waist(cls, v: Any) -> Any:
        return "mid" if v in ("natural", "normal", "regular") else v


class GarmentDesignChanges(GarmentDesignSpec):
    """Only the properties that change, with their new values; every other property of the garment stays as it is."""
    type: Optional[Literal["top", "dress", "skirt", "trousers", "jumpsuit"]] = Field(None, description="only to make another kind of garment of it")


class ChangeGarmentInput(BaseModel):
    model_config = ConfigDict(extra="forbid")
    changes: GarmentDesignChanges
    garment: Optional[str] = Field(None, max_length=8, description="Outfits: which garment, a key of the scene's 'designs' (g1, g2, ...)")

    @field_validator("changes")
    @classmethod
    def _something(cls, v: GarmentDesignChanges) -> GarmentDesignChanges:
        if not v.model_dump(exclude_none=True):
            raise ValueError("name at least one property to change")
        return v


_CLIPS = Literal["Walk", "Jump", "Squat", "Spin", "Dance step", "Dance mandiya", "Dance turn", "Moonwalk", "Pop hits", "Pose point", "Toe stand"]


class DesignGarmentInput(BaseModel):
    request: str = Field("", max_length=2000, description="The user's own words. Read by a word list when 'garments' is not given; always used to report "
                                                          "what was asked for but cannot be made")
    garments: Optional[list[GarmentDesignSpec]] = Field(None, min_length=1, max_length=4, description="The garments to make; two or more become an outfit")
    name: Optional[str] = Field(None, max_length=80)
    save_path: Optional[str] = Field(None, description="New .clo3d.json file; must not exist. Default: a new file in the design directory")
    max_rounds: int = Field(2, ge=0, le=5, description="How many times the design may be changed and fitted again to improve the fit")
    motion_clips: Optional[list[_CLIPS]] = Field(None, max_length=3, description="Also play these motions on the finished garment (minutes per clip)")
    discard_unsaved: bool = Field(False, description="Replace the session document even though it has unsaved changes. Only when the user asked for "
                                                     "that; needs human approval")

    @model_validator(mode="before")
    @classmethod
    def _motion_belongs_to_the_request(cls, data: Any) -> Any:
        """A planner may write motion_clips beside a garment's own fields: read as asked for the whole request. Nothing else is moved or ignored."""
        if not isinstance(data, dict) or not isinstance(data.get("garments"), list):
            return data
        inner = [c for g in data["garments"] if isinstance(g, dict) and isinstance(g.get("motion_clips"), list) for c in g["motion_clips"]]
        if not inner:
            return data
        garments = [{k: v for k, v in g.items() if k != "motion_clips"} if isinstance(g, dict) and isinstance(g.get("motion_clips"), list) else g for g in data["garments"]]
        return {**data, "garments": garments, "motion_clips": data.get("motion_clips") or list(dict.fromkeys(inner))}

    @model_validator(mode="after")
    def _something_to_make(self) -> "DesignGarmentInput":
        if not self.garments and not self.request.strip():
            raise ValueError("Give 'garments' or the 'request' text")
        return self


class ImproveGarmentFitInput(BaseModel):
    path: Optional[str] = Field(None, description="Optional saved document path; defaults to the active session document")
    max_rounds: int = Field(2, ge=0, le=5, description="0: only fit and inspect")


class ApplyFitProposalInput(BaseModel):
    save: bool = Field(False, description="Persist atomically to the document's file after applying")


# ─── Tool Definition Contract ────────────────────────────────────────────────

class ToolDefinition:
    def __init__(
        self,
        name: str,
        description: str,
        category: ToolPermission,
        input_schema: Type[BaseModel],
        executor: Optional[Callable[[Dict[str, Any]], Dict[str, Any]]] = None,
        is_real_python: bool = True,
        requires_engine: bool = False,
        has_engine_bridge: bool = False,
        side_effects: bool = True,
        engine_timeout_s: float = 5.0,
        requires_approval: bool = False,
    ):
        self.engine_timeout_s = engine_timeout_s
        self.name = name
        self.description = description
        self.category = category
        self.input_schema = input_schema
        self.executor = executor
        self.is_real_python = is_real_python
        self.requires_engine = requires_engine
        self.has_engine_bridge = has_engine_bridge
        self.side_effects = side_effects
        self.requires_approval = requires_approval


# ─── Global Tool Registry ────────────────────────────────────────────────────

class ToolRegistry:
    def __init__(self):
        self._tools: Dict[str, ToolDefinition] = {}
        self._register_default_tools()

    def register(self, tool_def: ToolDefinition):
        self._tools[tool_def.name] = tool_def

    def get(self, name: str) -> Optional[ToolDefinition]:
        return self._tools.get(name)

    def is_registered(self, name: str) -> bool:
        return name in self._tools

    def list_tools(self) -> Dict[str, ToolDefinition]:
        return dict(self._tools)

    def validate_args(self, tool_name: str, params: Dict[str, Any]) -> tuple[bool, Optional[BaseModel], Optional[str]]:
        tool_def = self.get(tool_name)
        if not tool_def:
            return False, None, f"Unknown tool '{tool_name}'"
        try:
            validated = tool_def.input_schema(**params)
            return True, validated, None
        except ValidationError as e:
            return False, None, f"Malformed arguments for tool '{tool_name}': {str(e)}"

    def _register_default_tools(self):
        # 1. Read-only scene inspection (CAD engine tools)
        self.register(ToolDefinition(
            name="inspect_scene",
            description="Inspect active garment CAD scene snapshot and revision",
            category=ToolPermission.READ_ONLY,
            input_schema=InspectSceneInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=False,
            side_effects=False,
        ))

        self.register(ToolDefinition(
            name="generate_parametric_tshirt",
            description="Generate parametric T-Shirt pattern geometry (4 panels) in C++ CAD engine",
            category=ToolPermission.MUTATING,
            input_schema=GenerateParametricTShirtInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=True,
        ))

        self.register(ToolDefinition(
            name="validate_garment",
            description="Check validity of current garment structure and panel topology",
            category=ToolPermission.READ_ONLY,
            input_schema=ValidateGarmentInput,
            is_real_python=False,
            requires_engine=True,
            side_effects=False,
        ))

        # 2. Sewing semantic tools (Real Python implementations)
        from python.tools.sewing_tools import (
            add_dart, add_pleat, add_notch, validate_sewing_plan_tool
        )
        self.register(ToolDefinition(
            name="add_dart",
            description="Add bust, waist, or shoulder dart to garment panel",
            category=ToolPermission.MUTATING,
            input_schema=AddDartInput,
            executor=lambda p: add_dart(**p),
            is_real_python=True,
            requires_engine=False,
            side_effects=True,
        ))
        self.register(ToolDefinition(
            name="add_pleat",
            description="Add knife or box pleat to garment panel",
            category=ToolPermission.MUTATING,
            input_schema=AddPleatInput,
            executor=lambda p: add_pleat(**p),
            is_real_python=True,
            requires_engine=False,
            side_effects=True,
        ))
        self.register(ToolDefinition(
            name="add_notch",
            description="Add alignment or match notch to panel seam edge",
            category=ToolPermission.MUTATING,
            input_schema=AddNotchInput,
            executor=lambda p: add_notch(**p),
            is_real_python=True,
            requires_engine=False,
            side_effects=True,
        ))
        self.register(ToolDefinition(
            name="validate_sewing_plan",
            description="Validate seam length mismatches and dependency cycles in sewing graph",
            category=ToolPermission.READ_ONLY,
            input_schema=ValidateSewingPlanInput,
            executor=lambda p: validate_sewing_plan_tool(**p),
            is_real_python=True,
            requires_engine=False,
            side_effects=False,
        ))

        # 3. Physics and simulation configuration tools (Real Python implementations)
        from python.tools.simulation_tools import (
            set_simulation_quality, set_fabric_material, set_gravity, set_wind
        )
        self.register(ToolDefinition(
            name="set_simulation_quality",
            description="[Python prototype solver state, NOT the production C++ engine; use analyze_garment_motion for engine results] Set simulation quality tier: PREVIEW, STANDARD, HIGH, or ULTRA",
            category=ToolPermission.MUTATING,
            input_schema=SetSimulationQualityInput,
            executor=lambda p: set_simulation_quality(**p),
            is_real_python=True,
            requires_engine=False,
            side_effects=True,
        ))
        self.register(ToolDefinition(
            name="set_fabric_material",
            description="[Python prototype solver state, NOT the production C++ engine; use analyze_garment_motion for engine results] Apply fabric material preset (COTTON, DENIM, SILK, WOOL, POLYESTER, JERSEY)",
            category=ToolPermission.MUTATING,
            input_schema=SetFabricMaterialInput,
            executor=lambda p: set_fabric_material(**p),
            is_real_python=True,
            requires_engine=False,
            side_effects=True,
        ))
        self.register(ToolDefinition(
            name="set_gravity",
            description="[Python prototype solver state, NOT the production C++ engine; use analyze_garment_motion for engine results] Set global gravity acceleration vector",
            category=ToolPermission.MUTATING,
            input_schema=SetGravityInput,
            executor=lambda p: set_gravity(**p),
            is_real_python=True,
            requires_engine=False,
            side_effects=True,
        ))
        self.register(ToolDefinition(
            name="set_wind",
            description="[Python prototype solver state, NOT the production C++ engine; use analyze_garment_motion for engine results] Set environmental wind velocity vector",
            category=ToolPermission.MUTATING,
            input_schema=SetWindInput,
            executor=lambda p: set_wind(**p),
            is_real_python=True,
            requires_engine=False,
            side_effects=True,
        ))

        # 4. Design project management tools (Real Python implementations)
        from python.tools.design_tools import (
            create_design_project, create_colorway, create_collection
        )
        self.register(ToolDefinition(
            name="create_design_project",
            description="Create new garment CAD design project",
            category=ToolPermission.MUTATING,
            input_schema=CreateDesignProjectInput,
            executor=lambda p: create_design_project(**p),
            is_real_python=True,
            requires_engine=False,
            side_effects=True,
        ))
        self.register(ToolDefinition(
            name="create_colorway",
            description="Assign and store garment colorway definition",
            category=ToolPermission.MUTATING,
            input_schema=CreateColorwayInput,
            executor=lambda p: create_colorway(**p),
            is_real_python=True,
            requires_engine=False,
            side_effects=True,
        ))
        self.register(ToolDefinition(
            name="create_collection",
            description="Create seasonal fashion design collection",
            category=ToolPermission.MUTATING,
            input_schema=CreateCollectionInput,
            executor=lambda p: create_collection(**p),
            is_real_python=True,
            requires_engine=False,
            side_effects=True,
        ))

        # 5. Long-running compute tools
        self.register(ToolDefinition(
            name="simulate_garment",
            description="Asynchronous cloth simulation job (LONG_RUNNING)",
            category=ToolPermission.LONG_RUNNING,
            input_schema=SimulateGarmentInput,
            is_real_python=True,
            requires_engine=True,
            side_effects=True,
        ))

        # 6. CAD Engine mutating tools (Requires C++ engine channel; reports honestly if channel not wired)
        for name, desc, schema, has_bridge in [
            ("create_garment", "Create base garment container", CreateGarmentInput, False),
            ("create_panel", "Create 2D pattern panel", CreatePanelInput, False),
            ("create_seam", "Create topological seam between panels", CreateSeamInput, False),
            ("generate_mesh", "Generate 3D triangle mesh from pattern panels", GenerateMeshInput, False),
            ("set_garment_parameter", "Adjust parametric garment measurement", SetGarmentParameterInput, False),
        ]:
            self.register(ToolDefinition(
                name=name,
                description=desc,
                category=ToolPermission.MUTATING,
                input_schema=schema,
                is_real_python=False,
                requires_engine=True,
                has_engine_bridge=has_bridge,
                side_effects=True,
            ))

        # 7. Destructive tools (Require human approval gate)
        for name, desc, schema in [
            ("delete_garment", "Delete active garment container", DeleteGarmentInput),
            ("delete_panel", "Delete specified panel from garment", DeletePanelInput),
            ("freeze_revision", "Permanently freeze CAD scene revision for release", FreezeRevisionInput),
            ("prepare_production_handoff", "Lock design and prepare manufacturing handoff package", PrepareProductionHandoffInput),
        ]:
            self.register(ToolDefinition(
                name=name,
                description=desc,
                category=ToolPermission.DESTRUCTIVE,
                input_schema=schema,
                is_real_python=False,
                requires_engine=True,
                side_effects=True,
            ))

        # 8. Garment engineering analysis on the production C++ engine (engine bridge;
        #    cpp/fitting/GarmentEngineeringAnalysis.h). Read-only with respect to the
        #    project: they build a registered garment, fit it and play motions in the
        #    engine process and return measurements; nothing is saved or modified.
        self.register(ToolDefinition(
            name="list_simulation_garments",
            description="List the garments and motion clips the C++ simulation engine can analyse, with each "
                        "garment's evidence-based status and registered known limitations",
            category=ToolPermission.READ_ONLY,
            input_schema=ListSimulationGarmentsInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=False,
            engine_timeout_s=30.0,
        ))
        self.register(ToolDefinition(
            name="fit_garment_on_avatar",
            description="Fit a registered garment on the SMPL avatar with the production C++ engine and report "
                        "fit metrics (stretch, seam gap, penetration) and the registered fit check",
            category=ToolPermission.LONG_RUNNING,
            input_schema=FitGarmentInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=False,
            engine_timeout_s=900.0,
        ))
        self.register(ToolDefinition(
            name="analyze_garment_motion",
            description="Fit a registered garment and play motion clips with the production C++ engine; report "
                        "per-clip stretch, penetration, depth and seam gap against the engineering limits, with "
                        "near-limit flags, registered known limitations and optional geometric clearance",
            category=ToolPermission.LONG_RUNNING,
            input_schema=AnalyzeGarmentMotionInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=False,
            engine_timeout_s=7200.0,
        ))

        # 9. Persistent GarmentDocument lifecycle & governed design tools (C++ engine backed)
        self.register(ToolDefinition(
            name="create_garment_document",
            description="Create a new persistent versioned GarmentDocument from a supported parametric garment kind using the C++ engine",
            category=ToolPermission.MUTATING,
            input_schema=CreateGarmentDocumentInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=True,
            engine_timeout_s=120.0,
        ))
        self.register(ToolDefinition(
            name="open_garment_document",
            description="Open and validate an existing GarmentDocument JSON file (or migrate legacy v1 project) via the C++ engine",
            category=ToolPermission.MUTATING,
            input_schema=OpenGarmentDocumentInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=False,
            engine_timeout_s=120.0,
        ))
        self.register(ToolDefinition(
            name="inspect_garment_document",
            description="Inspect a persistent GarmentDocument's schema, revision, construction fingerprint, provenance status, and editable parameter bounds",
            category=ToolPermission.READ_ONLY,
            input_schema=InspectGarmentDocumentInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=False,
            engine_timeout_s=120.0,
        ))
        self.register(ToolDefinition(
            name="preview_garment_design_change",
            description="Dry-run preview a design parameter change through C++ bounds validation without mutating the document or saved file",
            category=ToolPermission.READ_ONLY,
            input_schema=PreviewGarmentDesignChangeInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=False,
            engine_timeout_s=120.0,
        ))
        self.register(ToolDefinition(
            name="apply_garment_design_change",
            description="Apply a validated parameter edit to the GarmentDocument, rebuild deterministic C++ geometry, bump revision, and optionally save atomically (requires explicit human approval)",
            category=ToolPermission.MUTATING,
            input_schema=ApplyGarmentDesignChangeInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=True,
            engine_timeout_s=120.0,
            requires_approval=True,
        ))
        self.register(ToolDefinition(
            name="save_garment_document",
            description="Atomically save the active GarmentDocument to disk via C++ schema serialization (requires explicit human approval)",
            category=ToolPermission.MUTATING,
            input_schema=SaveGarmentDocumentInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=True,
            engine_timeout_s=120.0,
            requires_approval=True,
        ))
        self.register(ToolDefinition(
            name="undo_garment_document_change",
            description="Revert the active session GarmentDocument to its previous revision snapshot and rebuild/validate via the C++ engine",
            category=ToolPermission.MUTATING,
            input_schema=UndoGarmentDocumentChangeInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=True,
            engine_timeout_s=120.0,
        ))
        self.register(ToolDefinition(
            name="compare_garment_revisions",
            description="Compare parameter diffs, construction fingerprints, and session fit/motion measurements between two GarmentDocument revisions",
            category=ToolPermission.READ_ONLY,
            input_schema=CompareGarmentRevisionsInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=False,
            engine_timeout_s=120.0,
        ))

        # 10. Unified design commands on editable pattern documents (cpp/fitting/PatternCommands.h): the SAME
        #     applyDesignCommand() the desktop pattern workspace calls. Pattern geometry, sewing, construction details,
        #     placement, fabric library / assignment and scene settings.
        self.register(ToolDefinition(
            name="inspect_garment_pattern",
            description="Inspect an editable pattern document: pieces (vertices, edges with lengths, open/sewn status), seams with "
                        "edge lengths, placements, fabric library (visual and ESTIMATED physical properties kept separate), scene "
                        "settings and validation issues",
            category=ToolPermission.READ_ONLY,
            input_schema=InspectGarmentPatternInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=False,
            engine_timeout_s=120.0,
        ))
        self.register(ToolDefinition(
            name="preview_design_command",
            description="Dry-run design commands (pattern geometry, sewing, construction, placement, fabrics, scene) through the C++ "
                        "validation and construction; returns the proposed pattern, issues and construction without changing the document",
            category=ToolPermission.READ_ONLY,
            input_schema=DesignCommandsInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=False,
            engine_timeout_s=120.0,
        ))
        self.register(ToolDefinition(
            name="apply_design_command",
            description="Apply validated design commands to the active document atomically (new revision, undoable; optionally "
                        "saved). Requires explicit human approval",
            category=ToolPermission.MUTATING,
            input_schema=ApplyDesignCommandsInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=True,
            engine_timeout_s=120.0,
            requires_approval=True,
        ))
        # 10b. Outfits (schema v4): the garment library and the outfit view. Outfit edits are design commands
        #      (add_garment, set_garment_parameter, set_garment_placement, assign_garment_fabric, garment_command, ...)
        #      through preview_design_command / apply_design_command; fitting an outfit is fit_garment_on_avatar with
        #      the document (layered build, OutfitBuilder.h).
        self.register(ToolDefinition(
            name="list_garment_styles",
            description="List the garment library: every registered garment style with its editable parameters, fit pose, default "
                        "ESTIMATED material and whether it can be converted into an editable pattern (with the reason when not), "
                        "plus the free-form pattern style and its templates",
            category=ToolPermission.READ_ONLY,
            input_schema=ListGarmentStylesInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=False,
            engine_timeout_s=60.0,
        ))
        self.register(ToolDefinition(
            name="list_fabric_records",
            description="List the laboratory fabric records that come with the application (id, name, construction, data origin). "
                        "Use one with the design command {op: set_fabric_measurement, fabric, record: <id>}; record null returns to the preset",
            category=ToolPermission.READ_ONLY,
            input_schema=ListFabricRecordsInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=False,
            engine_timeout_s=60.0,
        ))
        self.register(ToolDefinition(
            name="check_fabric_record",
            description="What the simulation takes from a fabric record: each value with its source (measured, derived, estimated), "
                        "contradictions in the record, and simulated strip tests beside its readings. Not a validation of a garment",
            category=ToolPermission.READ_ONLY,
            input_schema=CheckFabricRecordInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=False,
            engine_timeout_s=120.0,
        ))
        self.register(ToolDefinition(
            name="inspect_outfit",
            description="Inspect an outfit document: its garments (instance id, style, generator-controlled or editable pattern, "
                        "layer, visibility, fabric, placement, parameters, conversion capability), fabric library, scene and issues",
            category=ToolPermission.READ_ONLY,
            input_schema=InspectOutfitInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=False,
            engine_timeout_s=60.0,
        ))
        # 10c. Phase 13: how the engine builds an outfit (read-only, no fit): the outfit fitting pose (the union of the
        #      garments' poses), each garment's preferred pose and arrangement transfer, the per-garment settings and
        #      what the combined simulation uses, warnings; or the typed refusal with its reason.
        self.register(ToolDefinition(
            name="explain_outfit_build",
            description="Explain how the C++ engine would build an outfit without fitting it: the outfit fitting pose and why "
                        "(union of the garments' fitting poses), each garment's preferred pose and whether its arrangement is "
                        "transferred, per-garment simulation settings (own vs used: per-garment materials and friction, outfit "
                        "substeps), warnings; or the typed refusal (FIT_POSE_CONFLICT, OUTFIT_SETTINGS_CONFLICT, ...) and reason",
            category=ToolPermission.READ_ONLY,
            input_schema=ExplainOutfitBuildInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=False,
            engine_timeout_s=120.0,
        ))
        # 11. Presentation render by the real desktop renderer (python/design/render_job.py). LONG_RUNNING job; writes only
        #     into the render directory; uses the document's scene settings.
        self.register(ToolDefinition(
            name="render_garment_document",
            description="Render a saved garment document with the desktop OpenGL renderer (builds and fits the garment, applies the "
                        "document's camera, background and light, writes a PNG of the 3D scene into the render directory)",
            category=ToolPermission.LONG_RUNNING,
            input_schema=RenderGarmentDocumentInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=False,
            side_effects=True,
            engine_timeout_s=600.0,
        ))
        # 12. Phase 17: garments from a description (python/design/garment_designer.py). Drafting, fitting and inspection are
        #     the C++ engine's; the result is an ordinary editable pattern document in a new file.
        self.register(ToolDefinition(
            name="design_garment",
            description="Make one or more new garments (top, dress, skirt, trousers/shorts, jumpsuit/playsuit) from a description: drafts sewn "
                        "patterns from the avatar's measurements, fits them, inspects the fit, changes ease or flare where that improves it, saves a "
                        "new document and explains decisions and remaining problems. Construction it can make: waist darts, gathers, waistband, cuffs, stand collar, zip openings. No buttons, pockets, lapels, linings or prints. 'motion_clips' (Walk, Squat) also checks how trousers and jumpsuits move and gives them room where they bind",
            category=ToolPermission.LONG_RUNNING,
            input_schema=DesignGarmentInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=True,
            engine_timeout_s=7200.0,
        ))
        # What a planner writes to change a designed garment. The agent turns it into preview_design_command and
        # apply_design_command (python/agent/design_changes.py), so there is one way documents are changed and approved.
        self.register(ToolDefinition(
            name="change_garment",
            description="Change the designed garment that is open (the scene's 'design', or one of 'designs'): give only the properties that change. "
                        "Shown first, applied after approval, undoable",
            category=ToolPermission.READ_ONLY,
            input_schema=ChangeGarmentInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=False,
            side_effects=False,
            engine_timeout_s=120.0,
        ))
        self.register(ToolDefinition(
            name="improve_garment_fit",
            description="Fit and inspect the active garment, find design changes that measurably improve the fit and propose them. Changes nothing: "
                        "apply_fit_proposal applies the proposal after approval",
            category=ToolPermission.LONG_RUNNING,
            input_schema=ImproveGarmentFitInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=False,
            engine_timeout_s=7200.0,
        ))
        self.register(ToolDefinition(
            name="apply_fit_proposal",
            description="Apply the last improve_garment_fit proposal to the document it was made for, as design commands (requires explicit human approval)",
            category=ToolPermission.MUTATING,
            input_schema=ApplyFitProposalInput,
            is_real_python=False,
            requires_engine=True,
            has_engine_bridge=True,
            side_effects=True,
            engine_timeout_s=180.0,
            requires_approval=True,
        ))


# (registered in ToolRegistry._register_default_tools via _register_design_command_tools)


# Engine operation behind each engine-analysis tool (the agent tool name is the
# user-facing capability; the engine operation name is the CLI protocol).
ENGINE_OPERATION = {
    "list_simulation_garments": "list_simulation_garments",
    "fit_garment_on_avatar": "fit_garment",
    "analyze_garment_motion": "analyze_garment_motion",
    "create_garment_document": "document_create",
    "open_garment_document": "document_load",
    "inspect_garment_document": "document_list_parameters",
    "preview_garment_design_change": "document_update_parameter",
    "apply_garment_design_change": "document_update_parameter",
    "save_garment_document": "document_save",
    "undo_garment_document_change": "document_validate",
    "compare_garment_revisions": "document_compare",
    "inspect_garment_pattern": "document_pattern_view",
    "preview_design_command": "document_apply_command",
    "apply_design_command": "document_apply_command",
    "apply_fit_proposal": "document_apply_command",
    "list_garment_styles": "garment_library",
    "list_fabric_records": "fabric_records",
    "check_fabric_record": "fabric_measurement_check",
    "inspect_outfit": "document_outfit_view",
    "explain_outfit_build": "document_outfit_plan",
}


global_tool_registry = ToolRegistry()
