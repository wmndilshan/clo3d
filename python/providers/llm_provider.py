"""
LLM Provider Abstraction & Real Adapters.

Provides:
- Base LLMProvider interface
- Real HTTP-based GeminiProvider using Google Generative AI REST API
- Real HTTP-based DeepSeekProvider using DeepSeek Chat API
- Real HTTP-based OpenAIProvider using OpenAI-compatible Chat API
- Explicit MockLLMProvider for offline development/deterministic testing
- get_llm_provider() with strict fail-closed semantics
"""
import os
import json
import logging
from abc import ABC, abstractmethod
from typing import Dict, Any, List, Optional
import httpx

logger = logging.getLogger("clo3d.providers.llm")


class LLMUnavailableError(RuntimeError):
    """Raised when no LLM provider is configured, or required credentials are missing."""
    pass


class LLMProviderError(RuntimeError):
    """Raised when the remote LLM provider returns an error, times out, or fails inference."""
    pass


class LLMProvider(ABC):
    @property
    def is_mock(self) -> bool:
        return False

    @abstractmethod
    async def generate_plan(
        self,
        prompt: str,
        scene_snapshot: Dict[str, Any],
        available_tools: Optional[List[str]] = None
    ) -> List[Dict[str, Any]]:
        """Generate structured plan consisting of tool invocations."""
        pass


class MockLLMProvider(LLMProvider):
    """
    Deterministic keyword-matching planner. NOT a real LLM.
    Explicitly labeled as mock. Used ONLY when explicitly requested (CLO3D_LLM_MODE=mock).
    """

    @property
    def is_mock(self) -> bool:
        return True

    async def generate_plan(
        self,
        prompt: str,
        scene_snapshot: Dict[str, Any],
        available_tools: Optional[List[str]] = None
    ) -> List[Dict[str, Any]]:
        prompt_lower = prompt.lower()
        if "simulate" in prompt_lower:
            return [
                {"tool": "inspect_scene", "params": {}},
                {"tool": "simulate_garment", "params": {}},
            ]
        if "dart" in prompt_lower:
            return [
                {"tool": "inspect_scene", "params": {}},
                {"tool": "add_dart", "params": {
                    "panel_id": "front_panel",
                    "dart_type": "BUST",
                    "intake_m": 0.02,
                    "length_m": 0.12,
                    "pos_x": 0.25,
                    "pos_y": 0.35,
                }},
            ]
        if "parametric" in prompt_lower:
            return [
                {"tool": "inspect_scene", "params": {}},
                {"tool": "generate_parametric_tshirt", "params": {
                    "body_length": 0.72,
                    "body_width": 0.52,
                    "sleeve_length": 0.25
                }},
                {"tool": "generate_mesh", "params": {}},
            ]
        if "t-shirt" in prompt_lower or "garment" in prompt_lower:
            return [
                {"tool": "inspect_scene", "params": {}},
                {"tool": "create_garment", "params": {"name": prompt}},
                {"tool": "create_panel", "params": {"name": "Front Panel"}},
                {"tool": "create_panel", "params": {"name": "Back Panel"}},
                {"tool": "create_seam", "params": {"panel_a": 1, "panel_b": 2}},
                {"tool": "generate_mesh", "params": {}},
                {"tool": "validate_garment", "params": {}}
            ]
        return [
            {"tool": "inspect_scene", "params": {}},
            {"tool": "create_garment", "params": {"name": "Custom Garment"}},
            {"tool": "generate_mesh", "params": {}}
        ]


def _build_planning_system_prompt(available_tools: Optional[List[str]]) -> str:
    tools_hint = (
        f"Available tools: {json.dumps(available_tools)}"
        if available_tools
        else "Inspect tools from user request."
    )
    return (
        "You are an expert AI garment CAD engineering planner for CLO3D.\n"
        "Your task is to analyze the user prompt and generate an ordered sequence of tool calls.\n"
        f"{tools_hint}\n"
        "RULES:\n"
        "1. Return ONLY valid JSON adhering to the schema: {\"steps\": [{\"tool\": \"<tool_name>\", \"params\": {<kwargs>}}]}\n"
        "2. Do NOT invent new tools; only use the specified available tools.\n"
        "3. Provide realistic parameters based on standard metric units (meters, cm, degrees).\n"
        "4. Do NOT output markdown formatting or backticks, just raw JSON.\n"
    )


class GeminiProvider(LLMProvider):
    """
    Real HTTP-based Google Gemini provider.
    Requires GEMINI_API_KEY. Never falls back silently to mock.
    """

    def __init__(
        self,
        api_key: Optional[str] = None,
        model: str = "gemini-1.5-flash",
        timeout_seconds: float = 20.0,
        client: Optional[httpx.AsyncClient] = None
    ):
        self.api_key = api_key or os.getenv("GEMINI_API_KEY")
        self.model = model
        self.timeout_seconds = timeout_seconds
        self._custom_client = client

        if not self.api_key:
            raise LLMUnavailableError(
                "GeminiProvider requires GEMINI_API_KEY. None was found in environment. "
                "Set GEMINI_API_KEY or use CLO3D_LLM_MODE=mock for offline testing."
            )

    async def generate_plan(
        self,
        prompt: str,
        scene_snapshot: Dict[str, Any],
        available_tools: Optional[List[str]] = None
    ) -> List[Dict[str, Any]]:
        system_prompt = _build_planning_system_prompt(available_tools)
        user_message = f"User Request: {prompt}\nCurrent Scene: {json.dumps(scene_snapshot)}"

        endpoint = (
            f"https://generativelanguage.googleapis.com/v1beta/models/{self.model}:generateContent"
            f"?key={self.api_key}"
        )
        payload = {
            "contents": [
                {
                    "role": "user",
                    "parts": [{"text": f"{system_prompt}\n\n{user_message}"}]
                }
            ],
            "generationConfig": {
                "temperature": 0.1,
                "responseMimeType": "application/json"
            }
        }

        async def _call(cli: httpx.AsyncClient) -> List[Dict[str, Any]]:
            try:
                resp = await cli.post(endpoint, json=payload, timeout=self.timeout_seconds)
            except httpx.TimeoutException as e:
                raise LLMProviderError(f"Gemini API timed out after {self.timeout_seconds}s: {e}") from e
            except httpx.RequestError as e:
                raise LLMProviderError(f"Gemini API connection error: {e}") from e

            if resp.status_code == 401 or resp.status_code == 403:
                raise LLMUnavailableError(f"Gemini authentication failed (HTTP {resp.status_code}): {resp.text}")
            if resp.status_code == 429:
                raise LLMProviderError(f"Gemini API rate limit exceeded (HTTP 429): {resp.text}")
            if resp.status_code >= 400:
                raise LLMProviderError(f"Gemini API returned error (HTTP {resp.status_code}): {resp.text}")

            try:
                data = resp.json()
                text = data["candidates"][0]["content"]["parts"][0]["text"]
                parsed = json.loads(text)
                if isinstance(parsed, dict) and "steps" in parsed:
                    return parsed["steps"]
                if isinstance(parsed, list):
                    return parsed
                raise LLMProviderError(f"Unexpected JSON plan format from Gemini: {text}")
            except (KeyError, IndexError, json.JSONDecodeError) as e:
                raise LLMProviderError(f"Failed to parse plan from Gemini response: {e}") from e

        if self._custom_client:
            return await _call(self._custom_client)
        async with httpx.AsyncClient() as client:
            return await _call(client)


class DeepSeekProvider(LLMProvider):
    """
    Real HTTP-based DeepSeek provider using DeepSeek Chat completions API.
    Requires DEEPSEEK_API_KEY. Never falls back silently to mock.
    """

    def __init__(
        self,
        api_key: Optional[str] = None,
        base_url: str = "https://api.deepseek.com/v1",
        model: str = "deepseek-chat",
        timeout_seconds: float = 20.0,
        client: Optional[httpx.AsyncClient] = None
    ):
        self.api_key = api_key or os.getenv("DEEPSEEK_API_KEY")
        self.base_url = base_url.rstrip("/")
        self.model = model
        self.timeout_seconds = timeout_seconds
        self._custom_client = client

        if not self.api_key:
            raise LLMUnavailableError(
                "DeepSeekProvider requires DEEPSEEK_API_KEY. None was found in environment. "
                "Set DEEPSEEK_API_KEY or use CLO3D_LLM_MODE=mock for offline testing."
            )

    async def generate_plan(
        self,
        prompt: str,
        scene_snapshot: Dict[str, Any],
        available_tools: Optional[List[str]] = None
    ) -> List[Dict[str, Any]]:
        system_prompt = _build_planning_system_prompt(available_tools)
        user_message = f"User Request: {prompt}\nCurrent Scene: {json.dumps(scene_snapshot)}"

        endpoint = f"{self.base_url}/chat/completions"
        headers = {
            "Authorization": f"Bearer {self.api_key}",
            "Content-Type": "application/json"
        }
        payload = {
            "model": self.model,
            "messages": [
                {"role": "system", "content": system_prompt},
                {"role": "user", "content": user_message}
            ],
            "temperature": 0.1,
            "response_format": {"type": "json_object"}
        }

        async def _call(cli: httpx.AsyncClient) -> List[Dict[str, Any]]:
            try:
                resp = await cli.post(endpoint, json=payload, headers=headers, timeout=self.timeout_seconds)
            except httpx.TimeoutException as e:
                raise LLMProviderError(f"DeepSeek API timed out after {self.timeout_seconds}s: {e}") from e
            except httpx.RequestError as e:
                raise LLMProviderError(f"DeepSeek API connection error: {e}") from e

            if resp.status_code == 401 or resp.status_code == 403:
                raise LLMUnavailableError(f"DeepSeek authentication failed (HTTP {resp.status_code}): {resp.text}")
            if resp.status_code == 429:
                raise LLMProviderError(f"DeepSeek API rate limit exceeded (HTTP 429): {resp.text}")
            if resp.status_code >= 400:
                raise LLMProviderError(f"DeepSeek API returned error (HTTP {resp.status_code}): {resp.text}")

            try:
                data = resp.json()
                content = data["choices"][0]["message"]["content"]
                parsed = json.loads(content)
                if isinstance(parsed, dict) and "steps" in parsed:
                    return parsed["steps"]
                if isinstance(parsed, list):
                    return parsed
                raise LLMProviderError(f"Unexpected JSON plan format from DeepSeek: {content}")
            except (KeyError, IndexError, json.JSONDecodeError) as e:
                raise LLMProviderError(f"Failed to parse plan from DeepSeek response: {e}") from e

        if self._custom_client:
            return await _call(self._custom_client)
        async with httpx.AsyncClient() as client:
            return await _call(client)


class OpenAIProvider(LLMProvider):
    """
    Real HTTP-based OpenAI provider.
    Requires OPENAI_API_KEY. Never falls back silently to mock.
    """

    def __init__(
        self,
        api_key: Optional[str] = None,
        base_url: str = "https://api.openai.com/v1",
        model: str = "gpt-4o-mini",
        timeout_seconds: float = 20.0,
        client: Optional[httpx.AsyncClient] = None
    ):
        self.api_key = api_key or os.getenv("OPENAI_API_KEY")
        self.base_url = base_url.rstrip("/")
        self.model = model
        self.timeout_seconds = timeout_seconds
        self._custom_client = client

        if not self.api_key:
            raise LLMUnavailableError(
                "OpenAIProvider requires OPENAI_API_KEY. None was found in environment. "
                "Set OPENAI_API_KEY or use CLO3D_LLM_MODE=mock for offline testing."
            )

    async def generate_plan(
        self,
        prompt: str,
        scene_snapshot: Dict[str, Any],
        available_tools: Optional[List[str]] = None
    ) -> List[Dict[str, Any]]:
        system_prompt = _build_planning_system_prompt(available_tools)
        user_message = f"User Request: {prompt}\nCurrent Scene: {json.dumps(scene_snapshot)}"

        endpoint = f"{self.base_url}/chat/completions"
        headers = {
            "Authorization": f"Bearer {self.api_key}",
            "Content-Type": "application/json"
        }
        payload = {
            "model": self.model,
            "messages": [
                {"role": "system", "content": system_prompt},
                {"role": "user", "content": user_message}
            ],
            "temperature": 0.1,
            "response_format": {"type": "json_object"}
        }

        async def _call(cli: httpx.AsyncClient) -> List[Dict[str, Any]]:
            try:
                resp = await cli.post(endpoint, json=payload, headers=headers, timeout=self.timeout_seconds)
            except httpx.TimeoutException as e:
                raise LLMProviderError(f"OpenAI API timed out after {self.timeout_seconds}s: {e}") from e
            except httpx.RequestError as e:
                raise LLMProviderError(f"OpenAI API connection error: {e}") from e

            if resp.status_code in (401, 403):
                raise LLMUnavailableError(f"OpenAI authentication failed (HTTP {resp.status_code}): {resp.text}")
            if resp.status_code == 429:
                raise LLMProviderError(f"OpenAI API rate limit exceeded (HTTP 429): {resp.text}")
            if resp.status_code >= 400:
                raise LLMProviderError(f"OpenAI API returned error (HTTP {resp.status_code}): {resp.text}")

            try:
                data = resp.json()
                content = data["choices"][0]["message"]["content"]
                parsed = json.loads(content)
                if isinstance(parsed, dict) and "steps" in parsed:
                    return parsed["steps"]
                if isinstance(parsed, list):
                    return parsed
                raise LLMProviderError(f"Unexpected JSON plan format from OpenAI: {content}")
            except (KeyError, IndexError, json.JSONDecodeError) as e:
                raise LLMProviderError(f"Failed to parse plan from OpenAI response: {e}") from e

        if self._custom_client:
            return await _call(self._custom_client)
        async with httpx.AsyncClient() as client:
            return await _call(client)


def get_llm_provider(mode_override: Optional[str] = None) -> LLMProvider:
    """
    Selects LLM provider based on CLO3D_LLM_MODE or CLO3D_LLM_PROVIDER.
    Fails closed: unset or unrecognized mode raises LLMUnavailableError.
    Never silently defaults to mock planner.
    """
    mode = (mode_override or os.getenv("CLO3D_LLM_MODE") or os.getenv("CLO3D_LLM_PROVIDER", "")).strip().lower()
    if mode == "mock":
        return MockLLMProvider()
    if mode == "gemini":
        return GeminiProvider()
    if mode == "deepseek":
        return DeepSeekProvider()
    if mode == "openai":
        return OpenAIProvider()

    raise LLMUnavailableError(
        f"No valid LLM provider configured (current mode: '{mode}'). "
        "Set CLO3D_LLM_MODE=mock for explicit deterministic mock testing, or "
        "set CLO3D_LLM_MODE to 'gemini', 'deepseek', or 'openai' with appropriate API keys."
    )
