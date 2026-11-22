from python.providers.llm_provider import LLMProvider
from typing import Dict, Any, List

class ParametricLLMProvider(LLMProvider):
    async def generate_plan(self, prompt: str, scene_snapshot: Dict[str, Any]) -> List[Dict[str, Any]]:
        prompt_lower = prompt.lower()
        if "t-shirt" in prompt_lower or "garment" in prompt_lower:
            return [
                {"tool": "inspect_scene", "params": {}},
                {"tool": "generate_parametric_tshirt", "params": {"body_length": 0.70, "body_width": 0.52}},
                {"tool": "generate_mesh", "params": {}},
                {"tool": "fit_garment_to_body", "params": {}},
                {"tool": "validate_garment", "params": {}}
            ]
        elif "longer" in prompt_lower or "dimension" in prompt_lower:
            return [
                {"tool": "inspect_garment", "params": {}},
                {"tool": "set_garment_parameter", "params": {"parameter": "body_length", "delta_meters": 0.10}},
                {"tool": "generate_mesh", "params": {}},
                {"tool": "validate_garment", "params": {}}
            ]
        elif "simulate" in prompt_lower:
            return [
                {"tool": "simulate_garment", "params": {}},
                {"tool": "validate_garment", "params": {}}
            ]
        return [
            {"tool": "inspect_scene", "params": {}},
            {"tool": "generate_parametric_tshirt", "params": {}},
            {"tool": "generate_mesh", "params": {}}
        ]
   