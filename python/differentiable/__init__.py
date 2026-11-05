"""
Phase 25 — Differentiable Garment Simulation & Inverse Design Module.
Exports models, parameter graphs, differentiable CAD primitives, gradient backends,
render objectives, physics/mfg loss functions, optimizers, surrogates, pipelines, and agent tools.
"""

from python.differentiable.model import OptimizableVariable, DifferentiableGarmentModel
from python.differentiable.parameter_graph import DesignParameterGraph, ParameterNode
from python.differentiable.differentiable_cad import DifferentiableCAD
from python.differentiable.gradient_backends import GradientBackendEngine, GradientMode
from python.differentiable.gradient_checker import GradientChecker, GradientCheckResult
from python.differentiable.simulation_adapter import DifferentiableSimulationAdapter, SimGradientMode
from python.differentiable.render_objective import (
    IDifferentiableRenderer,
    SoftRasterRenderer,
    DifferentiableRenderObjective
)
from python.differentiable.objectives import PhysicsObjectives, ManufacturingObjectives
from python.differentiable.loss import LossWeights, ConstraintPriority, InverseDesignObjective
from python.differentiable.optimizer import (
    OptimizerAlgorithm,
    OptimizationStage,
    OptimizationCheckpoint,
    OptimizationCandidate,
    InverseDesignOptimizer
)
from python.differentiable.surrogate import SurrogatePrediction, SimulationSurrogateModel
from python.differentiable.pipeline import ImageObservation, ReconstructionResult, ReferenceToGarmentPipeline
from python.differentiable.agent_integration import (
    OptimizationTraceEntry,
    DesignCriticsEvaluator,
    DifferentiableAgentInterface
)

__all__ = [
    "OptimizableVariable",
    "DifferentiableGarmentModel",
    "DesignParameterGraph",
    "ParameterNode",
    "DifferentiableCAD",
    "GradientBackendEngine",
    "GradientMode",
    "GradientChecker",
    "GradientCheckResult",
    "DifferentiableSimulationAdapter",
    "SimGradientMode",
    "IDifferentiableRenderer",
    "SoftRasterRenderer",
    "DifferentiableRenderObjective",
    "PhysicsObjectives",
    "ManufacturingObjectives",
    "LossWeights",
    "ConstraintPriority",
    "InverseDesignObjective",
    "OptimizerAlgorithm",
    "OptimizationStage",
    "OptimizationCheckpoint",
    "OptimizationCandidate",
    "InverseDesignOptimizer",
    "SurrogatePrediction",
    "SimulationSurrogateModel",
    "ImageObservation",
    "ReconstructionResult",
    "ReferenceToGarmentPipeline",
    "OptimizationTraceEntry",
    "DesignCriticsEvaluator",
    "DifferentiableAgentInterface"
]
