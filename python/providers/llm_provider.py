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
        import re
        prompt_lower = prompt.lower()
        doc_path = scene_snapshot.get("document_path") if isinstance(scene_snapshot, dict) else None
        has_doc = bool(scene_snapshot.get("has_document") or doc_path) if isinstance(scene_snapshot, dict) else False

        # Persistent GarmentDocument workflows (Phase 10). Check before legacy CAD fallbacks.
        extracted_path = doc_path
        if len(prompt) <= 4096 and (".clo3d" in prompt_lower or ":\\" in prompt):
            m_path = re.search(r"(?:^|[\s\"'])([A-Za-z]:\\[^\s\"']+|[^\s\"']+\.clo3d(?:\.json)?)", prompt)
            if m_path:
                extracted_path = m_path.group(1)

        if "compare" in prompt_lower and ("revision" in prompt_lower or "document" in prompt_lower or "design" in prompt_lower):
            return [{"tool": "compare_garment_revisions", "params": {"include_latest_fit": True}}]

        if ("undo" in prompt_lower or "revert" in prompt_lower) and ("document" in prompt_lower or "garment" in prompt_lower or "change" in prompt_lower or has_doc):
            return [{"tool": "undo_garment_document_change", "params": {"save": bool("save" in prompt_lower and extracted_path)}}]

        if ("open" in prompt_lower or "load" in prompt_lower) and ("document" in prompt_lower or "project" in prompt_lower) and extracted_path:
            return [{"tool": "open_garment_document", "params": {"path": extracted_path}}]

        # Phase 17: garments from a description, improving a fit, changing a designed garment.
        design = scene_snapshot.get("design") if isinstance(scene_snapshot, dict) else None
        if re.search(r"\bapply\b.*\b(?:fit|proposal|proposed)\b", prompt_lower[:400]):
            return [{"tool": "apply_fit_proposal", "params": {"save": bool(has_doc and extracted_path)}}]
        if re.search(r"\b(?:improve|fix|check)\b.*\bfits?\b|\bfit better\b|\bhow (?:does )?it fits?\b", prompt_lower[:400]) and has_doc:
            return [{"tool": "improve_garment_fit", "params": {"max_rounds": 0} if "check" in prompt_lower and "improve" not in prompt_lower else {}}]
        # "Create a ..." keeps its earlier routes for an outfit, a pattern template and the plain T-shirt.
        creates = re.search(r"\bcreate an?\b(?! (?:new )?outfit)", prompt_lower[:400]) and "pattern" not in prompt_lower and not re.fullmatch(
            r"\W*(?:please )?create an? (?:(?:new|simple|basic|plain) )*(?:t-?shirt|tee)\W*", prompt_lower[:400])
        if (creates or re.search(r"\b(?:design|sew|draft|make (?:me|an?|some)|i (?:want|need|would like))\b", prompt_lower[:400])) and not (
                "revision" in prompt_lower or "document" in prompt_lower or "parameter" in prompt_lower):
            from python.design.design_request import parse_request, unsupported
            if parse_request(prompt).designs or unsupported(prompt_lower[:2000]):
                p = {"request": prompt[:2000]}
                clips = [c for c in ("Walk", "Squat", "Jump") if re.search(rf"\b{c.lower()}(?:s|ing|ting)?\b(?! ?suit)", prompt_lower)]   # not the "jump" in jumpsuit
                if clips:
                    p["motion_clips"] = clips
                if extracted_path and extracted_path != doc_path:
                    p["save_path"] = extracted_path
                return [{"tool": "design_garment", "params": p}]
        if isinstance(design, dict) and design.get("type"):
            from python.design.design_request import parse_change
            changed, _ = parse_change(prompt, design)
            if changed:
                p = {"commands": [{"op": "compose_garment", "design": {**{k: v for k, v in design.items() if k != "edited"}, **changed}}]}
                if extracted_path:   # the document the user has open, not whatever this session worked on last
                    p["path"] = extracted_path
                return [{"tool": "preview_design_command", "params": p},
                        {"tool": "apply_design_command", "params": {**p, "save": bool(extracted_path), "reason": prompt[:200]}}]

        # Outfits (phase 12): the garment library, outfit creation and inspection.
        if ("list" in prompt_lower or "show" in prompt_lower) and ("garment style" in prompt_lower or "garment library" in prompt_lower):
            return [{"tool": "list_garment_styles", "params": {}}]
        if ("create" in prompt_lower or "new" in prompt_lower) and "outfit" in prompt_lower:
            garments: List[Dict[str, Any]] = []
            if "skirt" in prompt_lower:
                garments.append({"style": "pattern", "template": "aline_skirt", "name": "Skirt"})
            if "jeans" in prompt_lower:   # phase 13: trousers combine with bind-pose garments (outfit pose)
                garments.append({"style": "jeans", "name": "Jeans"})
            if "tee" in prompt_lower or "t-shirt" in prompt_lower:
                garments.append({"style": "fitted_tee", "name": "Tee"})
            p = {"garment_kind": "outfit", "garments": garments}
            if extracted_path:
                p["save_path"] = extracted_path
            return [{"tool": "create_garment_document", "params": p}]
        if ("explain" in prompt_lower or "why" in prompt_lower) and "outfit" in prompt_lower and ("pose" in prompt_lower or "build" in prompt_lower):
            return [{"tool": "explain_outfit_build", "params": {"path": extracted_path} if extracted_path else {}}]
        if "inspect" in prompt_lower and "outfit" in prompt_lower:
            return [{"tool": "inspect_outfit", "params": {"path": extracted_path} if extracted_path else {}}]

        # Editable pattern documents (checked before the parametric create route: "pattern" names the kind).
        if ("create" in prompt_lower or "new" in prompt_lower) and "pattern" in prompt_lower:
            p = {"garment_kind": "pattern", "template": "blank" if "blank" in prompt_lower or "empty" in prompt_lower else "aline_skirt"}
            if extracted_path:
                p["save_path"] = extracted_path
            return [{"tool": "create_garment_document", "params": p}]
        if "inspect" in prompt_lower and "pattern" in prompt_lower:
            return [{"tool": "inspect_garment_pattern", "params": {"path": extracted_path} if extracted_path else {}}]

        if ("create" in prompt_lower or "new" in prompt_lower) and ("document" in prompt_lower or "project" in prompt_lower):
            kind = "boxer_briefs"
            for key, gid in (("boxer briefs", "boxer_briefs"), ("boxer_briefs", "boxer_briefs"),
                             ("boxer shorts", "boxer_shorts"), ("boxer_shorts", "boxer_shorts"),
                             ("briefs", "briefs"), ("shorts", "shorts"), ("jeans", "jeans"),
                             ("blouse", "blouse"), ("set-in tee", "setin_tee"), ("setin_tee", "setin_tee"),
                             ("skirt", "revised_skirt"), ("revised_skirt", "revised_skirt")):
                if key in prompt_lower:
                    kind = gid
                    break
            p: Dict[str, Any] = {"garment_kind": kind}
            if extracted_path:
                p["save_path"] = extracted_path
            return [{"tool": "create_garment_document", "params": p}]

        if "inspect" in prompt_lower and ("document" in prompt_lower or "parameter" in prompt_lower or "project" in prompt_lower):
            p = {"include_parameters": True}
            if extracted_path:
                p["path"] = extracted_path
            return [{"tool": "inspect_garment_document", "params": p}]

        if ("save" in prompt_lower) and ("document" in prompt_lower or "project" in prompt_lower or has_doc):
            p = {}
            if extracted_path:
                p["path"] = extracted_path
            return [{"tool": "save_garment_document", "params": p}]

        # Design parameter preview/apply: extracts param=value or common phrasing (e.g. "waistDrop to 0.05", "inseam to 0.16", "chestEase to 0.18")
        param_match = (
            re.search(
                r"\b(waistDrop|hemY|inseam|riseBelowCrotch|waistEase|hipEase|thighEase|openingEase|chestEase|sweep|length|buttons|meshSpacingM|simulation\.quality|material\.presetId)\b"
                r"(?:\s*(?:to|=|:)\s*|\s+)([A-Za-z0-9_.\-]+)",
                prompt, re.IGNORECASE
            )
            if len(prompt) <= 4096 else None
        )
        if param_match:
            canonical = {
                "waistdrop": "waistDrop", "hemy": "hemY", "inseam": "inseam",
                "risebelowcrotch": "riseBelowCrotch", "waistease": "waistEase", "hipease": "hipEase",
                "thighease": "thighEase", "openingease": "openingEase", "chestease": "chestEase",
                "sweep": "sweep", "length": "length", "buttons": "buttons",
                "meshspacingm": "meshSpacingM", "simulation.quality": "simulation.quality",
                "material.presetid": "material.presetId",
            }[param_match.group(1).lower()]
            raw_val = param_match.group(2)
            try:
                val: Any = int(raw_val) if canonical == "buttons" else float(raw_val)
            except ValueError:
                val = raw_val
            common: Dict[str, Any] = {"param": canonical, "value": val}
            if extracted_path:
                common["path"] = extracted_path
            if "preview" in prompt_lower and "apply" not in prompt_lower:
                return [{"tool": "preview_garment_design_change", "params": common}]
            apply_p = dict(common)
            apply_p["save"] = bool("save" in prompt_lower and extracted_path)
            return [
                {"tool": "preview_garment_design_change", "params": common},
                {"tool": "apply_garment_design_change", "params": apply_p},
            ]

        # Engine engineering analysis of a registered garment (garment named in the prompt).
        garment = None
        for key, gid in (("boxer briefs", "boxer_briefs"), ("boxer_briefs", "boxer_briefs"), ("boxer shorts", "boxer_shorts"),
                         ("boxer_shorts", "boxer_shorts"), ("briefs", "briefs"), ("shorts", "shorts"), ("jeans", "jeans"),
                         ("blouse", "blouse")):
            if key in prompt_lower:
                garment = gid
                break
        if "which garments" in prompt_lower or "list simulation garments" in prompt_lower:
            return [{"tool": "list_simulation_garments", "params": {}}]
        if ("analy" in prompt_lower or "motion" in prompt_lower or "how does" in prompt_lower) and (garment or has_doc):
            clips = [c for c in ("Walk", "Jump", "Squat", "Spin", "Dance step", "Dance mandiya", "Dance turn", "Moonwalk",
                                 "Pop hits", "Pose point", "Toe stand") if c.lower() in prompt_lower]
            params: Dict[str, Any] = {"quality": "interactive" if "interactive" in prompt_lower else "accurate"}
            if garment:
                params["garment"] = garment
            else:
                params["use_active_document"] = True
            if clips:
                params["clips"] = clips
            if "clearance" in prompt_lower:
                params["clearance"] = 1
            return [{"tool": "analyze_garment_motion", "params": params}]
        if "fit" in prompt_lower and (garment or has_doc):
            params = {"garment": garment} if garment else {"use_active_document": True}
            return [{"tool": "fit_garment_on_avatar", "params": params}]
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


def _tool_catalogue(available_tools: List[str]) -> str:
    """Name, description and argument JSON schema of each available tool, so a real model can form valid calls."""
    try:
        from python.agent.tool_registry import global_tool_registry
    except Exception:  # registry unavailable: names only
        return f"Available tools: {json.dumps(available_tools)}"
    entries = []
    for name in available_tools:
        td = global_tool_registry.get(name)
        if td is None:
            entries.append({"name": name})
            continue
        entries.append({"name": name, "description": td.description, "category": td.category.value,
                        "params_schema": td.input_schema.model_json_schema()})
    return "Available tools (JSON): " + json.dumps(entries)


def _build_planning_system_prompt(available_tools: Optional[List[str]]) -> str:
    tools_hint = (
        _tool_catalogue(available_tools)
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
        "5. A garment the user describes (dress, blouse, shirt, skirt, trousers, jumpsuit, playsuit, or several worn together) is made with ONE design_garment call: "
        "all its properties go into params.garments, and the user's own words into params.request. create_garment_document is only for the named "
        "template documents.\n"
        "6. Leave out every property the user's words do not decide; the program then chooses ease, darts and openings for the body and the cloth. "
        "If the user speaks of moving, sitting, walking or squatting, set params.motion_clips.\n"
        "7. If the scene has a 'design' or 'designs' and the user wants that garment different, or complains about one place of it (too tight, too long, digs in), "
        "answer with ONE change_garment call: only the properties that change, with new values worked out from the current ones (room: ease up by about 0.05; "
        "length: metres). improve_garment_fit is for a general request to check or improve the fit.\n"
    )


class GeminiProvider(LLMProvider):
    """
    Real HTTP-based Google Gemini provider.
    Requires GEMINI_API_KEY. Never falls back silently to mock.
    """

    def __init__(
        self,
        api_key: Optional[str] = None,
        model: Optional[str] = None,
        timeout_seconds: float = 60.0,
        client: Optional[httpx.AsyncClient] = None
    ):
        self.api_key = api_key or os.getenv("GEMINI_API_KEY")
        self.model = model or os.getenv("GEMINI_MODEL") or "gemini-flash-lite-latest"   # an alias (named versions are withdrawn); the one tested in Phase 18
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
