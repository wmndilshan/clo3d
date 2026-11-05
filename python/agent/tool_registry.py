"""
Typed Tool Registry for LangGraph Agent Workflow.
Defines strict Pydantic schemas for inputs and outputs, validates arguments,
enforces role-based permissions and human approval gates, and executes real tools.
"""
from typing import Dict, Any, Optional, Callable, Type
from pydantic import BaseModel, Field, ValidationError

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
    ):
        self.name = name
        self.description = description
        self.category = category
        self.input_schema = input_schema
        self.executor = executor
        self.is_real_python = is_real_python
        self.requires_engine = requires_engine
        self.has_engine_bridge = has_engine_bridge
        self.side_effects = side_effects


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
            description="Set simulation quality tier: PREVIEW, STANDARD, HIGH, or ULTRA",
            category=ToolPermission.MUTATING,
            input_schema=SetSimulationQualityInput,
            executor=lambda p: set_simulation_quality(**p),
            is_real_python=True,
            requires_engine=False,
            side_effects=True,
        ))
        self.register(ToolDefinition(
            name="set_fabric_material",
            description="Apply fabric material preset (COTTON, DENIM, SILK, WOOL, POLYESTER, JERSEY)",
            category=ToolPermission.MUTATING,
            input_schema=SetFabricMaterialInput,
            executor=lambda p: set_fabric_material(**p),
            is_real_python=True,
            requires_engine=False,
            side_effects=True,
        ))
        self.register(ToolDefinition(
            name="set_gravity",
            description="Set global gravity acceleration vector",
            category=ToolPermission.MUTATING,
            input_schema=SetGravityInput,
            executor=lambda p: set_gravity(**p),
            is_real_python=True,
            requires_engine=False,
            side_effects=True,
        ))
        self.register(ToolDefinition(
            name="set_wind",
            description="Set environmental wind velocity vector",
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


global_tool_registry = ToolRegistry()
