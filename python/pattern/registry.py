"""
Pattern Generator Registry for dynamic pattern generator lookup & registration.
"""
from typing import Dict, List, Optional, Any, Tuple
from python.ontology.garment_ontology import GarmentType
from python.pattern.interface import IPatternGenerator


class PatternGeneratorRegistry:
    """
    Extensible registry for garment pattern generators.
    Allows registering new garment types without modifying central engine.
    """

    def __init__(self):
        self._generators: Dict[GarmentType, IPatternGenerator] = {}

    def register(self, generator: IPatternGenerator) -> None:
        """Register a pattern generator instance."""
        for g_type in generator.supported_garment_types():
            self._generators[g_type] = generator

    def find(self, garment_type: GarmentType) -> Optional[IPatternGenerator]:
        """Find generator for given garment type. Fallback to T_SHIRT if unknown."""
        return self._generators.get(garment_type)

    def get(self, garment_type: GarmentType) -> Optional[IPatternGenerator]:
        """Alias for find()."""
        return self.find(garment_type)

    def list_supported_types(self) -> List[GarmentType]:
        """List all supported garment types currently registered."""
        return list(self._generators.keys())

    def generate(self, garment_type: GarmentType, specification: Any) -> Tuple[Dict[str, Any], Any]:
        """Convenience method to look up and execute generator."""
        gen = self.find(garment_type)
        if not gen:
            # Fallback to T-shirt generator if registered, or raise
            gen = self._generators.get(GarmentType.T_SHIRT)
            if not gen:
                raise ValueError(f"No registered pattern generator for garment type: {garment_type}")
        return gen.generate(specification)


# Global singleton registry
global_pattern_registry = PatternGeneratorRegistry()

# Self-register generators
from python.pattern.tshirt_generator import BasicTShirtPatternGenerator
from python.pattern.shirt_generator import BasicShirtPatternGenerator
from python.pattern.pants_generator import BasicPantsPatternGenerator
from python.pattern.skirt_generator import BasicSkirtPatternGenerator
from python.pattern.dress_generator import BasicDressPatternGenerator
from python.pattern.hoodie_generator import BasicHoodiePatternGenerator

global_pattern_registry.register(BasicTShirtPatternGenerator())
global_pattern_registry.register(BasicShirtPatternGenerator())
global_pattern_registry.register(BasicPantsPatternGenerator())
global_pattern_registry.register(BasicSkirtPatternGenerator())
global_pattern_registry.register(BasicDressPatternGenerator())
global_pattern_registry.register(BasicHoodiePatternGenerator())
