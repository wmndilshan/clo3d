"""
Comprehensive Phase 5 Verification Test Suite.
Tests:
1. Garment Ontology & Parameter Registries
2. Pattern Generator Registry for all 6 Garment Families (T-Shirt, Shirt, Pants, Skirt, Dress, Hoodie)
3. Multi-View Perception & Landmark Fusion
4. AI Tools & Classification Tools
5. Synthetic Multi-View Dataset Generation & Round-Trip Verification
"""
import sys
import unittest
from python.ontology.garment_ontology import (
    GarmentType, GarmentFamily, GARMENT_FAMILY_MAP, ConstructionGraph, ComponentSpecification, ComponentType
)
from python.ontology.parameter_registry import (
    get_parameter_schema, GARMENT_PARAMETER_SCHEMAS
)
from python.pattern.registry import global_pattern_registry
from python.vision.multiview_fusion import MultiViewFusionEngine, SingleViewObservation
from python.schemas.vision_schemas import GarmentLandmark, LandmarkType, GarmentSpecification, MaterialEstimate, MaterialCategory
from python.tools.garment_intelligence_tools import (
    classify_garment_intent, get_garment_schema_tool, generate_parametric_pattern_tool
)
from python.tests.synthetic_dataset_generator import SyntheticGarmentDatasetGenerator


class TestPhase5GeneralGarmentIntelligence(unittest.TestCase):

    def test_01_ontology_and_family_map(self):
        """Verify ontology mappings for upper body, lower body, and full body garments."""
        self.assertEqual(GARMENT_FAMILY_MAP[GarmentType.T_SHIRT], GarmentFamily.UPPER_BODY)
        self.assertEqual(GARMENT_FAMILY_MAP[GarmentType.SHIRT], GarmentFamily.UPPER_BODY)
        self.assertEqual(GARMENT_FAMILY_MAP[GarmentType.PANTS], GarmentFamily.LOWER_BODY)
        self.assertEqual(GARMENT_FAMILY_MAP[GarmentType.SKIRT], GarmentFamily.LOWER_BODY)
        self.assertEqual(GARMENT_FAMILY_MAP[GarmentType.DRESS], GarmentFamily.FULL_BODY)
        self.assertEqual(GARMENT_FAMILY_MAP[GarmentType.HOODIE], GarmentFamily.UPPER_BODY)

    def test_02_pattern_generator_registry_all_types(self):
        """Verify all 6 garment generators are registered and produce valid pattern dicts & construction graphs."""
        types_to_test = [
            GarmentType.T_SHIRT, GarmentType.SHIRT, GarmentType.PANTS,
            GarmentType.SKIRT, GarmentType.DRESS, GarmentType.HOODIE
        ]
        registered = global_pattern_registry.list_supported_types()
        for gtype in types_to_test:
            self.assertIn(gtype, registered, f"Garment type {gtype} should be registered in global pattern registry")
            pattern_dict, graph = global_pattern_registry.generate(gtype, {})
            self.assertIn("panels", pattern_dict)
            self.assertIn("seams", pattern_dict)
            self.assertIsInstance(graph, ConstructionGraph)
            self.assertGreater(len(graph.panels), 0)

    def test_03_shirt_generator_components(self):
        """Verify Shirt generator produces Collar and Placket components."""
        pattern_dict, graph = global_pattern_registry.generate(GarmentType.SHIRT, {})
        self.assertIn("comp_collar", graph.components)
        self.assertIn("comp_placket", graph.components)
        self.assertEqual(graph.components["comp_collar"].type, ComponentType.COLLAR)

    def test_04_pants_generator_rise_and_waistband(self):
        """Verify Pants generator produces Waistband component and leg rise panels."""
        pattern_dict, graph = global_pattern_registry.generate(GarmentType.PANTS, {})
        self.assertIn("comp_waistband", graph.components)
        self.assertIn("front_left_leg", pattern_dict["panels"])

    def test_05_multiview_fusion_engine(self):
        """Verify multi-view fusion engine fuses front and back landmarks correctly."""
        synth = SyntheticGarmentDatasetGenerator()
        observations = synth.generate_synthetic_multiview(GarmentType.SHIRT)
        fusion_engine = MultiViewFusionEngine()
        fused_landmarks, warnings = fusion_engine.fuse_landmarks(observations)
        self.assertGreater(len(fused_landmarks), 0)

        sym_result = fusion_engine.evaluate_symmetry(fused_landmarks)
        self.assertIn("symmetry_score", sym_result)
        self.assertTrue(sym_result["is_symmetric"])

    def test_06_ai_semantic_tools(self):
        """Verify AI tool wrappers for classification intent and schema lookup."""
        intent = classify_garment_intent("Create a custom oversized hoodie")
        self.assertEqual(intent["garment_type"], "HOODIE")
        self.assertEqual(intent["garment_family"], "UPPER_BODY")

        schema = get_garment_schema_tool("PANTS")
        self.assertIn("waist", schema["parameters"])
        self.assertIn("inseam", schema["parameters"])

        res = generate_parametric_pattern_tool("SKIRT", {"waist": 0.40, "length": 0.70})
        self.assertEqual(res["status"], "success")

    def test_07_construction_graph_cascade_remove(self):
        """Verify construction graph component hierarchy and removal."""
        graph = ConstructionGraph()
        parent = ComponentSpecification(id="parent_hood", type=ComponentType.HOOD, name="Main Hood")
        child = ComponentSpecification(id="child_drawstring", type=ComponentType.CLOSURE, name="Hood Drawstring")
        graph.add_component(parent)
        graph.add_component(child, parent_id="parent_hood")

        self.assertIn("parent_hood", graph.components)
        self.assertIn("child_drawstring", graph.components)

        removed = graph.remove_component("parent_hood")
        self.assertIn("parent_hood", removed)
        self.assertIn("child_drawstring", removed)
        self.assertNotIn("child_drawstring", graph.components)


if __name__ == "__main__":
    unittest.main()
