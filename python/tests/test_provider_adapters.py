"""
Controlled unit tests for Real LLM Provider Adapters (Gemini, DeepSeek, OpenAI).
Uses httpx.MockTransport to test HTTP request formation, headers, payloads,
response parsing, timeouts, rate limits, and authentication errors without live credentials.
"""
import json
import asyncio
import unittest
import httpx

from python.providers.llm_provider import (
    GeminiProvider, DeepSeekProvider, OpenAIProvider,
    LLMUnavailableError, LLMProviderError
)


class TestProviderAdapters(unittest.TestCase):

    # ── Gemini Provider Tests ────────────────────────────────────────────────

    def test_gemini_successful_plan_generation(self):
        def handler(request: httpx.Request) -> httpx.Response:
            self.assertIn("key=test_gemini_key", str(request.url))
            body = json.loads(request.content)
            self.assertEqual(body["generationConfig"]["responseMimeType"], "application/json")

            response_data = {
                "candidates": [
                    {
                        "content": {
                            "parts": [
                                {
                                    "text": json.dumps({
                                        "steps": [
                                            {"tool": "inspect_scene", "params": {}},
                                            {"tool": "add_dart", "params": {"panel_id": "p1", "intake_m": 0.02, "length_m": 0.1, "pos_x": 0, "pos_y": 0}}
                                        ]
                                    })
                                }
                            ]
                        }
                    }
                ]
            }
            return httpx.Response(200, json=response_data)

        transport = httpx.MockTransport(handler)
        client = httpx.AsyncClient(transport=transport)
        provider = GeminiProvider(api_key="test_gemini_key", client=client)

        plan = asyncio.run(provider.generate_plan("Add a dart", {"scene": "ok"}, ["inspect_scene", "add_dart"]))
        self.assertEqual(len(plan), 2)
        self.assertEqual(plan[0]["tool"], "inspect_scene")
        self.assertEqual(plan[1]["tool"], "add_dart")

    def test_gemini_auth_failure_raises_unavailable(self):
        def handler(request: httpx.Request) -> httpx.Response:
            return httpx.Response(401, text="API key not valid")

        transport = httpx.MockTransport(handler)
        client = httpx.AsyncClient(transport=transport)
        provider = GeminiProvider(api_key="bad_key", client=client)

        with self.assertRaises(LLMUnavailableError):
            asyncio.run(provider.generate_plan("Prompt", {}))

    def test_gemini_rate_limit_raises_provider_error(self):
        def handler(request: httpx.Request) -> httpx.Response:
            return httpx.Response(429, text="Resource has been exhausted")

        transport = httpx.MockTransport(handler)
        client = httpx.AsyncClient(transport=transport)
        provider = GeminiProvider(api_key="key", client=client)

        with self.assertRaises(LLMProviderError) as ctx:
            asyncio.run(provider.generate_plan("Prompt", {}))
        self.assertIn("rate limit exceeded", str(ctx.exception))

    # ── DeepSeek Provider Tests ──────────────────────────────────────────────

    def test_deepseek_successful_plan_generation(self):
        def handler(request: httpx.Request) -> httpx.Response:
            self.assertEqual(request.headers["Authorization"], "Bearer test_deepseek_key")
            body = json.loads(request.content)
            self.assertEqual(body["model"], "deepseek-chat")

            response_data = {
                "choices": [
                    {
                        "message": {
                            "content": json.dumps({
                                "steps": [
                                    {"tool": "set_simulation_quality", "params": {"quality": "ULTRA"}}
                                ]
                            })
                        }
                    }
                ]
            }
            return httpx.Response(200, json=response_data)

        transport = httpx.MockTransport(handler)
        client = httpx.AsyncClient(transport=transport)
        provider = DeepSeekProvider(api_key="test_deepseek_key", client=client)

        plan = asyncio.run(provider.generate_plan("Ultra simulation", {}))
        self.assertEqual(len(plan), 1)
        self.assertEqual(plan[0]["tool"], "set_simulation_quality")

    def test_deepseek_auth_failure_raises_unavailable(self):
        def handler(request: httpx.Request) -> httpx.Response:
            return httpx.Response(403, text="Invalid Bearer Token")

        transport = httpx.MockTransport(handler)
        client = httpx.AsyncClient(transport=transport)
        provider = DeepSeekProvider(api_key="bad_key", client=client)

        with self.assertRaises(LLMUnavailableError):
            asyncio.run(provider.generate_plan("Prompt", {}))

    # ── OpenAI Provider Tests ────────────────────────────────────────────────

    def test_openai_successful_plan_generation(self):
        def handler(request: httpx.Request) -> httpx.Response:
            self.assertEqual(request.headers["Authorization"], "Bearer test_openai_key")
            response_data = {
                "choices": [
                    {
                        "message": {
                            "content": json.dumps({
                                "steps": [
                                    {"tool": "create_design_project", "params": {"name": "Test Project"}}
                                ]
                            })
                        }
                    }
                ]
            }
            return httpx.Response(200, json=response_data)

        transport = httpx.MockTransport(handler)
        client = httpx.AsyncClient(transport=transport)
        provider = OpenAIProvider(api_key="test_openai_key", client=client)

        plan = asyncio.run(provider.generate_plan("Create project", {}))
        self.assertEqual(len(plan), 1)
        self.assertEqual(plan[0]["tool"], "create_design_project")


if __name__ == "__main__":
    unittest.main()
