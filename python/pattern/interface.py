"""
Abstract IPatternGenerator interface for Phase 5.
"""
from abc import ABC, abstractmethod
from typing import Dict, List, Any, Tuple
from python.ontology.garment_ontology import GarmentType, ConstructionGraph


class IPatternGenerator(ABC):
    """
    Common interface for all parametric pattern generators.
    Decouples specific garment construction rules from the core engine.
    """

    @property
    @abstractmethod
    def garment_type(self) -> GarmentType:
        """The primary garment type this generator produces."""
        pass

    @abstractmethod
    def supported_garment_types(self) -> List[GarmentType]:
        """List of garment types this generator can handle."""
        pass

    @abstractmethod
    def generate(self, specification: Any) -> Tuple[Dict[str, Any], ConstructionGraph]:
        """
        Generate pattern geometry (panels, points, curves, seams) and construction graph
        from a GarmentSpecification.
        Returns:
            (pattern_dict, construction_graph)
        """
        pass

    @abstractmethod
    def validate(self, specification: Any) -> Tuple[bool, List[str]]:
        """
        Validate parameter ranges and component sanity for this generator.
        Returns:
            (is_valid, list_of_error_messages)
        """
        pass

    def get_parameter_bounds(self) -> Dict[str, Tuple[float, float]]:
        """Return dict of param_name -> (min_val, max_val). Default fallback provided."""
        return {
            "body_length": (0.3, 1.5),
            "body_width": (0.2, 1.0),
            "shoulder_width": (0.2, 0.8),
            "sleeve_length": (0.1, 1.0),
        }

    def get_optimizable_parameters(self) -> List[str]:
        """Return ordered list of parameter names suitable for optimization."""
        return ["body_length", "body_width", "shoulder_width", "sleeve_length"]

    def get_default_priors(self) -> Dict[str, float]:
        """Return default prior values for parameters."""
        return {
            "body_length": 0.65,
            "body_width": 0.48,
            "shoulder_width": 0.42,
            "sleeve_length": 0.22,
        }

    def get_construction_rules(self) -> Dict[str, Any]:
        """Return high-level construction rules and constraints."""
        return {
            "is_symmetric": True,
            "allow_topology_change": False,
        }
