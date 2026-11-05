import asyncio
import unittest

from python.providers.parametric_provider import ParametricLLMProvider


class TestPhase3Acceptance(unittest.TestCase):
    def test_phase3_acceptance(self):
        async def scenario():
            provider = ParametricLLMProvider()
            plan1 = await provider.generate_plan("Create a basic T-shirt", {})
            self.assertIn("generate_parametric_tshirt", [s["tool"] for s in plan1])

            plan2 = await provider.generate_plan("Make it 10 cm longer", {})
            self.assertIn("set_garment_parameter", [s["tool"] for s in plan2])

            plan3 = await provider.generate_plan("Simulate", {})
            self.assertIn("simulate_garment", [s["tool"] for s in plan3])

        asyncio.run(scenario())


if __name__ == "__main__":
    unittest.main()
